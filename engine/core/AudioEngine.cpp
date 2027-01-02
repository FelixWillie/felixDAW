#include "AudioEngine.h"
#include <cmath>
#include <algorithm>

namespace felix {

namespace {

float dbToLinear(float db) {
    if (db <= -59.5f) return 0.0f;
    return std::pow(10.0f, db / 20.0f);
}

std::string generateSimpleId(const char* prefix) {
    static std::atomic<uint64_t> counter{1000};
    return std::string(prefix) + "_" + std::to_string(counter.fetch_add(1));
}

juce::String sanitizeFileName(const std::string& raw) {
    juce::String s(raw);
    s = juce::File::createLegalFileName(s).trim();
    s = s.replaceCharacter(' ', '_');
    return s.isEmpty() ? juce::String("Track") : s;
}

} // namespace

AudioEngine::AudioEngine() {
    audioFormatManager_.registerBasicFormats();
    recordWriterThread_.startThread(juce::Thread::Priority::normal);
    project_ = createStarterProject();

    transport_.setBpm(project_.bpm);
    transport_.setTimeSignature(project_.timeSigNum, project_.timeSigDen);
    transport_.setLoop(project_.loopEnabled, project_.loopStartBeat, project_.loopEndBeat);
    transport_.setMetronomeEnabled(project_.metronomeEnabled);

    ensureTrackRuntimesLocked(project_);
}

AudioEngine::~AudioEngine() {
    shutdownAudio();
    recordWriterThread_.stopThread(4000);
}

void AudioEngine::enableAllMidiInputs() {
    connectedMidiInputs_ = 0;
    const auto devices = juce::MidiInput::getAvailableDevices();
    for (const auto& d : devices) {
        if (!deviceManager_.isMidiInputDeviceEnabled(d.identifier)) {
            deviceManager_.setMidiInputDeviceEnabled(d.identifier, true);
        }
        ++connectedMidiInputs_;
    }
    deviceManager_.addMidiInputDeviceCallback({}, this);
}

bool AudioEngine::initialiseAudio() {
    auto err = deviceManager_.initialiseWithDefaultDevices(kMaxHardwareChannels, kMaxHardwareChannels);
    if (err.isNotEmpty()) {
        DBG("AudioDeviceManager full I/O init warning: " + err);
        auto fallbackErr = deviceManager_.initialiseWithDefaultDevices(0, 2);
        if (fallbackErr.isNotEmpty()) {
            DBG("AudioDeviceManager fallback warning: " + fallbackErr);
        }
    }

    if (auto* dev = deviceManager_.getCurrentAudioDevice()) {
        sampleRate_ = dev->getCurrentSampleRate();
        blockSize_ = dev->getCurrentBufferSizeSamples();
        numActiveInputs_ = dev->getActiveInputChannels().countNumberOfSetBits();
        numActiveOutputs_ = dev->getActiveOutputChannels().countNumberOfSetBits();
    }

    enableAllMidiInputs();
    deviceManager_.addAudioCallback(this);
    return true;
}

void AudioEngine::shutdownAudio() {
    stopMultitrackRecording();
    deviceManager_.removeMidiInputDeviceCallback({}, this);
    deviceManager_.removeAudioCallback(this);
    pluginHost_.closeAllEditors();
    pluginHost_.unloadAll();
    deviceManager_.closeAudioDevice();
}

void AudioEngine::prepareForOfflineVerification(double sr, int bs, int simInputs, int simOutputs) {
    sampleRate_ = std::max(8000.0, sr);
    blockSize_ = std::max(64, bs);
    numActiveInputs_ = std::clamp(simInputs, 0, kMaxHardwareChannels);
    numActiveOutputs_ = std::clamp(simOutputs, 1, kMaxHardwareChannels);
    atomicSampleRate_.store(sampleRate_, std::memory_order_relaxed);

    transport_.prepare(sampleRate_);
    pluginHost_.prepare(sampleRate_, blockSize_, &playHead_);

    const juce::SpinLock::ScopedLockType lock(graphLock_);
    const int allocSamples = std::max(4096, blockSize_ * 2);
    trackScratch_.setSize(2, allocSamples, false, true, false);
    masterScratch_.setSize(2, allocSamples, false, true, false);
    reverbSendScratch_.setSize(2, allocSamples, false, true, false);
    delaySendScratch_.setSize(2, allocSamples, false, true, false);
    pluginScratch_.setSize(16, allocSamples, false, true, false);
    zeroScratch_.assign(static_cast<size_t>(allocSamples), 0.0f);
    trackMidiScratch_.ensureSize(4096);
    chordMidiScratch_.ensureSize(4096);
    arpMidiScratch_.ensureSize(4096);

    masterBus_.prepare(sampleRate_);
    trackAnalyzer_.prepare(sampleRate_);
    {
        MasterBusParams flat;
        flat.volumeDb = 0.0f;
        flat.eqEnabled = false;
        flat.glueCompEnabled = false;
        flat.limiterEnabled = false;
        flat.stereoWidth = 1.0f;
        trackAnalyzer_.setParams(flat);
    }
    reverbReturnFx_.prepare(sampleRate_);
    delayReturnFx_.prepare(sampleRate_);

    for (auto& [id, rt] : trackRuntimes_) {
        rt->synth.prepare(sampleRate_);
        rt->epiano.prepare(sampleRate_);
        rt->drums.prepare(sampleRate_);
        rt->sampler.prepare(sampleRate_);
        rt->chordTrigger.reset();
        rt->arp.reset();
        rt->fx.prepare(sampleRate_);
        rt->sidechainBuf.setSize(2, allocSamples, false, true, false);
        rt->sidechainBuf.clear();
        rt->busInputBuf.setSize(2, allocSamples, false, true, false);
        rt->busInputBuf.clear();
    }
    ensureTrackRuntimesLocked(project_);
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device) {
    if (device) {
        sampleRate_ = std::max(8000.0, device->getCurrentSampleRate());
        blockSize_ = std::max(64, device->getCurrentBufferSizeSamples());
        numActiveInputs_ = device->getActiveInputChannels().countNumberOfSetBits();
        numActiveOutputs_ = device->getActiveOutputChannels().countNumberOfSetBits();
    }
    prepareForOfflineVerification(sampleRate_, blockSize_, numActiveInputs_, numActiveOutputs_);
    audioRunning_.store(true, std::memory_order_relaxed);
}

void AudioEngine::audioDeviceStopped() {
    audioRunning_.store(false, std::memory_order_relaxed);
}

void AudioEngine::handleIncomingMidiMessage(juce::MidiInput* /*source*/, const juce::MidiMessage& message) {
    if (!message.isNoteOn() && !message.isNoteOff() && !message.isController()) return;

    std::string targetTrackId;
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        // Prefer armed MIDI/Drum track; fallback to first MIDI/Drum track
        for (const auto& t : project_.tracks) {
            if (t.type != "audio" && t.type != "bus" && t.armed) {
                targetTrackId = t.id;
                break;
            }
        }
        if (targetTrackId.empty()) {
            for (const auto& t : project_.tracks) {
                if (t.type != "audio" && t.type != "bus") {
                    targetTrackId = t.id;
                    break;
                }
            }
        }
    }

    if (!targetTrackId.empty()) {
        if (message.isNoteOn()) {
            triggerLiveNote(targetTrackId, message.getNoteNumber(), message.getFloatVelocity(), true);
        } else if (message.isNoteOff()) {
            triggerLiveNote(targetTrackId, message.getNoteNumber(), 0.0f, false);
        } else if (message.isController()) {
            triggerLiveCC(targetTrackId, message.getControllerNumber(), message.getControllerValue());
        }
    }
}

void AudioEngine::ensureTrackRuntimesLocked(const ProjectState& state) {
    MasterBusParams mb = state.masterBus;
    mb.volumeDb = state.masterVolumeDb;
    masterBus_.setParams(mb);

    ChannelStripParams revParams;
    revParams.eqEnabled = false;
    revParams.reverbEnabled = true;
    revParams.reverbRoomSize = state.returnBus.reverbRoomSize;
    revParams.reverbDamping = state.returnBus.reverbDamping;
    revParams.reverbMix = 0.95f;
    reverbReturnFx_.setParams(revParams);

    ChannelStripParams delParams;
    delParams.eqEnabled = false;
    delParams.delayEnabled = true;
    delParams.delayTimeBeats = state.returnBus.delayTimeBeats;
    delParams.delayFeedback = state.returnBus.delayFeedback;
    delParams.delayMix = 0.95f;
    delayReturnFx_.setParams(delParams);

    const int scSamples = std::max(4096, blockSize_ * 2);
    for (const auto& t : state.tracks) {
        auto it = trackRuntimes_.find(t.id);
        TrackRuntime* rtPtr = nullptr;
        if (it == trackRuntimes_.end()) {
            auto rt = std::make_unique<TrackRuntime>();
            rt->trackId = t.id;
            rt->synth.prepare(sampleRate_);
            rt->epiano.prepare(sampleRate_);
            rt->drums.prepare(sampleRate_);
            rt->sampler.prepare(sampleRate_);
            rt->chordTrigger.reset();
            rt->arp.reset();
            rt->fx.prepare(sampleRate_);
            rt->sidechainBuf.setSize(2, scSamples, false, true, false);
            rt->sidechainBuf.clear();
            rt->busInputBuf.setSize(2, scSamples, false, true, false);
            rt->busInputBuf.clear();
            rtPtr = rt.get();
            trackRuntimes_[t.id] = std::move(rt);
        } else {
            rtPtr = it->second.get();
        }
        rtPtr->synth.setParams(t.synthParams);
        rtPtr->epiano.setParams(t.epianoParams);
        rtPtr->chordTrigger.setParams(t.chordTrigger);
        rtPtr->arp.setParams(t.arp);
        rtPtr->fx.setParams(t.fx);

        std::shared_ptr<DrumPadSampleData> samplerAsset;
        if (!t.samplerParams.samplePath.empty()) {
            if (auto sIt = drumSampleCache_.find(t.samplerParams.samplePath); sIt != drumSampleCache_.end()) {
                samplerAsset = sIt->second;
            }
        }
        rtPtr->sampler.setParams(t.samplerParams, samplerAsset);
        rtPtr->drums.clearCustomPads();
        for (const auto& pad : t.drumPads) {
            std::shared_ptr<DrumPadSampleData> sample;
            if (!pad.samplePath.empty()) {
                if (auto sIt = drumSampleCache_.find(pad.samplePath); sIt != drumSampleCache_.end()) {
                    sample = sIt->second;
                }
            }
            rtPtr->drums.setPadConfig(pad.pitch, pad, sample);
        }
    }
}

ProjectState AudioEngine::getProjectState() const {
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    return project_;
}

void AudioEngine::setProjectState(const ProjectState& state) {
    transport_.setBpm(state.bpm);
    transport_.setTimeSignature(state.timeSigNum, state.timeSigDen);
    transport_.setLoop(state.loopEnabled, state.loopStartBeat, state.loopEndBeat);
    transport_.setMetronomeEnabled(state.metronomeEnabled);

    const juce::SpinLock::ScopedLockType lock(graphLock_);
    project_ = state;
    ensureTrackRuntimesLocked(project_);
}

void AudioEngine::play() {
    transport_.resetMetronomeTracker();
    transport_.play();
}

void AudioEngine::stop() {
    const bool wasRec = transport_.isRecording() || activeRecorderCount_.load(std::memory_order_relaxed) > 0;
    transport_.stop();
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        for (auto& [id, rt] : trackRuntimes_) {
            rt->synth.allNotesOff();
        }
    }
    if (wasRec) {
        stopMultitrackRecording();
    }
}

// Phase 2: Hybrid Session View Controls
ProjectState AudioEngine::launchSessionClip(const std::string& trackId, int sceneIndex) {
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        for (auto& t : project_.tracks) {
            if (t.id == trackId) {
                bool slotHasClip = false;
                for (auto& s : t.sessionSlots) {
                    if (s.sceneIndex == sceneIndex && s.hasClip) {
                        slotHasClip = true;
                        s.state = "playing";
                    } else {
                        s.state = s.hasClip ? "stopped" : "empty";
                    }
                }
                t.playbackSource = "session";
                t.activeSessionScene = slotHasClip ? sceneIndex : -1;
                if (auto it = trackRuntimes_.find(t.id); it != trackRuntimes_.end()) {
                    it->second->synth.allNotesOff();
                }
                break;
            }
        }
    }
    if (!transport_.isPlaying()) {
        transport_.resetMetronomeTracker();
        transport_.play();
    }
    return getProjectState();
}

ProjectState AudioEngine::stopSessionTrack(const std::string& trackId) {
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        for (auto& t : project_.tracks) {
            if (t.id == trackId) {
                t.playbackSource = "session";
                t.activeSessionScene = -1;
                for (auto& s : t.sessionSlots) {
                    s.state = s.hasClip ? "stopped" : "empty";
                }
                if (auto it = trackRuntimes_.find(t.id); it != trackRuntimes_.end()) {
                    it->second->synth.allNotesOff();
                }
                break;
            }
        }
    }
    return getProjectState();
}

