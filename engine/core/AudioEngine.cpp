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

} // namespace

AudioEngine::AudioEngine() {
    audioFormatManager_.registerBasicFormats();
    project_ = createStarterProject();

    transport_.setBpm(project_.bpm);
    transport_.setTimeSignature(project_.timeSigNum, project_.timeSigDen);
    transport_.setLoop(project_.loopEnabled, project_.loopStartBeat, project_.loopEndBeat);
    transport_.setMetronomeEnabled(project_.metronomeEnabled);

    ensureTrackRuntimesLocked(project_);
}

AudioEngine::~AudioEngine() {
    shutdownAudio();
}

bool AudioEngine::initialiseAudio() {
    auto err = deviceManager_.initialiseWithDefaultDevices(0, 2);
    if (err.isNotEmpty()) {
        DBG("AudioDeviceManager init warning: " + err);
    }

    if (auto* dev = deviceManager_.getCurrentAudioDevice()) {
        sampleRate_ = dev->getCurrentSampleRate();
        blockSize_ = dev->getCurrentBufferSizeSamples();
    }

    deviceManager_.addAudioCallback(this);
    return true;
}

void AudioEngine::shutdownAudio() {
    deviceManager_.removeAudioCallback(this);
    pluginHost_.closeAllEditors();
    pluginHost_.unloadAll();
    deviceManager_.closeAudioDevice();
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device) {
    if (device) {
        sampleRate_ = std::max(8000.0, device->getCurrentSampleRate());
        blockSize_ = std::max(64, device->getCurrentBufferSizeSamples());
    }
    atomicSampleRate_.store(sampleRate_, std::memory_order_relaxed);

    transport_.prepare(sampleRate_);
    pluginHost_.prepare(sampleRate_, blockSize_, &playHead_);

    const juce::SpinLock::ScopedLockType lock(graphLock_);
    const int allocSamples = std::max(4096, blockSize_ * 2);
    trackScratch_.setSize(2, allocSamples, false, true, false);
    masterScratch_.setSize(2, allocSamples, false, true, false);
    pluginScratch_.setSize(16, allocSamples, false, true, false);
    trackMidiScratch_.ensureSize(4096);

    for (auto& [id, rt] : trackRuntimes_) {
        rt->synth.prepare(sampleRate_);
        rt->drums.prepare(sampleRate_);
        rt->fx.prepare(sampleRate_);
    }
    audioRunning_.store(true, std::memory_order_relaxed);
}

void AudioEngine::audioDeviceStopped() {
    audioRunning_.store(false, std::memory_order_relaxed);
}

