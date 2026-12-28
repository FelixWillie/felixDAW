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

    deviceManager_.addAudioCallback(this);
    return true;
}

void AudioEngine::shutdownAudio() {
    stopMultitrackRecording();
    deviceManager_.removeAudioCallback(this);
    pluginHost_.closeAllEditors();
    pluginHost_.unloadAll();
    deviceManager_.closeAudioDevice();
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device) {
    if (device) {
        sampleRate_ = std::max(8000.0, device->getCurrentSampleRate());
        blockSize_ = std::max(64, device->getCurrentBufferSizeSamples());
        numActiveInputs_ = device->getActiveInputChannels().countNumberOfSetBits();
        numActiveOutputs_ = device->getActiveOutputChannels().countNumberOfSetBits();
    }
    atomicSampleRate_.store(sampleRate_, std::memory_order_relaxed);

    transport_.prepare(sampleRate_);
    pluginHost_.prepare(sampleRate_, blockSize_, &playHead_);

    const juce::SpinLock::ScopedLockType lock(graphLock_);
    const int allocSamples = std::max(4096, blockSize_ * 2);
    trackScratch_.setSize(2, allocSamples, false, true, false);
    masterScratch_.setSize(2, allocSamples, false, true, false);
    pluginScratch_.setSize(16, allocSamples, false, true, false);
    zeroScratch_.assign(static_cast<size_t>(allocSamples), 0.0f);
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

bool AudioEngine::startMultitrackRecording(int& outArmedCount, std::string& outError) {
    outArmedCount = 0;

    if (activeRecorderCount_.load(std::memory_order_relaxed) > 0) {
        stopMultitrackRecording();
    }

    if (numActiveInputs_ <= 0) {
        outError = "Tidak ada Audio Input aktif. Buka menu 'Mixer I/O' untuk memilih ASIO Mixer / Audio Interface.";
        return false;
    }

    const ProjectState snap = getProjectState();
    std::vector<Track> armedTracks;
    for (const auto& t : snap.tracks) {
        if (t.type == "audio" && t.armed && t.inputChannel >= 0) {
            armedTracks.push_back(t);
        }
    }

    if (armedTracks.empty()) {
        outError = "Belum ada Audio Track yang di-Arm. Klik tombol merah 'R' pada minimal 1 Audio Track dulu!";
        return false;
    }

    auto now = juce::Time::getCurrentTime();
    auto sessionName = "Session_" + now.formatted("%Y%m%d_%H%M%S");
    auto recDir = juce::File("D:\\Felix_DAW\\recordings").getChildFile(sessionName);
    if (!recDir.createDirectory()) {
        recDir = juce::File::getSpecialLocation(juce::File::userMusicDirectory)
                     .getChildFile("FelixDAW_Recordings")
                     .getChildFile(sessionName);
        recDir.createDirectory();
    }

    const double startBeat = transport_.getPlayheadBeat();
    juce::WavAudioFormat wavFormat;
    std::vector<std::unique_ptr<ActiveTrackRecorder>> newRecorders;

    int trackIdx = 1;
    for (const auto& t : armedTracks) {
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

        newRecorders.push_back(std::move(rec));
    }

    if (newRecorders.empty()) {
        outError = "Gagal membuka file WAV di folder rekaman.";
        return false;
    }

    outArmedCount = static_cast<int>(newRecorders.size());
    {
        const juce::SpinLock::ScopedLockType lock(recordLock_);
        activeRecorders_ = std::move(newRecorders);
        activeRecorderCount_.store(outArmedCount, std::memory_order_release);
    }

    transport_.resetMetronomeTracker();
    transport_.setRecording(true);
    return true;
}

bool AudioEngine::stopMultitrackRecording() {
    transport_.setRecording(false);

    std::vector<std::unique_ptr<ActiveTrackRecorder>> finished;
    {
        const juce::SpinLock::ScopedLockType lock(recordLock_);
        finished.swap(activeRecorders_);
        activeRecorderCount_.store(0, std::memory_order_release);
    }

    if (finished.empty()) return false;

    // Destroy ThreadedWriters first so all buffered samples flush to disk cleanly
    struct CompletedTake {
        std::string trackId;
        std::string trackName;
        juce::File file;
        double startBeat = 0.0;
    };
    std::vector<CompletedTake> takes;
    takes.reserve(finished.size());
    for (auto& rec : finished) {
        if (rec->writer) {
            rec->writer.reset(); // flushes and closes WAV file
        }
        takes.push_back({ rec->trackId, rec->trackName, rec->file, rec->startBeat });
    }
    finished.clear();

    // Load recorded WAV clips + overview waveform peaks into timeline tracks
    bool anyAdded = false;
    auto proj = getProjectState();
    for (const auto& take : takes) {
        Clip newClip;
        std::string err;
        if (loadAudioClipAsset(take.file, newClip, err)) {
            newClip.startBeat = take.startBeat;
            for (auto& t : proj.tracks) {
                if (t.id == take.trackId) {
                    t.clips.push_back(newClip);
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

    // Cap single decoded clip to ~30 minutes for live recording sessions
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
        for (auto& [id, rt] : trackRuntimes_) {
            rt->synth.reset();
            rt->drums.reset();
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

TelemetrySnapshot AudioEngine::getTelemetry() const {
    TelemetrySnapshot snap;
    snap.isPlaying = transport_.isPlaying();
    snap.isRecording = transport_.isRecording();
    snap.playheadBeat = transport_.getPlayheadBeat();
    snap.cpuLoad = deviceManager_.getCpuUsage();
    snap.sampleRate = sampleRate_;
    snap.bufferSize = blockSize_;
    snap.deviceType = deviceManager_.getCurrentAudioDeviceType().toStdString();
    snap.numActiveInputs = numActiveInputs_;
    snap.numActiveOutputs = numActiveOutputs_;
    snap.activeRecorderCount = activeRecorderCount_.load(std::memory_order_relaxed);
    if (auto* dev = deviceManager_.getCurrentAudioDevice()) {
        snap.deviceName = dev->getName().toStdString();
    } else {
        snap.deviceName = "No Audio Device";
    }
    snap.masterPeakL = masterPeakL_.exchange(0.0f, std::memory_order_relaxed);
    snap.masterPeakR = masterPeakR_.exchange(0.0f, std::memory_order_relaxed);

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

    if (!deviceType.empty() && deviceManager_.getCurrentAudioDeviceType().toStdString() != deviceType) {
        deviceManager_.setCurrentAudioDeviceType(juce::String(deviceType), true);
    }

    auto setup = deviceManager_.getAudioDeviceSetup();
    const bool isAsio = deviceManager_.getCurrentAudioDeviceType().equalsIgnoreCase("ASIO");

    if (isAsio) {
        const juce::String chosen = !outputDevice.empty() ? juce::String(outputDevice) : juce::String(inputDevice);
        if (chosen.isNotEmpty()) {
            setup.inputDeviceName = chosen;
            setup.outputDeviceName = chosen;
        }
    } else {
        if (!inputDevice.empty()) setup.inputDeviceName = juce::String(inputDevice);
        if (!outputDevice.empty()) setup.outputDeviceName = juce::String(outputDevice);
    }

    if (sampleRate >= 8000.0) setup.sampleRate = sampleRate;
    if (bufferSize >= 32) setup.bufferSize = bufferSize;

    // Unlock ALL available mixer channels (e.g. 32x32 SQ-5 / X32 / M32 / TF5, 18x18 XR18, etc.)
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

    // Never block the real-time audio thread!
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
    std::fill_n(mL, numSamples, 0.0f);
    std::fill_n(mR, numSamples, 0.0f);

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

        // 0. Live Hardware Input Monitoring (for Audio tracks with Monitor enabled)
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

        // 2. Sequenced Arrangement Clips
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

        // 3. Instrument generation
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

        // 4. Built-in Channel Strip FX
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

        // 6. Track Volume, Constant-Power Pan, Metering & Bus Routing
        const float gain = audible ? dbToLinear(track.volumeDb) : 0.0f;
        const float panAngle = (std::clamp(track.pan, -1.0f, 1.0f) + 1.0f) * 0.78539816f;
        const float gainL = gain * std::cos(panAngle) * 1.41421356f;
        const float gainR = gain * std::sin(panAngle) * 1.41421356f;

        float pkL = 0.0f;
        float pkR = 0.0f;

        // Direct Hardware Output Routing for Virtual Soundcheck (outputBus >= 1 -> 0-based hwCh)
        const int directHwOut = track.outputBus - 1;
        const bool routeDirect = (!isOffline && track.outputBus > 0 && directHwOut < numOutputChannels && outputChannelData[directHwOut]);

        for (int i = 0; i < numSamples; ++i) {
            const float sL = tL[i] * gainL;
            const float sR = tR[i] * gainR;
            pkL = std::max(pkL, std::fabs(sL));
            pkR = std::max(pkR, std::fabs(sR));

            if (routeDirect) {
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

        if (!isOffline) {
            float prevL = rt.peakL.load(std::memory_order_relaxed);
            float prevR = rt.peakR.load(std::memory_order_relaxed);
            rt.peakL.store(std::max(prevL, pkL), std::memory_order_relaxed);
            rt.peakR.store(std::max(prevR, pkR), std::memory_order_relaxed);
        }
    }

    // Metronome click on master bus
    if (!isOffline) {
        transport_.renderMetronome(mL, mR, numSamples, blockStartBeat);
    }

    // Master Volume + soft-clipping safety limiter -> Output 1-2
    const float masterGain = dbToLinear(project_.masterVolumeDb);
    float mPkL = 0.0f;
    float mPkR = 0.0f;
    for (int i = 0; i < numSamples; ++i) {
        float l = mL[i] * masterGain;
        float r = mR[i] * masterGain;
        if (std::fabs(l) > 0.94f) l = std::tanh(l);
        if (std::fabs(r) > 0.94f) r = std::tanh(r);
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