ProjectState AudioEngine::launchSessionScene(int sceneIndex) {
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        for (auto& t : project_.tracks) {
            bool slotHasClip = false;
            for (auto& s : t.sessionSlots) {
                if (s.sceneIndex == sceneIndex && s.hasClip) {
                    slotHasClip = true;
                    s.state = "playing";
                } else {
                    s.state = s.hasClip ? "stopped" : "empty";
                }
            }
            t.playbackSource = "session";
            t.activeSessionScene = slotHasClip ? sceneIndex : -1;
            if (auto it = trackRuntimes_.find(t.id); it != trackRuntimes_.end()) {
                it->second->synth.allNotesOff();
            }
        }
    }
    if (!transport_.isPlaying()) {
        transport_.resetMetronomeTracker();
        transport_.play();
    }
    return getProjectState();
}

ProjectState AudioEngine::returnAllToArrangement() {
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        for (auto& t : project_.tracks) {
            t.playbackSource = "arrangement";
            t.activeSessionScene = -1;
            for (auto& s : t.sessionSlots) {
                s.state = s.hasClip ? "stopped" : "empty";
            }
            if (auto it = trackRuntimes_.find(t.id); it != trackRuntimes_.end()) {
                it->second->synth.allNotesOff();
            }
        }
    }
    return getProjectState();
}

bool AudioEngine::startMultitrackRecording(int& outArmedCount, std::string& outError) {
    outArmedCount = 0;

    if (activeRecorderCount_.load(std::memory_order_relaxed) > 0) {
        stopMultitrackRecording();
    }

    const ProjectState snap = getProjectState();
    std::vector<Track> armedAudioTracks;
    std::vector<Track> armedMidiTracks;
    for (const auto& t : snap.tracks) {
        if (!t.armed) continue;
        if (t.type == "audio" && t.inputChannel >= 0) {
            armedAudioTracks.push_back(t);
        } else if (t.type != "audio") {
            armedMidiTracks.push_back(t);
        }
    }

    if (armedAudioTracks.empty() && armedMidiTracks.empty()) {
        outError = "Belum ada Track yang di-Arm. Klik tombol merah 'R' pada minimal 1 Audio atau MIDI Track dulu!";
        return false;
    }

    if (!armedAudioTracks.empty() && numActiveInputs_ <= 0) {
        outError = "Tidak ada Audio Input aktif. Buka menu 'Mixer I/O' untuk memilih ASIO Mixer / Audio Interface.";
        return false;
    }

    const double startBeat = transport_.getPlayheadBeat();
    recordStartBeat_.store(startBeat, std::memory_order_relaxed);

    std::vector<std::unique_ptr<ActiveTrackRecorder>> newAudioRecorders;
    if (!armedAudioTracks.empty()) {
        auto now = juce::Time::getCurrentTime();
        auto sessionName = "Session_" + now.formatted("%Y%m%d_%H%M%S");
        auto recDir = juce::File("D:\\Felix_DAW\\recordings").getChildFile(sessionName);
        if (!recDir.createDirectory()) {
            recDir = juce::File::getSpecialLocation(juce::File::userMusicDirectory)
                         .getChildFile("FelixDAW_Recordings")
                         .getChildFile(sessionName);
            recDir.createDirectory();
        }

        juce::WavAudioFormat wavFormat;
        int trackIdx = 1;
        for (const auto& t : armedAudioTracks) {
            const int numCh = t.inputStereo ? 2 : 1;
            auto fileName = juce::String::formatted("%02d_", trackIdx++)
                          + sanitizeFileName(t.name)
                          + "_In" + juce::String(t.inputChannel + 1)
                          + (t.inputStereo ? ("-" + juce::String(t.inputChannel + 2)) : "")
                          + ".wav";
            auto outFile = recDir.getChildFile(fileName);

            std::unique_ptr<juce::OutputStream> stream(outFile.createOutputStream());
            if (!stream) continue;

            auto options = juce::AudioFormatWriterOptions{}
                .withSampleRate(sampleRate_)
                .withNumChannels(numCh)
                .withBitsPerSample(24);
            auto writer = wavFormat.createWriterFor(stream, options);
            if (!writer) continue;

            auto rec = std::make_unique<ActiveTrackRecorder>();
            rec->trackId = t.id;
            rec->trackName = t.name;
            rec->file = outFile;
            rec->inputChannel = t.inputChannel;
            rec->stereo = t.inputStereo;
            rec->startBeat = startBeat;
            rec->writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter>(
                writer.release(), recordWriterThread_, 65536);

            newAudioRecorders.push_back(std::move(rec));
        }
    }

    std::unordered_map<std::string, ActiveMidiTrackRecorder> newMidiRecorders;
    for (const auto& t : armedMidiTracks) {
        ActiveMidiTrackRecorder mr;
        mr.trackId = t.id;
        mr.startBeat = startBeat;
        newMidiRecorders[t.id] = std::move(mr);
    }

    outArmedCount = static_cast<int>(newAudioRecorders.size() + newMidiRecorders.size());
    if (outArmedCount == 0) {
        outError = "Gagal membuka file rekaman di disk.";
        return false;
    }

    {
        const juce::SpinLock::ScopedLockType lock(recordLock_);
        activeRecorders_ = std::move(newAudioRecorders);
        activeMidiRecorders_ = std::move(newMidiRecorders);
        activeRecorderCount_.store(outArmedCount, std::memory_order_release);
    }

    transport_.resetMetronomeTracker();
    transport_.setRecording(true);
    return true;
}

bool AudioEngine::stopMultitrackRecording() {
    const double endBeat = transport_.getPlayheadBeat();
    transport_.setRecording(false);

    std::vector<std::unique_ptr<ActiveTrackRecorder>> finishedAudio;
    std::unordered_map<std::string, ActiveMidiTrackRecorder> finishedMidi;
    {
        const juce::SpinLock::ScopedLockType lock(recordLock_);
        finishedAudio.swap(activeRecorders_);
        finishedMidi.swap(activeMidiRecorders_);
        activeRecorderCount_.store(0, std::memory_order_release);
    }

    if (finishedAudio.empty() && finishedMidi.empty()) return false;

    struct CompletedTake {
        std::string trackId;
        std::string trackName;
        juce::File file;
        double startBeat = 0.0;
    };
    std::vector<CompletedTake> audioTakes;
    audioTakes.reserve(finishedAudio.size());
    for (auto& rec : finishedAudio) {
        if (rec->writer) {
            rec->writer.reset(); // flushes and closes WAV file cleanly
        }
        audioTakes.push_back({ rec->trackId, rec->trackName, rec->file, rec->startBeat });
    }
    finishedAudio.clear();

    bool anyAdded = false;
    auto proj = getProjectState();

    // Insert finalized WAV clips (packs into Logic-style Take Folder if recording over existing clip!)
    for (const auto& take : audioTakes) {
        Clip newClip;
        std::string err;
        if (loadAudioClipAsset(take.file, newClip, err)) {
            newClip.startBeat = take.startBeat;
            for (auto& t : proj.tracks) {
                if (t.id == take.trackId) {
                    Clip* existingFolder = nullptr;
                    for (auto& c : t.clips) {
                        if (c.kind == "audio" && std::fabs(c.startBeat - take.startBeat) <= 0.5) {
                            existingFolder = &c;
                            break;
                        }
                    }
                    if (existingFolder) {
                        if (existingFolder->takes.empty()) {
                            existingFolder->takes.push_back({
                                generateSimpleId("take"),
                                "Take 1",
                                existingFolder->filePath,
                                existingFolder->lengthBeats,
                                existingFolder->peaks
                            });
                        }
                        const int nextNum = static_cast<int>(existingFolder->takes.size()) + 1;
                        existingFolder->takes.push_back({
                            generateSimpleId("take"),
                            "Take " + std::to_string(nextNum),
                            newClip.filePath,
                            newClip.lengthBeats,
                            newClip.peaks
                        });
                        existingFolder->activeTakeIndex = nextNum - 1;
                        existingFolder->filePath = newClip.filePath;
                        existingFolder->lengthBeats = std::max(existingFolder->lengthBeats, newClip.lengthBeats);
                        existingFolder->peaks = newClip.peaks;
                    } else {
                        newClip.takes.push_back({
                            generateSimpleId("take"),
                            "Take 1",
                            newClip.filePath,
                            newClip.lengthBeats,
                            newClip.peaks
                        });
                        newClip.activeTakeIndex = 0;
                        t.clips.push_back(newClip);
                    }
                    anyAdded = true;
                    break;
                }
            }
        }
    }

    // Insert finalized live MIDI clips
    for (auto& [tid, mr] : finishedMidi) {
        for (const auto& openN : mr.openNotes) {
            const double len = std::max(0.125, endBeat - openN.startBeat);
            mr.completedNotes.push_back({
                generateSimpleId("rmn"),
                openN.pitch,
                std::max(0.0, openN.startBeat - mr.startBeat),
                len,
                openN.velocity
            });
        }
        if (!mr.completedNotes.empty()) {
            Clip midiClip;
            midiClip.id = generateSimpleId("mclip");
            midiClip.kind = "midi";
            midiClip.name = "Recorded MIDI";
            midiClip.startBeat = mr.startBeat;
            midiClip.lengthBeats = std::max(2.0, std::ceil((endBeat - mr.startBeat) * 2.0) / 2.0);
            midiClip.notes = std::move(mr.completedNotes);
            for (auto& t : proj.tracks) {
                if (t.id == tid) {
                    t.clips.push_back(std::move(midiClip));
                    anyAdded = true;
                    break;
                }
            }
        }
    }

    if (anyAdded) {
        setProjectState(proj);
        if (onProjectUpdated_) {
            auto cb = onProjectUpdated_;
            juce::MessageManager::callAsync([cb = std::move(cb), proj = std::move(proj)]() {
                cb(proj);
            });
        }
    }
    return anyAdded;
}

void AudioEngine::setPlayheadBeat(double beat) {
    transport_.setPlayheadBeat(beat);
    transport_.resetMetronomeTracker();
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    for (auto& [id, rt] : trackRuntimes_) {
        rt->synth.allNotesOff();
        rt->epiano.allNotesOff();
        rt->sampler.allNotesOff();
    }
}

void AudioEngine::setBpm(double bpm) {
    transport_.setBpm(bpm);
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    project_.bpm = transport_.getBpm();
}

void AudioEngine::setTimeSignature(int num, int den) {
    transport_.setTimeSignature(num, den);
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    project_.timeSigNum = transport_.getTimeSigNum();
    project_.timeSigDen = transport_.getTimeSigDen();
}

void AudioEngine::setLoop(bool enabled, double startBeat, double endBeat) {
    transport_.setLoop(enabled, startBeat, endBeat);
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    project_.loopEnabled = enabled;
    project_.loopStartBeat = transport_.getLoopStartBeat();
    project_.loopEndBeat = transport_.getLoopEndBeat();
}

void AudioEngine::setMetronome(bool enabled) {
    transport_.setMetronomeEnabled(enabled);
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    project_.metronomeEnabled = enabled;
}

void AudioEngine::triggerLiveNote(const std::string& trackId, int pitch, float velocity, bool isNoteOn) {
    int trackIdx = -1;
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        for (size_t i = 0; i < project_.tracks.size(); ++i) {
            if (project_.tracks[i].id == trackId) {
                trackIdx = static_cast<int>(i);
                break;
            }
        }
    }
    if (trackIdx < 0) return;

    // If MIDI recording is active on this track, capture note timestamp!
    if (transport_.isRecording()) {
        const double beatNow = transport_.getPlayheadBeat();
        const juce::SpinLock::ScopedLockType recLock(recordLock_);
        auto it = activeMidiRecorders_.find(trackId);
        if (it != activeMidiRecorders_.end()) {
            auto& mr = it->second;
            if (isNoteOn) {
                mr.openNotes.push_back({ pitch, beatNow, std::clamp(static_cast<int>(velocity * 127.0f), 1, 127) });
            } else {
                for (auto oit = mr.openNotes.begin(); oit != mr.openNotes.end(); ++oit) {
                    if (oit->pitch == pitch) {
                        mr.completedNotes.push_back({
                            generateSimpleId("rmn"),
                            oit->pitch,
                            std::max(0.0, oit->startBeat - mr.startBeat),
                            std::max(0.125, beatNow - oit->startBeat),
                            oit->velocity
                        });
                        mr.openNotes.erase(oit);
                        break;
                    }
                }
            }
        }
    }

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    liveMidiFifo_.prepareToWrite(1, start1, size1, start2, size2);
    if (size1 > 0) {
        liveMidiQueue_[static_cast<size_t>(start1)] = LiveMidiEvent{ trackIdx, pitch, velocity, isNoteOn, false, 0, 0 };
        liveMidiFifo_.finishedWrite(1);
    }
}