void AudioEngine::ensureTrackRuntimesLocked(const ProjectState& state) {
    for (const auto& t : state.tracks) {
        auto it = trackRuntimes_.find(t.id);
        if (it == trackRuntimes_.end()) {
            auto rt = std::make_unique<TrackRuntime>();
            rt->trackId = t.id;
            rt->synth.prepare(sampleRate_);
            rt->drums.prepare(sampleRate_);
            rt->fx.prepare(sampleRate_);
            rt->synth.setParams(t.synthParams);
            rt->fx.setParams(t.fx);
            trackRuntimes_[t.id] = std::move(rt);
        } else {
            it->second->synth.setParams(t.synthParams);
            it->second->fx.setParams(t.fx);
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
    transport_.stop();
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    for (auto& [id, rt] : trackRuntimes_) {
        rt->synth.allNotesOff();
    }
}

void AudioEngine::setRecording(bool rec) {
    transport_.setRecording(rec);
}

void AudioEngine::setPlayheadBeat(double beat) {
    transport_.setPlayheadBeat(beat);
    transport_.resetMetronomeTracker();
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    for (auto& [id, rt] : trackRuntimes_) {
        rt->synth.allNotesOff();
    }
}

void AudioEngine::setBpm(double bpm) {
    transport_.setBpm(bpm);
    const juce::SpinLock::ScopedLockType lock(graphLock_);
    project_.bpm = transport_.getBpm();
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

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    liveMidiFifo_.prepareToWrite(1, start1, size1, start2, size2);
    if (size1 > 0) {
        liveMidiQueue_[static_cast<size_t>(start1)] = LiveMidiEvent{ trackIdx, pitch, velocity, isNoteOn };
        liveMidiFifo_.finishedWrite(1);
    }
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

    // Cap single imported clip to ~10 minutes to keep RAM predictable
    const int numSamples = static_cast<int>(std::min<int64_t>(totalSamples, static_cast<int64_t>(reader->sampleRate * 600.0)));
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

    // Compute 128 overview peaks for fast Canvas waveform drawing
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
                    // If no VST3 instrument remains, restore default synth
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

    // Reload referenced audio assets
    for (auto& t : loaded.tracks) {
        for (auto& c : t.clips) {
            if (c.kind == "audio" && !c.filePath.empty()) {
                Clip tempClip;
                std::string dummyErr;
                if (loadAudioClipAsset(juce::File(c.filePath), tempClip, dummyErr)) {
                    c.peaks = tempClip.peaks;
                }
            }
        }
        // Reload referenced VST3 plugins if installed locally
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
    endBeat = std::max(4.0, endBeat + 1.0); // Add 1 beat reverb tail

    const double sr = sampleRate_;
    const double totalSeconds = endBeat * (60.0 / std::max(20.0, snapshot.bpm));
    const int64_t totalSamples = static_cast<int64_t>(std::ceil(totalSeconds * sr));

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::FileOutputStream> stream(file.createOutputStream());
    if (!stream) {
        outError = "Could not open output WAV file for writing.";
        return false;
    }

    std::unique_ptr<juce::AudioFormatWriter> writer(
        wavFormat.createWriterFor(stream.get(), sr, 2, 24, {}, 0));
    if (!writer) {
        outError = "Could not create WAV writer.";
        return false;
    }
    stream.release(); // owned by writer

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
        for (auto& [id, rt] : trackRuntimes_) {
            rt->synth.reset();
            rt->drums.reset();
            rt->fx.reset();
        }
        int64_t rendered = 0;
        while (rendered < totalSamples) {
            const int n = static_cast<int>(std::min<int64_t>(kChunk, totalSamples - rendered));
            chunkBuf.clear();
            renderBlockInternal(chunkBuf.getWritePointer(0), chunkBuf.getWritePointer(1), n, true);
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

TelemetrySnapshot AudioEngine::getTelemetry() const {
    TelemetrySnapshot snap;
    snap.isPlaying = transport_.isPlaying();
    snap.isRecording = transport_.isRecording();
    snap.playheadBeat = transport_.getPlayheadBeat();
    snap.cpuLoad = deviceManager_.getCpuUsage();
    snap.sampleRate = sampleRate_;
    snap.bufferSize = blockSize_;
    if (auto* dev = deviceManager_.getCurrentAudioDevice()) {
        snap.deviceName = dev->getName().toStdString();
    } else {
        snap.deviceName = "No Audio Device";
    }
    snap.masterPeakL = masterPeakL_.exchange(0.0f, std::memory_order_relaxed);
    snap.masterPeakR = masterPeakR_.exchange(0.0f, std::memory_order_relaxed);

    const juce::SpinLock::ScopedLockType lock(graphLock_);
    for (const auto& [id, rt] : trackRuntimes_) {
        float l = rt->peakL.exchange(0.0f, std::memory_order_relaxed);
        float r = rt->peakR.exchange(0.0f, std::memory_order_relaxed);
        snap.trackPeaks[id] = { l, r };
    }
    return snap;
}

juce::var AudioEngine::getAudioDeviceInfoVar() const {
    auto* o = new juce::DynamicObject();
    auto* dev = deviceManager_.getCurrentAudioDevice();
    o->setProperty("currentDevice", dev ? dev->getName() : juce::String("None"));
    o->setProperty("currentType", deviceManager_.getCurrentAudioDeviceType());
    o->setProperty("sampleRate", sampleRate_);
    o->setProperty("bufferSize", blockSize_);

    juce::Array<juce::var> devs;
    if (auto* type = deviceManager_.getCurrentDeviceTypeObject()) {
        for (const auto& name : type->getDeviceNames(false)) {
            devs.add(name);
        }
    }
    o->setProperty("availableDevices", devs);
    return juce::var(o);
}

bool AudioEngine::selectAudioDevice(const std::string& deviceName) {
    auto setup = deviceManager_.getAudioDeviceSetup();
    setup.outputDeviceName = juce::String(deviceName);
    auto err = deviceManager_.setAudioDeviceSetup(setup, true);
    return err.isEmpty();
}

void AudioEngine::audioDeviceIOCallbackWithContext(
    const float* const* /*inputChannelData*/,
    int /*numInputChannels*/,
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
    if (numOutputChannels <= 0 || numSamples <= 0) return;

    // Never block the real-time audio thread!
    const juce::SpinLock::ScopedTryLockType tryLock(graphLock_);
    if (!tryLock.isLocked()) return;

    if (numSamples > masterScratch_.getNumSamples()) return;

    float* mL = masterScratch_.getWritePointer(0);
    float* mR = masterScratch_.getWritePointer(1);
    std::fill_n(mL, numSamples, 0.0f);
    std::fill_n(mR, numSamples, 0.0f);

    renderBlockInternal(mL, mR, numSamples, false);

    if (numOutputChannels == 1) {
        for (int i = 0; i < numSamples; ++i) {
            outputChannelData[0][i] = 0.5f * (mL[i] + mR[i]);
        }
    } else {
        std::copy_n(mL, numSamples, outputChannelData[0]);
        std::copy_n(mR, numSamples, outputChannelData[1]);
    }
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

    // Copy stereo track signal into channels 0..1 and zero any aux/sidechain channels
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

void AudioEngine::renderBlockInternal(float* outL, float* outR, int numSamples, bool isOffline) {
    const bool playing = transport_.isPlaying();
    const double bpm = transport_.getBpm();
    const double bps = transport_.beatsPerSample();
    const double spb = transport_.samplesPerBeat();

    double blockStartBeat = transport_.getPlayheadBeat();
    double blockEndBeat = blockStartBeat;
    bool loopWrapped = false;

    if (playing) {
        transport_.advance(numSamples, blockStartBeat, blockEndBeat, loopWrapped);
    }

    const bool justStopped = (wasPlaying_ && !playing);
    wasPlaying_ = playing;

    // Drain live audition MIDI FIFO into per-track temp array (fixed stack capacity, zero alloc)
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

    // Check if any track is soloed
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

    for (size_t ti = 0; ti < project_.tracks.size(); ++ti) {
        const auto& track = project_.tracks[ti];
        auto rtIt = trackRuntimes_.find(track.id);
        if (rtIt == trackRuntimes_.end()) continue;
        auto& rt = *rtIt->second;

        if (justStopped || loopWrapped) {
            rt.synth.allNotesOff();
        }

        const bool audible = !track.muted && (!anySolo || track.solo);

        float* tL = trackScratch_.getWritePointer(0);
        float* tR = trackScratch_.getWritePointer(1);
        std::fill_n(tL, numSamples, 0.0f);
        std::fill_n(tR, numSamples, 0.0f);
        trackMidiScratch_.clear();

        // 1. Live audition MIDI notes for this track
        for (int e = 0; e < numLiveEvents; ++e) {
            if (liveEvents[e].trackIndex == static_cast<int>(ti)) {
                if (liveEvents[e].noteOn) {
                    trackMidiScratch_.addEvent(
                        juce::MidiMessage::noteOn(1, liveEvents[e].pitch, liveEvents[e].velocity), 0);
                } else {
                    trackMidiScratch_.addEvent(
                        juce::MidiMessage::noteOff(1, liveEvents[e].pitch), 0);
                }
            }
        }

        // 2. Sequenced Arrangement Clips (Phase 2 will also check track.playbackSource == "session")
        if (playing) {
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

                        for (int s = 0; s < numSamples; ++s) {
                            double curBeat = blockStartBeat + static_cast<double>(s) * bps;
                            if (loopWrapped && curBeat >= loopEnd) {
                                curBeat = loopStart + (curBeat - loopEnd);
                            }
                            if (curBeat >= clipStart && curBeat < clipEnd) {
                                const double clipLocalBeat = (curBeat - clipStart) + clip.offsetBeats;
                                const double srcSec = clipLocalBeat * secPerBeat;
                                const double srcPos = srcSec * asset.sampleRate;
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
            }
        }

        // 3. Instrument generation (Built-in PolySynth / DrumRack OR Hosted Local VST3 Instrument)
        bool renderedByVst3Instrument = false;
        if (track.instrumentType == "vst3") {
            for (const auto& pSlot : track.plugins) {
                if (pSlot.isInstrument && !pSlot.bypassed) {
                    if (auto inst = pluginHost_.tryGetInstance(pSlot.id)) {
                        processVst3Safe(*inst, tL, tR, numSamples, trackMidiScratch_);
                        renderedByVst3Instrument = true;
                        break;
                    }
                }
            }
        }

        if (!renderedByVst3Instrument && track.type != "audio") {
            if (track.instrumentType == "drum_rack") {
                int cursor = 0;
                for (const auto metadata : trackMidiScratch_) {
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
            } else if (track.instrumentType == "poly_synth") {
                int cursor = 0;
                for (const auto metadata : trackMidiScratch_) {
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
                    }
                }
                if (cursor < numSamples) {
                    rt.synth.renderBlock(tL + cursor, tR + cursor, numSamples - cursor);
                }
            }
        }

        // 4. Built-in Channel Strip FX (EQ -> Comp -> Delay -> Reverb)
        rt.fx.processBlock(tL, tR, numSamples, bpm);

        // 5. Hosted Local VST3 Audio FX inserts in series
        for (const auto& pSlot : track.plugins) {
            if (!pSlot.isInstrument && !pSlot.bypassed) {
                if (auto fxInst = pluginHost_.tryGetInstance(pSlot.id)) {
                    juce::MidiBuffer emptyMidi;
                    processVst3Safe(*fxInst, tL, tR, numSamples, emptyMidi);
                }
            }
        }

        // 6. Track Volume, Constant-Power Pan, Metering & Sum to Master
        const float gain = audible ? dbToLinear(track.volumeDb) : 0.0f;
        const float panAngle = (std::clamp(track.pan, -1.0f, 1.0f) + 1.0f) * 0.78539816f;
        const float gainL = gain * std::cos(panAngle) * 1.41421356f;
        const float gainR = gain * std::sin(panAngle) * 1.41421356f;

        float pkL = 0.0f;
        float pkR = 0.0f;
        for (int i = 0; i < numSamples; ++i) {
            const float sL = tL[i] * gainL;
            const float sR = tR[i] * gainR;
            pkL = std::max(pkL, std::fabs(sL));
            pkR = std::max(pkR, std::fabs(sR));
            outL[i] += sL;
            outR[i] += sR;
        }

        if (!isOffline) {
            float prevL = rt.peakL.load(std::memory_order_relaxed);
            float prevR = rt.peakR.load(std::memory_order_relaxed);
            rt.peakL.store(std::max(prevL, pkL), std::memory_order_relaxed);
            rt.peakR.store(std::max(prevR, pkR), std::memory_order_relaxed);
        }
    }

    // Metronome click on master bus
    if (!isOffline) {
        transport_.renderMetronome(outL, outR, numSamples, blockStartBeat);
    }

    // Master Volume + soft-clipping safety limiter
    const float masterGain = dbToLinear(project_.masterVolumeDb);
    float mPkL = 0.0f;
    float mPkR = 0.0f;
    for (int i = 0; i < numSamples; ++i) {
        float l = outL[i] * masterGain;
        float r = outR[i] * masterGain;
        // Transparent safety saturation above -0.5 dBFS
        if (std::fabs(l) > 0.94f) l = std::tanh(l);
        if (std::fabs(r) > 0.94f) r = std::tanh(r);
        outL[i] = l;
        outR[i] = r;
        mPkL = std::max(mPkL, std::fabs(l));
        mPkR = std::max(mPkR, std::fabs(r));
    }

    if (!isOffline) {
        float prevML = masterPeakL_.load(std::memory_order_relaxed);
        float prevMR = masterPeakR_.load(std::memory_order_relaxed);
        masterPeakL_.store(std::max(prevML, mPkL), std::memory_order_relaxed);
        masterPeakR_.store(std::max(prevMR, mPkR), std::memory_order_relaxed);
    }
}

} // namespace felix