void AudioEngine::triggerLiveCC(const std::string& trackId, int ccNumber, int ccValue) {
    int trackIdx = -1;
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        for (size_t i = 0; i < project_.tracks.size(); ++i) {
            if (project_.tracks[i].id == trackId) {
                trackIdx = static_cast<int>(i);
                // Direct hardware CC7 (Volume) & CC74 (Cutoff) real-time control
                const float norm = std::clamp(static_cast<float>(ccValue) / 127.0f, 0.0f, 1.0f);
                if (ccNumber == 7) {
                    project_.tracks[i].volumeDb = -48.0f + norm * 54.0f;
                } else if (ccNumber == 74) {
                    project_.tracks[i].synthParams.cutoffHz = 120.0f * std::pow(120.0f, norm);
                    project_.tracks[i].epianoParams.brightness = norm;
                    if (auto rtIt = trackRuntimes_.find(trackId); rtIt != trackRuntimes_.end()) {
                        rtIt->second->synth.setParams(project_.tracks[i].synthParams);
                        rtIt->second->epiano.setParams(project_.tracks[i].epianoParams);
                    }
                }
                break;
            }
        }
    }
    if (trackIdx < 0) return;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    liveMidiFifo_.prepareToWrite(1, start1, size1, start2, size2);
    if (size1 > 0) {
        liveMidiQueue_[static_cast<size_t>(start1)] = LiveMidiEvent{ trackIdx, 0, 0.0f, false, true, ccNumber, ccValue };
        liveMidiFifo_.finishedWrite(1);
    }
}

juce::File AudioEngine::getAutoBackupFile() const {
    return juce::File("D:\\Felix_DAW").getChildFile(".sonar_autosave.fdaw");
}

bool AudioEngine::hasAutoBackup() const {
    auto f = getAutoBackupFile();
    return f.existsAsFile() && f.getSize() > 32;
}

bool AudioEngine::saveAutoBackup() const {
    std::string dummyErr;
    return saveProjectToFile(getAutoBackupFile(), dummyErr);
}

bool AudioEngine::loadAutoBackup(ProjectState& outState, std::string& outError) {
    return loadProjectFromFile(getAutoBackupFile(), outState, outError);
}

bool AudioEngine::loadAudioClipAsset(const juce::File& file, Clip& outClip, std::string& outError) {
    if (!file.existsAsFile()) {
        outError = "Audio file does not exist.";
        return false;
    }

    std::unique_ptr<juce::AudioFormatReader> reader(audioFormatManager_.createReaderFor(file));
    if (!reader) {
        outError = "Unsupported audio format: " + file.getFileExtension().toStdString();
        return false;
    }

    const int64_t totalSamples = static_cast<int64_t>(reader->lengthInSamples);
    if (totalSamples <= 0) {
        outError = "Audio file is empty.";
        return false;
    }

    const int numSamples = static_cast<int>(std::min<int64_t>(totalSamples, static_cast<int64_t>(reader->sampleRate * 1800.0)));
    auto asset = std::make_shared<DecodedAudioAsset>();
    asset->filePath = file.getFullPathName().toStdString();
    asset->sampleRate = reader->sampleRate;
    asset->buffer.setSize(2, numSamples, false, true, false);

    if (reader->numChannels == 1) {
        reader->read(&asset->buffer, 0, numSamples, 0, true, false);
        asset->buffer.copyFrom(1, 0, asset->buffer, 0, 0, numSamples);
    } else {
        reader->read(&asset->buffer, 0, numSamples, 0, true, true);
    }

    constexpr int kNumPeaks = 128;
    asset->overviewPeaks.resize(kNumPeaks, 0.0f);
    const int samplesPerBin = std::max(1, numSamples / kNumPeaks);
    const float* chL = asset->buffer.getReadPointer(0);
    const float* chR = asset->buffer.getReadPointer(1);
    for (int b = 0; b < kNumPeaks; ++b) {
        int start = b * samplesPerBin;
        int end = std::min(numSamples, start + samplesPerBin);
        float pk = 0.0f;
        for (int s = start; s < end; ++s) {
            pk = std::max(pk, std::max(std::fabs(chL[s]), std::fabs(chR[s])));
        }
        asset->overviewPeaks[static_cast<size_t>(b)] = pk;
    }

    const double durationSec = static_cast<double>(numSamples) / std::max(8000.0, reader->sampleRate);
    const double durationBeats = std::max(0.5, durationSec * (transport_.getBpm() / 60.0));

    outClip.id = generateSimpleId("aclip");
    outClip.kind = "audio";
    outClip.name = file.getFileNameWithoutExtension().toStdString();
    outClip.filePath = asset->filePath;
    outClip.lengthBeats = durationBeats;
    outClip.offsetBeats = 0.0;
    outClip.gainDb = 0.0f;
    outClip.peaks = asset->overviewPeaks;

    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        audioAssets_[asset->filePath] = asset;
    }
    return true;
}

bool AudioEngine::loadDrumPadSample(const std::string& trackId, int pitch, const juce::File& file, std::string& outError) {
    if (!file.existsAsFile()) {
        outError = "Sample file not found.";
        return false;
    }
    std::unique_ptr<juce::AudioFormatReader> reader(audioFormatManager_.createReaderFor(file));
    if (!reader) {
        outError = "Unsupported drum sample format: " + file.getFileExtension().toStdString();
        return false;
    }
    const int64_t totalSamples = static_cast<int64_t>(reader->lengthInSamples);
    if (totalSamples <= 0) {
        outError = "Sample file is empty.";
        return false;
    }

    // Cap single drum pad one-shot to 30 seconds
    const int numSamples = static_cast<int>(std::min<int64_t>(totalSamples, static_cast<int64_t>(reader->sampleRate * 30.0)));
    auto sample = std::make_shared<DrumPadSampleData>();
    sample->filePath = file.getFullPathName().toStdString();
    sample->sampleRate = reader->sampleRate;
    sample->buffer.setSize(2, numSamples, false, true, false);
    if (reader->numChannels == 1) {
        reader->read(&sample->buffer, 0, numSamples, 0, true, false);
        sample->buffer.copyFrom(1, 0, sample->buffer, 0, 0, numSamples);
    } else {
        reader->read(&sample->buffer, 0, numSamples, 0, true, true);
    }

    const juce::SpinLock::ScopedLockType lock(graphLock_);
    drumSampleCache_[sample->filePath] = sample;

    for (auto& t : project_.tracks) {
        if (t.id == trackId) {
            bool updated = false;
            for (auto& pad : t.drumPads) {
                if (pad.pitch == pitch) {
                    pad.name = file.getFileNameWithoutExtension().toStdString();
                    pad.samplePath = sample->filePath;
                    updated = true;
                    break;
                }
            }
            if (!updated) {
                DrumPadConfig cfg;
                cfg.pitch = pitch;
                cfg.name = file.getFileNameWithoutExtension().toStdString();
                cfg.samplePath = sample->filePath;
                t.drumPads.push_back(std::move(cfg));
            }
            ensureTrackRuntimesLocked(project_);
            return true;
        }
    }
    outError = "Track not found.";
    return false;
}

void AudioEngine::clearDrumPadSample(const std::string& trackId, int pitch) {
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    for (auto& t : project_.tracks) {
        if (t.id == trackId) {
            for (auto& pad : t.drumPads) {
                if (pad.pitch == pitch) {
                    pad.samplePath.clear();
                    pad.name.clear();
                }
            }
            ensureTrackRuntimesLocked(project_);
            return;
        }
    }
}

bool AudioEngine::loadSamplerFile(const std::string& trackId, const juce::File& file, std::string& outError) {
    if (!file.existsAsFile()) {
        outError = "Sampler audio file not found.";
        return false;
    }
    std::unique_ptr<juce::AudioFormatReader> reader(audioFormatManager_.createReaderFor(file));
    if (!reader) {
        outError = "Unsupported sampler audio format.";
        return false;
    }
    const int64_t totalSamples = static_cast<int64_t>(reader->lengthInSamples);
    if (totalSamples <= 0) {
        outError = "Audio file is empty.";
        return false;
    }

    const int numSamples = static_cast<int>(std::min<int64_t>(totalSamples, static_cast<int64_t>(reader->sampleRate * 45.0)));
    auto sample = std::make_shared<DrumPadSampleData>();
    sample->filePath = file.getFullPathName().toStdString();
    sample->sampleRate = reader->sampleRate;
    sample->buffer.setSize(2, numSamples, false, true, false);
    if (reader->numChannels == 1) {
        reader->read(&sample->buffer, 0, numSamples, 0, true, false);
        sample->buffer.copyFrom(1, 0, sample->buffer, 0, 0, numSamples);
    } else {
        reader->read(&sample->buffer, 0, numSamples, 0, true, true);
    }

    const juce::SpinLock::ScopedLockType lock(graphLock_);
    drumSampleCache_[sample->filePath] = sample;
    for (auto& t : project_.tracks) {
        if (t.id == trackId) {
            t.instrumentType = "sampler";
            t.samplerParams.samplePath = sample->filePath;
            t.samplerParams.sampleName = file.getFileNameWithoutExtension().toStdString();
            ensureTrackRuntimesLocked(project_);
            return true;
        }
    }
    outError = "Track not found.";
    return false;
}

bool AudioEngine::importMidiFile(const juce::File& file, int& outTracksImported, std::string& outError) {
    outTracksImported = 0;
    if (!file.existsAsFile()) {
        outError = "MIDI file not found.";
        return false;
    }
    juce::FileInputStream fis(file);
    if (!fis.openedOk()) {
        outError = "Could not open MIDI file.";
        return false;
    }
    juce::MidiFile midiFile;
    if (!midiFile.readFrom(fis)) {
        outError = "Invalid Standard MIDI (.mid) file.";
        return false;
    }

    const short timeFormat = midiFile.getTimeFormat();
    const double ticksPerQuarter = (timeFormat > 0) ? static_cast<double>(timeFormat) : 480.0;

    auto proj = getProjectState();
    const char* palette[6] = { "#38bdf8", "#a78bfa", "#34d399", "#fbbf24", "#f97316", "#fb7185" };

    for (int ti = 0; ti < midiFile.getNumTracks(); ++ti) {
        const auto* seq = midiFile.getTrack(ti);
        if (!seq) continue;

        juce::MidiMessageSequence copy(*seq);
        copy.updateMatchedPairs();

        std::vector<MidiNote> notes;
        double maxBeat = 4.0;
        bool isDrumChannel = false;
        std::string trackLabel;

        for (int ei = 0; ei < copy.getNumEvents(); ++ei) {
            const auto* holder = copy.getEventPointer(ei);
            if (!holder) continue;
            const auto& msg = holder->message;
            if (msg.isTrackNameEvent()) {
                trackLabel = msg.getTextFromTextMetaEvent().toStdString();
            }
            if (msg.isNoteOn() && msg.getVelocity() > 0) {
                if (msg.getChannel() == 10) isDrumChannel = true;
                const double startBeat = std::max(0.0, msg.getTimeStamp() / ticksPerQuarter);
                double lenBeats = 0.5;
                if (holder->noteOffObject) {
                    const double offBeat = holder->noteOffObject->message.getTimeStamp() / ticksPerQuarter;
                    lenBeats = std::max(0.0625, offBeat - startBeat);
                }
                notes.push_back({
                    generateSimpleId("imn"),
                    std::clamp(msg.getNoteNumber(), 0, 127),
                    startBeat,
                    lenBeats,
                    std::clamp(static_cast<int>(msg.getVelocity()), 1, 127)
                });
                maxBeat = std::max(maxBeat, startBeat + lenBeats);
            }
        }

        if (notes.empty()) continue;

        Track nt;
        nt.id = generateSimpleId("trk_mid");
        nt.name = !trackLabel.empty()
                      ? trackLabel
                      : (file.getFileNameWithoutExtension().toStdString() + " #" + std::to_string(outTracksImported + 1));
        nt.type = isDrumChannel ? "drum" : "midi";
        nt.color = palette[(proj.tracks.size()) % 6];
        nt.volumeDb = -2.0f;
        nt.instrumentType = isDrumChannel ? "drum_rack" : "poly_synth";

        Clip clip;
        clip.id = generateSimpleId("mclip");
        clip.kind = "midi";
        clip.name = nt.name;
        clip.startBeat = 0.0;
        clip.lengthBeats = std::max(4.0, std::ceil(maxBeat / 4.0) * 4.0);
        clip.notes = std::move(notes);
        nt.clips.push_back(std::move(clip));

        proj.tracks.push_back(std::move(nt));
        ++outTracksImported;
    }

    if (outTracksImported == 0) {
        outError = "MIDI file contained no musical note events.";
        return false;
    }

    setProjectState(proj);
    return true;
}

bool AudioEngine::exportMidiFile(const juce::File& file, std::string& outError) const {
    const ProjectState snap = getProjectState();
    juce::MidiFile midiFile;
    constexpr int kTpq = 480;
    midiFile.setTicksPerQuarterNote(kTpq);

    // Track 0: Tempo & Time Signature meta track
    {
        juce::MidiMessageSequence meta;
        const int microsPerQuarter = static_cast<int>(std::round(60000000.0 / std::max(20.0, snap.bpm)));
        meta.addEvent(juce::MidiMessage::tempoMetaEvent(microsPerQuarter), 0.0);
        meta.addEvent(juce::MidiMessage::timeSignatureMetaEvent(snap.timeSigNum, snap.timeSigDen), 0.0);
        midiFile.addTrack(meta);
    }

    int midiCh = 1;
    for (const auto& t : snap.tracks) {
        if (t.type == "audio" || t.type == "bus") continue;
        juce::MidiMessageSequence seq;
        seq.addEvent(juce::MidiMessage::textMetaEvent(3, juce::String(t.name)), 0.0);
        const int ch = (t.type == "drum") ? 10 : std::clamp(midiCh++, 1, 16);

        for (const auto& c : t.clips) {
            if (c.kind != "midi") continue;
            for (const auto& n : c.notes) {
                const double onTick = (c.startBeat + n.startBeat) * kTpq;
                const double offTick = (c.startBeat + n.startBeat + n.lengthBeats) * kTpq;
                seq.addEvent(juce::MidiMessage::noteOn(ch, n.pitch, static_cast<juce::uint8>(std::clamp(n.velocity, 1, 127))), onTick);
                seq.addEvent(juce::MidiMessage::noteOff(ch, n.pitch), offTick);
            }
        }
        seq.sort();
        midiFile.addTrack(seq);
    }

    std::unique_ptr<juce::FileOutputStream> fos(file.createOutputStream());
    if (!fos || !fos->openedOk()) {
        outError = "Could not open .mid file for writing.";
        return false;
    }
    if (!midiFile.writeTo(*fos)) {
        outError = "Failed writing MIDI file.";
        return false;
    }
    return true;
}

bool AudioEngine::bounceTrackToAudio(const std::string& trackId, std::string& outError) {
    stop();
    const ProjectState orig = getProjectState();
    std::string trackName = "Bounce";
    bool found = false;
    for (const auto& t : orig.tracks) {
        if (t.id == trackId) {
            trackName = t.name;
            found = true;
            break;
        }
    }
    if (!found) {
        outError = "Track not found.";
        return false;
    }

    // Solo only target track temporarily and render offline WAV!
    ProjectState temp = orig;
    for (auto& t : temp.tracks) {
        t.solo = (t.id == trackId);
        t.muted = false;
        t.routeToBusId.clear(); // Render straight to Master
    }
    setProjectState(temp);

    auto bounceDir = juce::File("D:\\Felix_DAW\\recordings\\Bounces");
    bounceDir.createDirectory();
    auto now = juce::Time::getCurrentTime();
    auto outFile = bounceDir.getChildFile(sanitizeFileName(trackName) + "_Bounce_" + now.formatted("%H%M%S") + ".wav");

    bool ok = exportProjectToWav(outFile, outError);
    setProjectState(orig);
    if (!ok) return false;

    Clip bouncedClip;
    if (!loadAudioClipAsset(outFile, bouncedClip, outError)) return false;
    bouncedClip.startBeat = 0.0;

    auto nextProj = getProjectState();
    Track bt;
    bt.id = generateSimpleId("trk_bnc");
    bt.name = trackName + " (Bounced)";
    bt.type = "audio";
    bt.color = "#34d399";
    bt.instrumentType = "none";
    bt.clips.push_back(std::move(bouncedClip));
    nextProj.tracks.push_back(std::move(bt));
    setProjectState(nextProj);
    return true;
}

void AudioEngine::setInspectedTrackId(const std::string& trackId) {
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    inspectedTrackId_ = trackId;
}

bool AudioEngine::sliceAudioClipToDrumRack(const std::string& trackId,
                                           const std::string& clipId,
                                           int& outSliceCount,
                                           std::string& outError)
{
    outSliceCount = 0;
    Clip targetClip;
    std::shared_ptr<DecodedAudioAsset> asset;
    double bpm = 122.0;

    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        bpm = project_.bpm;
        bool found = false;
        for (const auto& t : project_.tracks) {
            if (t.id != trackId) continue;
            for (const auto& c : t.clips) {
                if (c.id == clipId && c.kind == "audio") {
                    targetClip = c;
                    found = true;
                    break;
                }
            }
            if (found) break;
        }
        if (!found || targetClip.filePath.empty()) {
            outError = "Audio clip tidak ditemukan untuk di-slice.";
            return false;
        }
        if (auto it = audioAssets_.find(targetClip.filePath); it != audioAssets_.end()) {
            asset = it->second;
        }
    }

    if (!asset) {
        Clip tmp;
        if (!loadAudioClipAsset(juce::File(targetClip.filePath), tmp, outError)) {
            return false;
        }
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        if (auto it = audioAssets_.find(targetClip.filePath); it != audioAssets_.end()) {
            asset = it->second;
        }
    }
    if (!asset || asset->buffer.getNumSamples() < 256) {
        outError = "Audio asset terlalu pendek untuk di-slice.";
        return false;
    }

    static constexpr int kDrumPadPitches[12] = { 36, 37, 38, 39, 41, 42, 43, 45, 46, 49, 51, 40 };
    const auto regions = TransientSlicer::detectSlices(asset->buffer, asset->sampleRate, 12, 0.55f);
    if (regions.empty()) {
        outError = "Tidak ada transient audio yang terdeteksi.";
        return false;
    }

    juce::File slicesDir = juce::File("D:\\Felix_DAW\\recordings\\Slices");
    slicesDir.createDirectory();
    const juce::String baseName = sanitizeFileName(targetClip.name);
    const std::string batchTag = generateSimpleId("sl");
    juce::WavAudioFormat wavFormat;

    Track slicedTrack;
    slicedTrack.id = generateSimpleId("trk_slice");
    slicedTrack.name = targetClip.name + " (Sliced)";
    slicedTrack.type = "drum";
    slicedTrack.color = "#f97316";
    slicedTrack.volumeDb = 0.0f;
    slicedTrack.instrumentType = "drum_rack";
    for (int s = 0; s < 4; ++s) {
        slicedTrack.sessionSlots.push_back({ s, false, {}, "empty" });
    }

    Clip midiClip;
    midiClip.id = generateSimpleId("mclip_sl");
    midiClip.kind = "midi";
    midiClip.name = targetClip.name + " Slices";
    midiClip.startBeat = targetClip.startBeat;
    midiClip.lengthBeats = std::max(1.0, targetClip.lengthBeats);

    const double beatsPerSec = std::max(20.0, bpm) / 60.0;
    const int count = std::min<int>(12, static_cast<int>(regions.size()));

    for (int i = 0; i < count; ++i) {
        const auto& r = regions[static_cast<size_t>(i)];
        const int len = std::max(64, r.endSample - r.startSample);
        auto sample = std::make_shared<DrumPadSampleData>();
        sample->sampleRate = asset->sampleRate;
        sample->buffer.setSize(2, len, false, true, false);
        sample->buffer.copyFrom(0, 0, asset->buffer, 0, r.startSample, len);
        sample->buffer.copyFrom(1, 0, asset->buffer, 1, r.startSample, len);

        // Micro 2ms fade-in/out de-click on slice boundaries
        const int fadeLen = std::min(len / 4, std::max(16, static_cast<int>(asset->sampleRate * 0.002)));
        for (int k = 0; k < fadeLen; ++k) {
            const float g = static_cast<float>(k) / static_cast<float>(fadeLen);
            sample->buffer.setSample(0, k, sample->buffer.getSample(0, k) * g);
            sample->buffer.setSample(1, k, sample->buffer.getSample(1, k) * g);
            const int tailIdx = len - 1 - k;
            sample->buffer.setSample(0, tailIdx, sample->buffer.getSample(0, tailIdx) * g);
            sample->buffer.setSample(1, tailIdx, sample->buffer.getSample(1, tailIdx) * g);
        }

        juce::File sliceFile = slicesDir.getChildFile(
            baseName + "_" + juce::String(batchTag) + "_s" + juce::String(i + 1).paddedLeft('0', 2) + ".wav");
        std::unique_ptr<juce::OutputStream> stream(sliceFile.createOutputStream());
        if (stream) {
            auto opts = juce::AudioFormatWriterOptions{}
                .withSampleRate(asset->sampleRate)
                .withNumChannels(2)
                .withBitsPerSample(24);
            if (auto writer = wavFormat.createWriterFor(stream, opts)) {
                writer->writeFromAudioSampleBuffer(sample->buffer, 0, len);
            }
        }
        sample->filePath = sliceFile.getFullPathName().toStdString();

        const int pitch = kDrumPadPitches[i];
        DrumPadConfig pad;
        pad.pitch = pitch;
        pad.name = "Slice " + std::to_string(i + 1);
        pad.samplePath = sample->filePath;
        slicedTrack.drumPads.push_back(pad);

        const double onsetBeats = (static_cast<double>(r.startSample) / asset->sampleRate) * beatsPerSec;
        const double durBeats = std::max(0.125, (static_cast<double>(len) / asset->sampleRate) * beatsPerSec);
        midiClip.notes.push_back({
            generateSimpleId("sn"),
            pitch,
            onsetBeats,
            durBeats,
            110
        });
        midiClip.lengthBeats = std::max(midiClip.lengthBeats, onsetBeats + durBeats);

        {
            const juce::SpinLock::ScopedLockType lock(graphLock_);
            drumSampleCache_[sample->filePath] = sample;
        }
    }

    slicedTrack.clips.push_back(std::move(midiClip));
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        project_.tracks.push_back(std::move(slicedTrack));
        ensureTrackRuntimesLocked(project_);
    }

    outSliceCount = count;
    return true;
}

bool AudioEngine::attachVst3PluginToTrack(
    const std::string& trackId,
    const std::string& pluginId,
    PluginSlot& outSlot,
    std::string& outError)
{
    const std::string slotId = generateSimpleId("vst");
    auto inst = pluginHost_.loadPluginForSlot(slotId, pluginId, outSlot, outError);
    if (!inst) return false;

    const juce::SpinLock::ScopedLockType lock(graphLock_);
    for (auto& t : project_.tracks) {
        if (t.id == trackId) {
            t.plugins.push_back(outSlot);
            if (outSlot.isInstrument) {
                t.instrumentType = "vst3";
            }
            return true;
        }
    }
    pluginHost_.unloadPluginSlot(slotId);
    outError = "Track not found.";
    return false;
}

bool AudioEngine::removeVst3PluginFromTrack(const std::string& trackId, const std::string& slotId) {
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        for (auto& t : project_.tracks) {
            if (t.id == trackId) {
                auto it = std::remove_if(t.plugins.begin(), t.plugins.end(),
                                         [&](const PluginSlot& s) { return s.id == slotId; });
                if (it != t.plugins.end()) {
                    t.plugins.erase(it, t.plugins.end());
                    bool hasVstInst = false;
                    for (const auto& p : t.plugins) {
                        if (p.isInstrument) hasVstInst = true;
                    }
                    if (!hasVstInst && t.instrumentType == "vst3") {
                        t.instrumentType = (t.type == "drum") ? "drum_rack" : "poly_synth";
                    }
                }
            }
        }
    }
    pluginHost_.unloadPluginSlot(slotId);
    return true;
}

bool AudioEngine::saveProjectToFile(const juce::File& file, std::string& outError) const {
    auto state = getProjectState();
    for (auto& t : state.tracks) {
        for (auto& p : t.plugins) {
            p.stateBase64 = pluginHost_.getPluginStateBase64(p.id);
        }
    }
    auto jsonText = juce::JSON::toString(projectToVar(state), false);
    if (!file.replaceWithText(jsonText)) {
        outError = "Could not write project file.";
        return false;
    }
    return true;
}

bool AudioEngine::loadProjectFromFile(const juce::File& file, ProjectState& outState, std::string& outError) {
    if (!file.existsAsFile()) {
        outError = "Project file not found.";
        return false;
    }
    auto parsed = juce::JSON::parse(file.loadFileAsString());
    if (parsed.isVoid() || !parsed.isObject()) {
        outError = "Invalid Felix DAW project JSON.";
        return false;
    }

    ProjectState loaded = projectFromVar(parsed);

    for (auto& t : loaded.tracks) {
        for (auto& c : t.clips) {
            if (c.kind == "audio" && !c.filePath.empty()) {
                Clip tempClip;
                std::string dummyErr;
                if (loadAudioClipAsset(juce::File(c.filePath), tempClip, dummyErr)) {
                    c.peaks = tempClip.peaks;
                }
            }
            for (auto& tk : c.takes) {
                if (!tk.filePath.empty()) {
                    Clip tempClip;
                    std::string dummyErr;
                    if (loadAudioClipAsset(juce::File(tk.filePath), tempClip, dummyErr)) {
                        tk.peaks = tempClip.peaks;
                    }
                }
            }
        }
        for (const auto& pad : t.drumPads) {
            if (!pad.samplePath.empty()) {
                std::string dummyErr;
                loadDrumPadSample(t.id, pad.pitch, juce::File(pad.samplePath), dummyErr);
            }
        }
        if (!t.samplerParams.samplePath.empty()) {
            std::string dummyErr;
            loadSamplerFile(t.id, juce::File(t.samplerParams.samplePath), dummyErr);
        }
        for (auto& p : t.plugins) {
            std::string err;
            PluginSlot updated = p;
            if (pluginHost_.loadPluginForSlot(p.id, p.pluginId, updated, err)) {
                p.loaded = true;
                p.hasEditor = updated.hasEditor;
                if (!p.stateBase64.empty()) {
                    pluginHost_.setPluginStateBase64(p.id, p.stateBase64);
                }
            } else {
                p.loaded = false;
            }
        }
    }

    stop();
    setPlayheadBeat(0.0);
    setProjectState(loaded);
    outState = loaded;
    return true;
}

bool AudioEngine::exportProjectToWav(const juce::File& file, std::string& outError) {
    stop();

    const ProjectState snapshot = getProjectState();
    double endBeat = snapshot.loopEnabled ? snapshot.loopEndBeat : 16.0;
    for (const auto& t : snapshot.tracks) {
        for (const auto& c : t.clips) {
            endBeat = std::max(endBeat, c.startBeat + c.lengthBeats);
        }
    }
    endBeat = std::max(4.0, endBeat + 1.0);

    const double sr = sampleRate_;
    const double totalSeconds = endBeat * (60.0 / std::max(20.0, snapshot.bpm));
    const int64_t totalSamples = static_cast<int64_t>(std::ceil(totalSeconds * sr));

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream());
    if (!stream) {
        outError = "Could not open output WAV file for writing.";
        return false;
    }

    auto options = juce::AudioFormatWriterOptions{}
        .withSampleRate(sr)
        .withNumChannels(2)
        .withBitsPerSample(24);
    auto writer = wavFormat.createWriterFor(stream, options);
    if (!writer) {
        outError = "Could not create WAV writer.";
        return false;
    }

    const double savedBeat = transport_.getPlayheadBeat();
    const bool savedLoop = transport_.isLoopEnabled();
    const bool savedMetro = transport_.isMetronomeEnabled();

    transport_.setLoop(false, 0.0, endBeat + 100.0);
    transport_.setMetronomeEnabled(false);
    transport_.setPlayheadBeat(0.0);
    transport_.play();

    constexpr int kChunk = 512;
    juce::AudioBuffer<float> chunkBuf(2, kChunk);

    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        masterBus_.reset();
        reverbReturnFx_.reset();
        delayReturnFx_.reset();
        for (auto& [id, rt] : trackRuntimes_) {
            rt->synth.reset();
            rt->epiano.reset();
            rt->drums.reset();
            rt->sampler.reset();
            rt->fx.reset();
        }
        int64_t rendered = 0;
        while (rendered < totalSamples) {
            const int n = static_cast<int>(std::min<int64_t>(kChunk, totalSamples - rendered));
            chunkBuf.clear();
            float* outPtrs[2] = { chunkBuf.getWritePointer(0), chunkBuf.getWritePointer(1) };
            renderBlockInternal(nullptr, 0, outPtrs, 2, n, true);
            writer->writeFromAudioSampleBuffer(chunkBuf, 0, n);
            rendered += n;
        }
    }

    transport_.stop();
    transport_.setLoop(savedLoop, snapshot.loopStartBeat, snapshot.loopEndBeat);
    transport_.setMetronomeEnabled(savedMetro);
    transport_.setPlayheadBeat(savedBeat);
    return true;
}

bool AudioEngine::exportStemsToDirectory(const juce::File& targetDir, int& outFilesWritten, std::string& outError) {
    stop();
    outFilesWritten = 0;

    if (!targetDir.exists()) {
        if (!targetDir.createDirectory()) {
            outError = "Gagal membuat folder tujuan untuk Export Stems.";
            return false;
        }
    }

    const ProjectState originalProj = getProjectState();
    double endBeat = originalProj.loopEnabled ? originalProj.loopEndBeat : 16.0;
    for (const auto& t : originalProj.tracks) {
        for (const auto& c : t.clips) {
            endBeat = std::max(endBeat, c.startBeat + c.lengthBeats);
        }
    }
    endBeat = std::max(4.0, endBeat + 1.0);

    const double sr = sampleRate_;
    const double totalSeconds = endBeat * (60.0 / std::max(20.0, originalProj.bpm));
    const int64_t totalSamples = static_cast<int64_t>(std::ceil(totalSeconds * sr));

    const double savedBeat = transport_.getPlayheadBeat();
    const bool savedLoop = transport_.isLoopEnabled();
    const bool savedMetro = transport_.isMetronomeEnabled();

    juce::WavAudioFormat wavFormat;
    constexpr int kChunk = 512;
    juce::AudioBuffer<float> chunkBuf(2, kChunk);

    int stemIndex = 0;
    for (size_t ti = 0; ti < originalProj.tracks.size(); ++ti) {
        const auto& target = originalProj.tracks[ti];
        if (target.muted) continue;

        // Skip completely empty non-bus tracks (no clips)
        if (target.type != "bus" && target.clips.empty()) continue;

        ++stemIndex;
        ProjectState soloState = originalProj;
        for (auto& t : soloState.tracks) {
            t.solo = false;
            if (target.type == "bus") {
                const bool isTargetBus = (t.id == target.id);
                const bool isChildOfBus = (t.type != "bus" && t.routeToBusId == target.id);
                t.muted = !(isTargetBus || isChildOfBus);
            } else {
                const bool isTarget = (t.id == target.id);
                t.muted = !isTarget;
                if (isTarget) {
                    // Render source track straight to stem output even if normally routed into a bus
                    t.routeToBusId.clear();
                }
            }
        }

        const juce::String fileName = juce::String(stemIndex).paddedLeft('0', 2)
            + "_" + sanitizeFileName(target.name) + ".wav";
        const juce::File outFile = targetDir.getChildFile(fileName);

        std::unique_ptr<juce::OutputStream> stream(outFile.createOutputStream());
        if (!stream) continue;
        auto opts = juce::AudioFormatWriterOptions{}
            .withSampleRate(sr)
            .withNumChannels(2)
            .withBitsPerSample(24);
        auto writer = wavFormat.createWriterFor(stream, opts);
        if (!writer) continue;

        transport_.setLoop(false, 0.0, endBeat + 100.0);
        transport_.setMetronomeEnabled(false);
        transport_.setPlayheadBeat(0.0);
        transport_.play();

        {
            const juce::SpinLock::ScopedLockType lock(graphLock_);
            project_ = soloState;
            ensureTrackRuntimesLocked(project_);
            masterBus_.reset();
            reverbReturnFx_.reset();
            delayReturnFx_.reset();
            for (auto& [id, rt] : trackRuntimes_) {
                rt->synth.reset();
                rt->epiano.reset();
                rt->drums.reset();
                rt->sampler.reset();
                rt->chordTrigger.reset();
                rt->arp.reset();
                rt->fx.reset();
            }

            int64_t rendered = 0;
            while (rendered < totalSamples) {
                const int n = static_cast<int>(std::min<int64_t>(kChunk, totalSamples - rendered));
                chunkBuf.clear();
                float* outPtrs[2] = { chunkBuf.getWritePointer(0), chunkBuf.getWritePointer(1) };
                renderBlockInternal(nullptr, 0, outPtrs, 2, n, true);
                writer->writeFromAudioSampleBuffer(chunkBuf, 0, n);
                rendered += n;
            }
        }
        ++outFilesWritten;
    }

    // Restore exact original project & transport settings
    transport_.stop();
    {
        const juce::SpinLock::ScopedLockType lock(graphLock_);
        project_ = originalProj;
        ensureTrackRuntimesLocked(project_);
    }
    transport_.setLoop(savedLoop, originalProj.loopStartBeat, originalProj.loopEndBeat);
    transport_.setMetronomeEnabled(savedMetro);
    transport_.setPlayheadBeat(savedBeat);

    if (outFilesWritten == 0) {
        outError = "Tidak ada track aktif berisi clip untuk di-export sebagai Stem.";
        return false;
    }
    return true;
}

TelemetrySnapshot AudioEngine::getTelemetry() const {
    TelemetrySnapshot snap;
    snap.isPlaying = transport_.isPlaying();
    snap.isRecording = transport_.isRecording();
    snap.playheadBeat = transport_.getPlayheadBeat();
    snap.currentBpm = transport_.getEffectiveBpm();
    snap.recordStartBeat = recordStartBeat_.load(std::memory_order_relaxed);
    snap.cpuLoad = deviceManager_.getCpuUsage();
    snap.sampleRate = sampleRate_;
    snap.bufferSize = blockSize_;
    snap.deviceType = deviceManager_.getCurrentAudioDeviceType().toStdString();
    snap.numActiveInputs = numActiveInputs_;
    snap.numActiveOutputs = numActiveOutputs_;
    snap.activeRecorderCount = activeRecorderCount_.load(std::memory_order_relaxed);
    snap.connectedMidiInputs = connectedMidiInputs_;
    if (auto* dev = deviceManager_.getCurrentAudioDevice()) {
        snap.deviceName = dev->getName().toStdString();
    } else {
        snap.deviceName = "No Audio Device";
    }
    snap.masterPeakL = masterPeakL_.exchange(0.0f, std::memory_order_relaxed);
    snap.masterPeakR = masterPeakR_.exchange(0.0f, std::memory_order_relaxed);
    snap.momentaryLufs = masterBus_.getMomentaryLufs();
    snap.limiterGrDb = masterBus_.getLimiterGrDb();
    snap.spectrumBands = masterBus_.getSpectrumBands();
    snap.trackSpectrumBands = trackAnalyzer_.getSpectrumBands();

    const int inCount = std::clamp(numActiveInputs_, 0, kMaxHardwareChannels);
    snap.inputPeaks.resize(static_cast<size_t>(inCount), 0.0f);
    for (int ch = 0; ch < inCount; ++ch) {
        snap.inputPeaks[static_cast<size_t>(ch)] =
            inputChannelPeaks_[static_cast<size_t>(ch)].exchange(0.0f, std::memory_order_relaxed);
    }

    const juce::SpinLock::ScopedLockType lock(graphLock_);
    for (const auto& [id, rt] : trackRuntimes_) {
        float l = rt->peakL.exchange(0.0f, std::memory_order_relaxed);
        float r = rt->peakR.exchange(0.0f, std::memory_order_relaxed);
        snap.trackPeaks[id] = { l, r };
    }
    return snap;
}

juce::var AudioEngine::getAudioDeviceInfoVar() {
    auto* o = new juce::DynamicObject();
    auto* dev = deviceManager_.getCurrentAudioDevice();
    auto setup = deviceManager_.getAudioDeviceSetup();

    o->setProperty("currentType", deviceManager_.getCurrentAudioDeviceType());
    o->setProperty("currentDevice", dev ? dev->getName() : juce::String("None"));
    o->setProperty("currentInputDevice", setup.inputDeviceName);
    o->setProperty("currentOutputDevice", setup.outputDeviceName);
    o->setProperty("sampleRate", sampleRate_);
    o->setProperty("bufferSize", blockSize_);
    o->setProperty("numActiveInputs", numActiveInputs_);
    o->setProperty("numActiveOutputs", numActiveOutputs_);
    o->setProperty("hasControlPanel", dev ? dev->hasControlPanel() : false);

    juce::Array<juce::var> typesArr;
    for (auto* t : deviceManager_.getAvailableDeviceTypes()) {
        if (t) typesArr.add(t->getTypeName());
    }
    o->setProperty("availableTypes", typesArr);

    juce::Array<juce::var> inDevs, outDevs;
    if (auto* curType = deviceManager_.getCurrentDeviceTypeObject()) {
        curType->scanForDevices();
        for (const auto& name : curType->getDeviceNames(true)) inDevs.add(name);
        for (const auto& name : curType->getDeviceNames(false)) outDevs.add(name);
    }
    o->setProperty("availableInputDevices", inDevs);
    o->setProperty("availableOutputDevices", outDevs);
    o->setProperty("availableDevices", outDevs);

    juce::Array<juce::var> srArr, bufArr, inChNames, outChNames;
    if (dev) {
        for (double sr : dev->getAvailableSampleRates()) srArr.add(sr);
        for (int bs : dev->getAvailableBufferSizes()) bufArr.add(bs);
        for (const auto& cn : dev->getInputChannelNames()) inChNames.add(cn);
        for (const auto& cn : dev->getOutputChannelNames()) outChNames.add(cn);
    }
    o->setProperty("availableSampleRates", srArr);
    o->setProperty("availableBufferSizes", bufArr);
    o->setProperty("inputChannelNames", inChNames);
    o->setProperty("outputChannelNames", outChNames);

    return juce::var(o);
}

bool AudioEngine::configureAudioDevice(
    const std::string& deviceType,
    const std::string& inputDevice,
    const std::string& outputDevice,
    double sampleRate,
    int bufferSize,
    std::string& outError)
{
    stopMultitrackRecording();

    const bool typeChanged = !deviceType.empty() && deviceManager_.getCurrentAudioDeviceType().toStdString() != deviceType;
    if (typeChanged) {
        deviceManager_.setCurrentAudioDeviceType(juce::String(deviceType), true);
    }

    auto* curType = deviceManager_.getCurrentDeviceTypeObject();
    juce::StringArray validInNames, validOutNames;
    if (curType) {
        curType->scanForDevices();
        validInNames = curType->getDeviceNames(true);
        validOutNames = curType->getDeviceNames(false);
    }

    auto setup = deviceManager_.getAudioDeviceSetup();
    const bool isAsio = deviceManager_.getCurrentAudioDeviceType().equalsIgnoreCase("ASIO");

    if (isAsio) {
        juce::String chosen = !outputDevice.empty() ? juce::String(outputDevice) : juce::String(inputDevice);
        if (!validOutNames.contains(chosen)) {
            chosen = validOutNames.isEmpty() ? juce::String() : validOutNames[0];
        }
        if (chosen.isEmpty()) {
            outError = "Belum ada driver ASIO terdeteksi di Windows. Install driver ASIO mixer Anda (mis. Allen & Heath SQ / Behringer X-USB / Yamaha / ASIO4ALL).";
            return false;
        }
        setup.inputDeviceName = chosen;
        setup.outputDeviceName = chosen;
    } else {
        if (!inputDevice.empty() && validInNames.contains(juce::String(inputDevice))) {
            setup.inputDeviceName = juce::String(inputDevice);
        } else if (typeChanged && !validInNames.isEmpty()) {
            setup.inputDeviceName = validInNames[0];
        }
        if (!outputDevice.empty() && validOutNames.contains(juce::String(outputDevice))) {
            setup.outputDeviceName = juce::String(outputDevice);
        } else if (typeChanged && !validOutNames.isEmpty()) {
            setup.outputDeviceName = validOutNames[0];
        }
    }

    if (sampleRate >= 8000.0 && !typeChanged) setup.sampleRate = sampleRate;
    if (bufferSize >= 32 && !typeChanged) setup.bufferSize = bufferSize;

    setup.useDefaultInputChannels = false;
    setup.inputChannels.clear();
    setup.inputChannels.setRange(0, kMaxHardwareChannels, true);

    setup.useDefaultOutputChannels = false;
    setup.outputChannels.clear();
    setup.outputChannels.setRange(0, kMaxHardwareChannels, true);

    auto err = deviceManager_.setAudioDeviceSetup(setup, true);
    if (err.isNotEmpty()) {
        outError = err.toStdString();
        return false;
    }

    if (auto* dev = deviceManager_.getCurrentAudioDevice()) {
        sampleRate_ = dev->getCurrentSampleRate();
        blockSize_ = dev->getCurrentBufferSizeSamples();
        numActiveInputs_ = dev->getActiveInputChannels().countNumberOfSetBits();
        numActiveOutputs_ = dev->getActiveOutputChannels().countNumberOfSetBits();
    }
    return true;
}

void AudioEngine::rescanAudioDevices() {
    for (auto* t : deviceManager_.getAvailableDeviceTypes()) {
        if (t) t->scanForDevices();
    }
    enableAllMidiInputs();
}

bool AudioEngine::openAsioControlPanel() {
    if (auto* dev = deviceManager_.getCurrentAudioDevice()) {
        if (dev->hasControlPanel()) {
            return dev->showControlPanel();
        }
    }
    return false;
}

void AudioEngine::audioDeviceIOCallbackWithContext(
    const float* const* inputChannelData,
    int numInputChannels,
    float* const* outputChannelData,
    int numOutputChannels,
    int numSamples,
    const juce::AudioIODeviceCallbackContext& /*context*/)
{
    for (int ch = 0; ch < numOutputChannels; ++ch) {
        if (outputChannelData[ch]) {
            std::fill_n(outputChannelData[ch], numSamples, 0.0f);
        }
    }
    if (numSamples <= 0) return;

    // 1. Live Hardware Input Peak Metering (up to 64 channels, lock-free!)
    const int meteredIn = std::min(numInputChannels, kMaxHardwareChannels);
    for (int ch = 0; ch < meteredIn; ++ch) {
        const float* inPtr = inputChannelData ? inputChannelData[ch] : nullptr;
        if (!inPtr) continue;
        float pk = 0.0f;
        for (int i = 0; i < numSamples; ++i) {
            pk = std::max(pk, std::fabs(inPtr[i]));
        }
        float prev = inputChannelPeaks_[static_cast<size_t>(ch)].load(std::memory_order_relaxed);
        inputChannelPeaks_[static_cast<size_t>(ch)].store(std::max(prev, pk), std::memory_order_relaxed);
    }

    // 2. Zero-Glitch Lock-Free Multitrack Disk Recording Push
    if (activeRecorderCount_.load(std::memory_order_acquire) > 0 && !zeroScratch_.empty()) {
        const juce::SpinLock::ScopedTryLockType recTry(recordLock_);
        if (recTry.isLocked()) {
            const float* zeroPtr = zeroScratch_.data();
            for (auto& rec : activeRecorders_) {
                if (!rec || !rec->writer) continue;
                const int ch0 = rec->inputChannel;
                const float* p0 = (inputChannelData && ch0 >= 0 && ch0 < numInputChannels && inputChannelData[ch0])
                                      ? inputChannelData[ch0]
                                      : zeroPtr;
                if (rec->stereo) {
                    const int ch1 = ch0 + 1;
                    const float* p1 = (inputChannelData && ch1 >= 0 && ch1 < numInputChannels && inputChannelData[ch1])
                                          ? inputChannelData[ch1]
                                          : p0;
                    const float* pairPtrs[2] = { p0, p1 };
                    rec->writer->write(pairPtrs, numSamples);
                } else {
                    const float* monoPtr[1] = { p0 };
                    rec->writer->write(monoPtr, numSamples);
                }
            }
        }
    }

    if (numOutputChannels <= 0) return;

    const juce::SpinLock::ScopedTryLockType tryLock(graphLock_);
    if (!tryLock.isLocked()) return;
    if (numSamples > masterScratch_.getNumSamples()) return;

    renderBlockInternal(inputChannelData, numInputChannels, outputChannelData, numOutputChannels, numSamples, false);
}

void AudioEngine::processVst3Safe(
    juce::AudioPluginInstance& inst,
    float* tL,
    float* tR,
    int numSamples,
    juce::MidiBuffer& midi)
{
    const int inCh = inst.getTotalNumInputChannels();
    const int outCh = inst.getTotalNumOutputChannels();
    const int needed = std::clamp(std::max({ 2, inCh, outCh }), 1, pluginScratch_.getNumChannels());

    if (numSamples > pluginScratch_.getNumSamples()) return;

    std::copy_n(tL, numSamples, pluginScratch_.getWritePointer(0));
    if (needed >= 2) {
        std::copy_n(tR, numSamples, pluginScratch_.getWritePointer(1));
    }
    for (int ch = 2; ch < needed; ++ch) {
        std::fill_n(pluginScratch_.getWritePointer(ch), numSamples, 0.0f);
    }

    juce::AudioBuffer<float> view(pluginScratch_.getArrayOfWritePointers(), needed, numSamples);
    inst.processBlock(view, midi);

    if (outCh == 1) {
        const float* mono = pluginScratch_.getReadPointer(0);
        std::copy_n(mono, numSamples, tL);
        std::copy_n(mono, numSamples, tR);
    } else if (outCh >= 2) {
        std::copy_n(pluginScratch_.getReadPointer(0), numSamples, tL);
        std::copy_n(pluginScratch_.getReadPointer(1), numSamples, tR);
    }
}

void AudioEngine::renderBlockInternal(
    const float* const* inputChannelData,
    int numInputChannels,
    float* const* outputChannelData,
    int numOutputChannels,
    int numSamples,
    bool isOffline)
{
    float* mL = masterScratch_.getWritePointer(0);
    float* mR = masterScratch_.getWritePointer(1);
    float* revL = reverbSendScratch_.getWritePointer(0);
    float* revR = reverbSendScratch_.getWritePointer(1);
    float* delL = delaySendScratch_.getWritePointer(0);
    float* delR = delaySendScratch_.getWritePointer(1);
    std::fill_n(mL, numSamples, 0.0f);
    std::fill_n(mR, numSamples, 0.0f);
    std::fill_n(revL, numSamples, 0.0f);
    std::fill_n(revR, numSamples, 0.0f);
    std::fill_n(delL, numSamples, 0.0f);
    std::fill_n(delR, numSamples, 0.0f);

    const bool playing = transport_.isPlaying();
    double blockStartBeat = transport_.getPlayheadBeat();
    const double bpm = evaluateTempoAtBeat(project_, blockStartBeat);
    const double bps = bpm / (60.0 * sampleRate_);
    const double spb = (60.0 * sampleRate_) / std::max(20.0, bpm);

    double blockEndBeat = blockStartBeat;
    bool loopWrapped = false;

    if (playing) {
        transport_.advanceWithBpm(numSamples, bpm, blockStartBeat, blockEndBeat, loopWrapped);
    }

    const bool justStopped = (wasPlaying_ && !playing);
    wasPlaying_ = playing;

    LiveMidiEvent liveEvents[64];
    int numLiveEvents = 0;
    if (!isOffline) {
        int ready = liveMidiFifo_.getNumReady();
        int toRead = std::min(ready, 64);
        if (toRead > 0) {
            int s1 = 0, sz1 = 0, s2 = 0, sz2 = 0;
            liveMidiFifo_.prepareToRead(toRead, s1, sz1, s2, sz2);
            for (int i = 0; i < sz1; ++i) liveEvents[numLiveEvents++] = liveMidiQueue_[static_cast<size_t>(s1 + i)];
            for (int i = 0; i < sz2; ++i) liveEvents[numLiveEvents++] = liveMidiQueue_[static_cast<size_t>(s2 + i)];
            liveMidiFifo_.finishedRead(toRead);
        }
    }

    bool anySolo = false;
    for (const auto& t : project_.tracks) {
        if (t.solo) {
            anySolo = true;
            break;
        }
    }

    const double linearEndBeat = blockStartBeat + static_cast<double>(numSamples) * bps;
    const double loopEnd = transport_.getLoopEndBeat();
    const double loopStart = transport_.getLoopStartBeat();

    // Clear Group Bus accumulation buffers before Pass 0
    for (const auto& t : project_.tracks) {
        if (t.type == "bus") {
            if (auto it = trackRuntimes_.find(t.id); it != trackRuntimes_.end()) {
                if (it->second->busInputBuf.getNumSamples() >= numSamples) {
                    it->second->busInputBuf.clear(0, numSamples);
                }
            }
        }
    }

    // 2-Pass Mixing: Pass 0 = Source Tracks (MIDI/Drum/Audio), Pass 1 = Group/Subgroup Bus Tracks!
    for (int pass = 0; pass < 2; ++pass) {
    for (size_t ti = 0; ti < project_.tracks.size(); ++ti) {
        const auto& track = project_.tracks[ti];
        const bool isBusTrack = (track.type == "bus");
        if ((pass == 0 && isBusTrack) || (pass == 1 && !isBusTrack)) continue;

        auto rtIt = trackRuntimes_.find(track.id);
        if (rtIt == trackRuntimes_.end()) continue;
        auto& rt = *rtIt->second;

        if (justStopped || loopWrapped) {
            rt.synth.allNotesOff();
            rt.epiano.allNotesOff();
            rt.sampler.allNotesOff();
            rt.chordTrigger.reset();
        }

        // Check if track's target Group Bus is soloed so children stay audible when Soloing a Bus!
        bool parentBusSoloed = false;
        if (!isBusTrack && !track.routeToBusId.empty()) {
            for (const auto& cand : project_.tracks) {
                if (cand.id == track.routeToBusId && cand.type == "bus" && cand.solo) {
                    parentBusSoloed = true;
                    break;
                }
            }
        }
        const bool audible = !track.muted && (!anySolo || track.solo || parentBusSoloed || isBusTrack);

        // Evaluate Phase 3 Automation Lanes + v0.8 Modulation Engine (LFO + 4 Macro Knobs)
        float effVolumeDb = track.volumeDb;
        float effPan = track.pan;
        float effSendRev = track.sendReverb;
        float effSendDel = track.sendDelay;
        SynthParams effSynth = track.synthParams;
        ChannelStripParams effFx = track.fx;
        bool synthDynamic = false;
        bool fxDynamic = false;

        if (!track.automation.empty()) {
            for (const auto& lane : track.automation) {
                float val = 0.0f;
                if (!evaluateAutomationLane(lane, blockStartBeat, val)) continue;
                if (lane.param == "volumeDb") {
                    effVolumeDb = std::clamp(val, -60.0f, 12.0f);
                } else if (lane.param == "pan") {
                    effPan = std::clamp(val, -1.0f, 1.0f);
                } else if (lane.param == "cutoffHz") {
                    effSynth.cutoffHz = std::clamp(val, 80.0f, 16000.0f);
                    synthDynamic = true;
                } else if (lane.param == "reverbMix") {
                    effFx.reverbEnabled = true;
                    effFx.reverbMix = std::clamp(val, 0.0f, 0.9f);
                    fxDynamic = true;
                }
            }
        }

        // v0.8 4 Macro Knobs (Tone, Space, Punch, Motion)
        const auto& mod = track.modulation;
        float effLfoDepth = mod.lfoDepth;
        bool lfoActive = mod.lfoEnabled;
        if (mod.macrosEnabled) {
            // Macro 1: Tone (0 = warm/dark, 0.5 = neutral, 1 = bright/airy)
            const float toneDelta = std::clamp(mod.macroTone, 0.0f, 1.0f) - 0.5f;
            if (std::fabs(toneDelta) > 0.005f) {
                effSynth.cutoffHz = std::clamp(effSynth.cutoffHz * std::pow(2.0f, toneDelta * 4.0f), 80.0f, 16000.0f);
                effFx.eqEnabled = true;
                effFx.eqHighDb = std::clamp(effFx.eqHighDb + toneDelta * 12.0f, -12.0f, 12.0f);
                synthDynamic = true;
                fxDynamic = true;
            }
            // Macro 2: Space (Reverb + Delay Sends)
            if (mod.macroSpace > 0.005f) {
                effSendRev = std::clamp(effSendRev + mod.macroSpace * 0.65f, 0.0f, 1.0f);
                effSendDel = std::clamp(effSendDel + mod.macroSpace * 0.45f, 0.0f, 1.0f);
                effFx.reverbEnabled = true;
                effFx.reverbMix = std::clamp(std::max(effFx.reverbMix, mod.macroSpace * 0.45f), 0.0f, 0.85f);
                fxDynamic = true;
            }
            // Macro 3: Punch (Tight Compression + Low Weight)
            if (mod.macroPunch > 0.005f) {
                effFx.compEnabled = true;
                effFx.compThresholdDb = std::min(effFx.compThresholdDb, -10.0f - mod.macroPunch * 18.0f);
                effFx.compRatio = std::max(effFx.compRatio, 2.5f + mod.macroPunch * 5.0f);
                effFx.eqEnabled = true;
                effFx.eqLowDb = std::clamp(effFx.eqLowDb + mod.macroPunch * 5.0f, -12.0f, 12.0f);
                fxDynamic = true;
            }
            // Macro 4: Motion (Amplifies or auto-engages tempo-synced LFO)
            if (mod.macroMotion > 0.005f) {
                effLfoDepth = std::clamp(effLfoDepth + mod.macroMotion * 0.65f, 0.0f, 1.0f);
                lfoActive = true;
            }
        }

        // v0.8 Tempo-Synced LFO Modulation
        if (lfoActive && effLfoDepth > 0.001f) {
            const float lfoVal = ModulationEngine::evaluateLfo(blockStartBeat, mod);
            if (mod.lfoTarget == "cutoff") {
                effSynth.cutoffHz = std::clamp(effSynth.cutoffHz * std::pow(2.0f, lfoVal * effLfoDepth * 2.4f), 80.0f, 16000.0f);
                synthDynamic = true;
            } else if (mod.lfoTarget == "pan") {
                effPan = std::clamp(effPan + lfoVal * effLfoDepth * 0.92f, -1.0f, 1.0f);
            } else if (mod.lfoTarget == "volume") {
                // Rhythmic tremolo / auto-gate downward modulation (0 dB at peak, -24 dB at trough)
                const float unipolar = 0.5f * (lfoVal + 1.0f);
                effVolumeDb = std::clamp(effVolumeDb - (1.0f - unipolar) * effLfoDepth * 24.0f, -60.0f, 12.0f);
            } else if (mod.lfoTarget == "eqMid") {
                effFx.eqEnabled = true;
                effFx.eqMidDb = std::clamp(effFx.eqMidDb + lfoVal * effLfoDepth * 10.0f, -12.0f, 12.0f);
                fxDynamic = true;
            }
        }

        if (synthDynamic) rt.synth.setParams(effSynth);
        if (fxDynamic) rt.fx.setParams(effFx);

        float* tL = trackScratch_.getWritePointer(0);
        float* tR = trackScratch_.getWritePointer(1);
        if (isBusTrack && rt.busInputBuf.getNumSamples() >= numSamples) {
            std::copy_n(rt.busInputBuf.getReadPointer(0), numSamples, tL);
            std::copy_n(rt.busInputBuf.getReadPointer(1), numSamples, tR);
        } else {
            std::fill_n(tL, numSamples, 0.0f);
            std::fill_n(tR, numSamples, 0.0f);
        }
        trackMidiScratch_.clear();

        // 0. Live Hardware Input Monitoring
        if (!isOffline && track.type == "audio" && track.inputMonitor && track.inputChannel >= 0 && inputChannelData) {
            const int ch0 = track.inputChannel;
            if (ch0 < numInputChannels && inputChannelData[ch0]) {
                const float* in0 = inputChannelData[ch0];
                if (track.inputStereo && (ch0 + 1) < numInputChannels && inputChannelData[ch0 + 1]) {
                    const float* in1 = inputChannelData[ch0 + 1];
                    for (int s = 0; s < numSamples; ++s) {
                        tL[s] += in0[s];
                        tR[s] += in1[s];
                    }
                } else {
                    for (int s = 0; s < numSamples; ++s) {
                        tL[s] += in0[s];
                        tR[s] += in0[s];
                    }
                }
            }
        }

        // 1. Live audition MIDI notes & hardware CC (Sustain CC64, Mod Wheel CC1, etc.)
        for (int e = 0; e < numLiveEvents; ++e) {
            if (liveEvents[e].trackIndex == static_cast<int>(ti)) {
                if (liveEvents[e].isCC) {
                    trackMidiScratch_.addEvent(
                        juce::MidiMessage::controllerEvent(1, liveEvents[e].ccNumber, liveEvents[e].ccValue), 0);
                } else if (liveEvents[e].noteOn) {
                    trackMidiScratch_.addEvent(
                        juce::MidiMessage::noteOn(1, liveEvents[e].pitch, liveEvents[e].velocity), 0);
                } else {
                    trackMidiScratch_.addEvent(
                        juce::MidiMessage::noteOff(1, liveEvents[e].pitch), 0);
                }
            }
        }

        // 2. Hybrid Playback: Session View Clip Loop OR Arrangement Timeline Clips
        if (playing) {
            if (track.playbackSource == "session") {
                // Phase 2 Hybrid Session Clip Loop Playback
                const SessionClipSlot* activeSlot = nullptr;
                if (track.activeSessionScene >= 0) {
                    for (const auto& s : track.sessionSlots) {
                        if (s.sceneIndex == track.activeSessionScene && s.hasClip) {
                            activeSlot = &s;
                            break;
                        }
                    }
                }
                if (activeSlot) {
                    const auto& clip = activeSlot->clip;
                    const double clipLen = std::max(0.25, clip.lengthBeats);
                    const double locStart = std::fmod(blockStartBeat, clipLen);
                    const double locLinearEnd = locStart + static_cast<double>(numSamples) * bps;
                    const bool clipWrapped = (locLinearEnd >= clipLen);
                    const double locWrappedEnd = clipWrapped ? (locLinearEnd - clipLen) : locLinearEnd;

                    if (clip.kind == "midi") {
                        for (const auto& note : clip.notes) {
                            const double nOn = std::fmod(note.startBeat, clipLen);
                            const double nOff = std::min(clipLen - 0.001, nOn + note.lengthBeats);

                            auto schedLoop = [&](double evBeat, bool isOn) {
                                int offset = -1;
                                if (!clipWrapped) {
                                    if (evBeat >= locStart && evBeat < locLinearEnd) {
                                        offset = static_cast<int>((evBeat - locStart) * spb);
                                    }
                                } else {
                                    if (evBeat >= locStart && evBeat < clipLen) {
                                        offset = static_cast<int>((evBeat - locStart) * spb);
                                    } else if (evBeat >= 0.0 && evBeat < locWrappedEnd) {
                                        offset = static_cast<int>(((clipLen - locStart) + evBeat) * spb);
                                    }
                                }
                                if (offset >= 0 && offset < numSamples) {
                                    if (isOn) {
                                        trackMidiScratch_.addEvent(
                                            juce::MidiMessage::noteOn(1, note.pitch, static_cast<float>(note.velocity) / 127.0f), offset);
                                    } else {
                                        trackMidiScratch_.addEvent(
                                            juce::MidiMessage::noteOff(1, note.pitch), offset);
                                    }
                                }
                            };
                            schedLoop(nOn, true);
                            schedLoop(nOff, false);
                        }
                    } else if (clip.kind == "audio" && !clip.filePath.empty()) {
                        auto assetIt = audioAssets_.find(clip.filePath);
                        if (assetIt != audioAssets_.end() && assetIt->second) {
                            const auto& asset = *assetIt->second;
                            const int assetLen = asset.buffer.getNumSamples();
                            const float clipGain = dbToLinear(clip.gainDb);
                            const float* aL = asset.buffer.getReadPointer(0);
                            const float* aR = asset.buffer.getReadPointer(1);
                            const double secPerBeat = 60.0 / std::max(20.0, bpm);

                            for (int s = 0; s < numSamples; ++s) {
                                const double curLoc = std::fmod(blockStartBeat + static_cast<double>(s) * bps, clipLen);
                                const double srcPos = (curLoc + clip.offsetBeats) * secPerBeat * asset.sampleRate;
                                const int idx = static_cast<int>(srcPos);
                                if (idx >= 0 && idx + 1 < assetLen) {
                                    const float frac = static_cast<float>(srcPos - idx);
                                    tL[s] += (aL[idx] + frac * (aL[idx + 1] - aL[idx])) * clipGain;
                                    tR[s] += (aR[idx] + frac * (aR[idx + 1] - aR[idx])) * clipGain;
                                }
                            }
                        }
                    }
                }
            } else {
                // Arrangement Linear Timeline Playback
                for (const auto& clip : track.clips) {
                    const double clipStart = clip.startBeat;
                    const double clipEnd = clip.startBeat + clip.lengthBeats;

                    if (clip.kind == "midi") {
                        for (const auto& note : clip.notes) {
                            const double noteOnBeat = clipStart + note.startBeat;
                            const double noteOffBeat = std::min(clipEnd, noteOnBeat + note.lengthBeats);
                            if (noteOnBeat >= clipEnd) continue;

                            auto scheduleIfInRange = [&](double evBeat, bool isOn) {
                                int sampleOffset = -1;
                                if (!loopWrapped) {
                                    if (evBeat >= blockStartBeat && evBeat < linearEndBeat) {
                                        sampleOffset = static_cast<int>((evBeat - blockStartBeat) * spb);
                                    }
                                } else {
                                    if (evBeat >= blockStartBeat && evBeat < loopEnd) {
                                        sampleOffset = static_cast<int>((evBeat - blockStartBeat) * spb);
                                    } else if (evBeat >= loopStart && evBeat < blockEndBeat) {
                                        const double beforeWrap = loopEnd - blockStartBeat;
                                        sampleOffset = static_cast<int>((beforeWrap + (evBeat - loopStart)) * spb);
                                    }
                                }

                                if (sampleOffset >= 0 && sampleOffset < numSamples) {
                                    if (isOn) {
                                        const float vel = static_cast<float>(note.velocity) / 127.0f;
                                        trackMidiScratch_.addEvent(
                                            juce::MidiMessage::noteOn(1, note.pitch, vel), sampleOffset);
                                    } else {
                                        trackMidiScratch_.addEvent(
                                            juce::MidiMessage::noteOff(1, note.pitch), sampleOffset);
                                    }
                                }
                            };

                            scheduleIfInRange(noteOnBeat, true);
                            scheduleIfInRange(noteOffBeat, false);
                        }
                    } else if (clip.kind == "audio" && !clip.filePath.empty()) {
                        auto assetIt = audioAssets_.find(clip.filePath);
                        if (assetIt != audioAssets_.end() && assetIt->second) {
                            const auto& asset = *assetIt->second;
                            const int assetLen = asset.buffer.getNumSamples();
                            const float clipGain = dbToLinear(clip.gainDb);
                            const float* aL = asset.buffer.getReadPointer(0);
                            const float* aR = asset.buffer.getReadPointer(1);
                            const double secPerBeat = 60.0 / std::max(20.0, bpm);
                            const double rateFactor = std::clamp(
                                static_cast<double>(clip.playbackRate) * std::pow(2.0, static_cast<double>(clip.pitchSemitones) / 12.0),
                                0.125, 4.0);
                            const double clipDurationSamples = clip.lengthBeats * secPerBeat * asset.sampleRate * rateFactor;

                            for (int s = 0; s < numSamples; ++s) {
                                double curBeat = blockStartBeat + static_cast<double>(s) * bps;
                                if (loopWrapped && curBeat >= loopEnd) {
                                    curBeat = loopStart + (curBeat - loopEnd);
                                }
                                if (curBeat >= clipStart && curBeat < clipEnd) {
                                    const double posInClip = curBeat - clipStart;
                                    const double remInClip = clipEnd - curBeat;

                                    // Smooth fade-in / fade-out envelope (plus micro 0.005 beat de-click)
                                    float env = 1.0f;
                                    const double fIn = std::max(0.005, clip.fadeInBeats);
                                    const double fOut = std::max(0.005, clip.fadeOutBeats);
                                    if (posInClip < fIn) env *= static_cast<float>(posInClip / fIn);
                                    if (remInClip < fOut) env *= static_cast<float>(remInClip / fOut);

                                    const double baseOffsetSamples = clip.offsetBeats * secPerBeat * asset.sampleRate;
                                    const float g = clipGain * env;
                                    if (clip.warpEnabled) {
                                        float wL = 0.0f, wR = 0.0f;
                                        const double timelineSec = posInClip * secPerBeat;
                                        const double warpWindow = clip.lengthBeats * secPerBeat * asset.sampleRate * std::clamp(static_cast<double>(clip.playbackRate), 0.25, 4.0);
                                        AudioWarpSampler::sampleWarpedStereo(
                                            aL, aR, assetLen, asset.sampleRate,
                                            timelineSec, static_cast<double>(clip.playbackRate),
                                            static_cast<double>(clip.pitchSemitones),
                                            clip.reversed, warpWindow, baseOffsetSamples,
                                            wL, wR);
                                        tL[s] += wL * g;
                                        tR[s] += wR * g;
                                    } else {
                                        double srcPos = posInClip * secPerBeat * asset.sampleRate * rateFactor;
                                        if (clip.reversed) {
                                            const double revMax = std::min(static_cast<double>(assetLen - 2), baseOffsetSamples + clipDurationSamples);
                                            srcPos = revMax - srcPos;
                                        } else {
                                            srcPos += baseOffsetSamples;
                                        }

                                        const int idx = static_cast<int>(srcPos);
                                        if (idx >= 0 && idx + 1 < assetLen) {
                                            const float frac = static_cast<float>(srcPos - idx);
                                            tL[s] += (aL[idx] + frac * (aL[idx + 1] - aL[idx])) * g;
                                            tR[s] += (aR[idx] + frac * (aR[idx + 1] - aR[idx])) * g;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // 2.4 MIDI FX: Real-Time 1-Key Chord Trigger (feeds directly into Arpeggiator!)
        chordMidiScratch_.clear();
        if (track.type != "audio" && track.chordTrigger.enabled) {
            rt.chordTrigger.processBlock(trackMidiScratch_, chordMidiScratch_, numSamples);
        } else {
            chordMidiScratch_.addEvents(trackMidiScratch_, 0, numSamples, 0);
        }

        // 2.5 MIDI FX: Real-Time Arpeggiator (Ableton Arp / Logic Arpeggiator)
        arpMidiScratch_.clear();
        if (track.type != "audio" && track.arp.enabled) {
            rt.arp.processBlock(chordMidiScratch_, arpMidiScratch_, numSamples, blockStartBeat, bps, spb, playing);
        } else {
            arpMidiScratch_.addEvents(chordMidiScratch_, 0, numSamples, 0);
        }
        auto& activeMidi = arpMidiScratch_;

        // 3. Instrument generation
        bool renderedByVst3Instrument = false;
        if (track.instrumentType == "vst3") {
            for (const auto& pSlot : track.plugins) {
                if (pSlot.isInstrument && !pSlot.bypassed) {
                    if (auto inst = pluginHost_.tryGetInstance(pSlot.id)) {
                        processVst3Safe(*inst, tL, tR, numSamples, activeMidi);
                        renderedByVst3Instrument = true;
                        break;
                    }
                }
            }
        }

        if (!renderedByVst3Instrument && track.type != "audio" && !isBusTrack) {
            if (track.instrumentType == "drum_rack") {
                int cursor = 0;
                for (const auto metadata : activeMidi) {
                    const int pos = std::clamp(metadata.samplePosition, cursor, numSamples);
                    if (pos > cursor) {
                        rt.drums.renderBlock(tL + cursor, tR + cursor, pos - cursor);
                        cursor = pos;
                    }
                    const auto msg = metadata.getMessage();
                    if (msg.isNoteOn()) {
                        rt.drums.trigger(msg.getNoteNumber(), msg.getFloatVelocity());
                    }
                }
                if (cursor < numSamples) {
                    rt.drums.renderBlock(tL + cursor, tR + cursor, numSamples - cursor);
                }
            } else if (track.instrumentType == "electric_piano") {
                int cursor = 0;
                for (const auto metadata : activeMidi) {
                    const int pos = std::clamp(metadata.samplePosition, cursor, numSamples);
                    if (pos > cursor) {
                        rt.epiano.renderBlock(tL + cursor, tR + cursor, pos - cursor);
                        cursor = pos;
                    }
                    const auto msg = metadata.getMessage();
                    if (msg.isNoteOn()) {
                        rt.epiano.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
                    } else if (msg.isNoteOff()) {
                        rt.epiano.noteOff(msg.getNoteNumber());
                    } else if (msg.isController()) {
                        if (msg.getControllerNumber() == 64) {
                            rt.epiano.setSustainPedal(msg.getControllerValue() >= 64);
                        } else if (msg.getControllerNumber() == 1) {
                            rt.epiano.setModWheel(static_cast<float>(msg.getControllerValue()) / 127.0f);
                        }
                    }
                }
                if (cursor < numSamples) {
                    rt.epiano.renderBlock(tL + cursor, tR + cursor, numSamples - cursor);
                }
            } else if (track.instrumentType == "sampler") {
                int cursor = 0;
                for (const auto metadata : activeMidi) {
                    const int pos = std::clamp(metadata.samplePosition, cursor, numSamples);
                    if (pos > cursor) {
                        rt.sampler.renderBlock(tL + cursor, tR + cursor, pos - cursor);
                        cursor = pos;
                    }
                    const auto msg = metadata.getMessage();
                    if (msg.isNoteOn()) {
                        rt.sampler.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
                    } else if (msg.isNoteOff()) {
                        rt.sampler.noteOff(msg.getNoteNumber());
                    } else if (msg.isController()) {
                        if (msg.getControllerNumber() == 64) {
                            rt.sampler.setSustainPedal(msg.getControllerValue() >= 64);
                        } else if (msg.getControllerNumber() == 1) {
                            rt.sampler.setModWheel(static_cast<float>(msg.getControllerValue()) / 127.0f);
                        }
                    }
                }
                if (cursor < numSamples) {
                    rt.sampler.renderBlock(tL + cursor, tR + cursor, numSamples - cursor);
                }
            } else if (track.instrumentType == "poly_synth") {
                int cursor = 0;
                for (const auto metadata : activeMidi) {
                    const int pos = std::clamp(metadata.samplePosition, cursor, numSamples);
                    if (pos > cursor) {
                        rt.synth.renderBlock(tL + cursor, tR + cursor, pos - cursor);
                        cursor = pos;
                    }
                    const auto msg = metadata.getMessage();
                    if (msg.isNoteOn()) {
                        rt.synth.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
                    } else if (msg.isNoteOff()) {
                        rt.synth.noteOff(msg.getNoteNumber());
                    } else if (msg.isController()) {
                        if (msg.getControllerNumber() == 64) {
                            rt.synth.setSustainPedal(msg.getControllerValue() >= 64);
                        } else if (msg.getControllerNumber() == 1) {
                            rt.synth.setModWheel(static_cast<float>(msg.getControllerValue()) / 127.0f);
                        }
                    }
                }
                if (cursor < numSamples) {
                    rt.synth.renderBlock(tL + cursor, tR + cursor, numSamples - cursor);
                }
            }
        }

        // 4. Built-in Channel Strip FX (with External Sidechain Compression keying!)
        const float* scL = nullptr;
        const float* scR = nullptr;
        if (track.fx.compEnabled && !track.fx.compSidechainTrackId.empty() && track.fx.compSidechainTrackId != track.id) {
            if (auto scIt = trackRuntimes_.find(track.fx.compSidechainTrackId); scIt != trackRuntimes_.end()) {
                if (scIt->second->sidechainBuf.getNumSamples() >= numSamples) {
                    scL = scIt->second->sidechainBuf.getReadPointer(0);
                    scR = scIt->second->sidechainBuf.getReadPointer(1);
                }
            }
        }
        rt.fx.processBlock(tL, tR, numSamples, bpm, scL, scR);

        // Tap selected track post-EQ spectrum for Visual Parametric EQ UI!
        if (!isOffline && !inspectedTrackId_.empty() && track.id == inspectedTrackId_) {
            // Use masterScratch-independent non-destructive copy via pluginScratch ch 0..1
            if (pluginScratch_.getNumSamples() >= numSamples) {
                float* tapL = pluginScratch_.getWritePointer(0);
                float* tapR = pluginScratch_.getWritePointer(1);
                std::copy_n(tL, numSamples, tapL);
                std::copy_n(tR, numSamples, tapR);
                trackAnalyzer_.processBlock(tapL, tapR, numSamples, bpm, true);
            }
        }

        // 5. Hosted Local VST3 Audio FX inserts in series
        for (const auto& pSlot : track.plugins) {
            if (!pSlot.isInstrument && !pSlot.bypassed) {
                if (auto fxInst = pluginHost_.tryGetInstance(pSlot.id)) {
                    juce::MidiBuffer emptyMidi;
                    processVst3Safe(*fxInst, tL, tR, numSamples, emptyMidi);
                }
            }
        }

        // 6. Track Volume (with Automation!), Constant-Power Pan, Metering & Bus Routing
        const float gain = audible ? dbToLinear(effVolumeDb) : 0.0f;
        const float panAngle = (std::clamp(effPan, -1.0f, 1.0f) + 1.0f) * 0.78539816f;
        const float gainL = gain * std::cos(panAngle) * 1.41421356f;
        const float gainR = gain * std::sin(panAngle) * 1.41421356f;

        float pkL = 0.0f;
        float pkR = 0.0f;

        const int directHwOut = track.outputBus - 1;
        const bool routeDirect = (!isOffline && track.outputBus > 0 && directHwOut < numOutputChannels && outputChannelData[directHwOut]);

        const float sendRev = audible ? std::clamp(effSendRev, 0.0f, 1.0f) : 0.0f;
        const float sendDel = audible ? std::clamp(effSendDel, 0.0f, 1.0f) : 0.0f;

        // Check if routed to a Group Bus Track (Pass 0 -> Pass 1)
        TrackRuntime* targetBusRt = nullptr;
        if (!isBusTrack && !track.routeToBusId.empty()) {
            for (const auto& cand : project_.tracks) {
                if (cand.id == track.routeToBusId && cand.type == "bus") {
                    if (auto bit = trackRuntimes_.find(cand.id); bit != trackRuntimes_.end()) {
                        if (bit->second->busInputBuf.getNumSamples() >= numSamples) {
                            targetBusRt = bit->second.get();
                        }
                    }
                    break;
                }
            }
        }

        // On Bus tracks, obey Mute/Solo strictly when summing to Master
        const float busGate = (isBusTrack && (track.muted || (anySolo && !track.solo))) ? 0.0f : 1.0f;

        for (int i = 0; i < numSamples; ++i) {
            const float sL = tL[i] * gainL * busGate;
            const float sR = tR[i] * gainR * busGate;
            pkL = std::max(pkL, std::fabs(sL));
            pkR = std::max(pkR, std::fabs(sR));

            if (sendRev > 0.001f) {
                revL[i] += sL * sendRev;
                revR[i] += sR * sendRev;
            }
            if (sendDel > 0.001f) {
                delL[i] += sL * sendDel;
                delR[i] += sR * sendDel;
            }

            if (targetBusRt) {
                targetBusRt->busInputBuf.getWritePointer(0)[i] += sL;
                targetBusRt->busInputBuf.getWritePointer(1)[i] += sR;
            } else if (routeDirect) {
                if (track.inputStereo && (directHwOut + 1) < numOutputChannels && outputChannelData[directHwOut + 1]) {
                    outputChannelData[directHwOut][i] += sL;
                    outputChannelData[directHwOut + 1][i] += sR;
                } else {
                    outputChannelData[directHwOut][i] += 0.5f * (sL + sR);
                }
            } else {
                mL[i] += sL;
                mR[i] += sR;
            }
        }

        // Store post-fader signal into sidechain bus for downstream tracks
        if (rt.sidechainBuf.getNumSamples() >= numSamples) {
            float* scDstL = rt.sidechainBuf.getWritePointer(0);
            float* scDstR = rt.sidechainBuf.getWritePointer(1);
            for (int i = 0; i < numSamples; ++i) {
                scDstL[i] = tL[i] * gainL * busGate;
                scDstR[i] = tR[i] * gainR * busGate;
            }
        }

        if (!isOffline) {
            float prevL = rt.peakL.load(std::memory_order_relaxed);
            float prevR = rt.peakR.load(std::memory_order_relaxed);
            rt.peakL.store(std::max(prevL, pkL), std::memory_order_relaxed);
            rt.peakR.store(std::max(prevR, pkR), std::memory_order_relaxed);
        }
    }
    } // end 2-pass mixing loop

    // Global Aux Return Buses (Return A = Studio Reverb, Return B = Tempo Ping-Pong Delay)
    reverbReturnFx_.processBlock(revL, revR, numSamples, bpm);
    delayReturnFx_.processBlock(delL, delR, numSamples, bpm);
    const float revRetGain = dbToLinear(project_.returnBus.reverbReturnDb);
    const float delRetGain = dbToLinear(project_.returnBus.delayReturnDb);
    for (int i = 0; i < numSamples; ++i) {
        mL[i] += revL[i] * revRetGain + delL[i] * delRetGain;
        mR[i] += revR[i] * revRetGain + delR[i] * delRetGain;
    }

    if (!isOffline) {
        transport_.renderMetronome(mL, mR, numSamples, blockStartBeat, bpm);
    }

    // Master Bus Processing (Master EQ -> Glue Comp -> Stereo Width -> Brickwall Limiter -> 512-pt FFT & LUFS)
    masterBus_.processBlock(mL, mR, numSamples, bpm, !isOffline);

    float mPkL = 0.0f;
    float mPkR = 0.0f;
    for (int i = 0; i < numSamples; ++i) {
        const float l = mL[i];
        const float r = mR[i];
        mPkL = std::max(mPkL, std::fabs(l));
        mPkR = std::max(mPkR, std::fabs(r));

        if (numOutputChannels == 1 && outputChannelData[0]) {
            outputChannelData[0][i] += 0.5f * (l + r);
        } else if (numOutputChannels >= 2) {
            if (outputChannelData[0]) outputChannelData[0][i] += l;
            if (outputChannelData[1]) outputChannelData[1][i] += r;
        }
    }

    if (!isOffline) {
        float prevML = masterPeakL_.load(std::memory_order_relaxed);
        float prevMR = masterPeakR_.load(std::memory_order_relaxed);
        masterPeakL_.store(std::max(prevML, mPkL), std::memory_order_relaxed);
        masterPeakR_.store(std::max(prevMR, mPkR), std::memory_order_relaxed);
    }
}

} // namespace felix
