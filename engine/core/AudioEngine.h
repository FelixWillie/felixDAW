#pragma once

#include <memory>
#include <string>
#include <vector>
#include <array>
#include <unordered_map>
#include <atomic>
#include <mutex>
#include <functional>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "core/ProjectModel.h"
#include "core/TransportEngine.h"
#include "dsp/PolySynth.h"
#include "dsp/ElectricPianoSynth.h"
#include "dsp/DrumSampler.h"
#include "dsp/ChannelStripFX.h"
#include "dsp/MasterBusProcessor.h"
#include "dsp/MidiArpeggiator.h"
#include "dsp/MidiChordTrigger.h"
#include "dsp/ModulationEngine.h"
#include "dsp/TransientSlicer.h"
#include "dsp/AudioWarp.h"
#include "hosting/PluginHostManager.h"

namespace felix {

struct DecodedAudioAsset {
    std::string filePath;
    double sampleRate = 48000.0;
    juce::AudioBuffer<float> buffer;
    std::vector<float> overviewPeaks;
};

struct TelemetrySnapshot {
    bool isPlaying = false;
    bool isRecording = false;
    double playheadBeat = 0.0;
    double currentBpm = 122.0;
    double recordStartBeat = 0.0;
    double cpuLoad = 0.0;
    double sampleRate = 48000.0;
    int bufferSize = 512;
    std::string deviceName;
    std::string deviceType;
    int numActiveInputs = 0;
    int numActiveOutputs = 0;
    int activeRecorderCount = 0;
    int connectedMidiInputs = 0;
    float masterPeakL = 0.0f;
    float masterPeakR = 0.0f;
    float momentaryLufs = -70.0f;
    float limiterGrDb = 0.0f;
    std::array<float, MasterBusProcessor::kNumBands> spectrumBands{};
    std::array<float, MasterBusProcessor::kNumBands> trackSpectrumBands{};
    std::vector<float> inputPeaks;
    std::unordered_map<std::string, std::pair<float, float>> trackPeaks;
};

class AudioEngine : public juce::AudioIODeviceCallback,
                    public juce::MidiInputCallback {
public:
    static constexpr int kMaxHardwareChannels = 64;

    AudioEngine();
    ~AudioEngine() override;

    bool initialiseAudio();
    void shutdownAudio();

    void setOnProjectUpdated(std::function<void(const ProjectState&)> cb) {
        onProjectUpdated_ = std::move(cb);
    }

    // Project state sync
    ProjectState getProjectState() const;
    void setProjectState(const ProjectState& state);

    // Transport & Multitrack Audio + MIDI Recording controls
    void play();
    void stop();
    bool startMultitrackRecording(int& outArmedCount, std::string& outError);
    bool stopMultitrackRecording();
    void setPlayheadBeat(double beat);
    void setBpm(double bpm);
    void setTimeSignature(int num, int den);
    void setLoop(bool enabled, double startBeat, double endBeat);
    void setMetronome(bool enabled);

    // Phase 2: Hybrid Session View controls (Ableton Session View / Logic Live Loops)
    ProjectState launchSessionClip(const std::string& trackId, int sceneIndex);
    ProjectState stopSessionTrack(const std::string& trackId);
    ProjectState launchSessionScene(int sceneIndex);
    ProjectState returnAllToArrangement();

    // Live MIDI audition & capture (from Piano Roll, Virtual Keyboard, or USB MIDI hardware)
    void triggerLiveNote(const std::string& trackId, int pitch, float velocity, bool isNoteOn);
    void triggerLiveCC(const std::string& trackId, int ccNumber, int ccValue);

    // v1.0 Auto-Backup & Crash Recovery (.sonar_autosave.fdaw)
    juce::File getAutoBackupFile() const;
    bool hasAutoBackup() const;
    bool saveAutoBackup() const;
    bool loadAutoBackup(ProjectState& outState, std::string& outError);

    // Audio asset import, Custom Drum Pad Sample & Melodic Sampler loader
    bool loadAudioClipAsset(const juce::File& file, Clip& outClip, std::string& outError);
    bool loadDrumPadSample(const std::string& trackId, int pitch, const juce::File& file, std::string& outError);
    void clearDrumPadSample(const std::string& trackId, int pitch);
    bool loadSamplerFile(const std::string& trackId, const juce::File& file, std::string& outError);

    // Standard MIDI (.mid) Import/Export, Bounce Track & v0.9 Transient Slicer
    bool importMidiFile(const juce::File& file, int& outTracksImported, std::string& outError);
    bool exportMidiFile(const juce::File& file, std::string& outError) const;
    bool bounceTrackToAudio(const std::string& trackId, std::string& outError);
    bool sliceAudioClipToDrumRack(const std::string& trackId, const std::string& clipId, int& outSliceCount, std::string& outError);

    // Selected track spectrum tap for Visual Parametric EQ
    void setInspectedTrackId(const std::string& trackId);

    // Local VST3 plugin hosting
    PluginHostManager& getPluginHost() { return pluginHost_; }
    bool attachVst3PluginToTrack(const std::string& trackId,
                                 const std::string& pluginId,
                                 PluginSlot& outSlot,
                                 std::string& outError);
    bool removeVst3PluginFromTrack(const std::string& trackId, const std::string& slotId);

    // Save / Load / Offline Mixdown & Multi-Track Stems Export
    bool saveProjectToFile(const juce::File& file, std::string& outError) const;
    bool loadProjectFromFile(const juce::File& file, ProjectState& outState, std::string& outError);
    bool exportProjectToWav(const juce::File& file, std::string& outError);
    bool exportStemsToDirectory(const juce::File& targetDir, int& outFilesWritten, std::string& outError);

    // Universal Audio Device I/O (ASIO / WASAPI / DirectSound up to 64x64)
    TelemetrySnapshot getTelemetry() const;
    juce::var getAudioDeviceInfoVar();
    bool configureAudioDevice(const std::string& deviceType,
                              const std::string& inputDevice,
                              const std::string& outputDevice,
                              double sampleRate,
                              int bufferSize,
                              std::string& outError);
    void rescanAudioDevices();
    bool openAsioControlPanel();

    // Verification & diagnostics helpers
    const juce::AudioPlayHead& getPlayHead() const { return playHead_; }
    void prepareForOfflineVerification(double sr, int bs, int simInputs, int simOutputs);

    // juce::AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext(
        const float* const* inputChannelData,
        int numInputChannels,
        float* const* outputChannelData,
        int numOutputChannels,
        int numSamples,
        const juce::AudioIODeviceCallbackContext& context) override;

    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    // juce::MidiInputCallback (Hardware USB MIDI keyboards / drum pads)
    void handleIncomingMidiMessage(juce::MidiInput* source, const juce::MidiMessage& message) override;

private:
    struct TrackRuntime {
        std::string trackId;
        PolySynth synth;
        ElectricPianoSynth epiano;
        DrumSampler drums;
        MelodicSampler sampler;
        MidiChordTrigger chordTrigger;
        MidiArpeggiator arp;
        ChannelStripFX fx;
        juce::AudioBuffer<float> sidechainBuf;
        juce::AudioBuffer<float> busInputBuf;
        std::atomic<float> peakL{0.0f};
        std::atomic<float> peakR{0.0f};
    };

    struct ActiveTrackRecorder {
        std::string trackId;
        std::string trackName;
        juce::File file;
        int inputChannel = 0;
        bool stereo = false;
        double startBeat = 0.0;
        std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
    };

    struct RecordedMidiNoteDraft {
        int pitch = 60;
        double startBeat = 0.0;
        int velocity = 100;
    };

    struct ActiveMidiTrackRecorder {
        std::string trackId;
        double startBeat = 0.0;
        std::vector<RecordedMidiNoteDraft> openNotes;
        std::vector<MidiNote> completedNotes;
    };

    struct LiveMidiEvent {
        int trackIndex = -1;
        int pitch = 60;
        float velocity = 0.8f;
        bool noteOn = true;
        bool isCC = false;
        int ccNumber = 0;
        int ccValue = 0;
    };

    class FelixPlayHead : public juce::AudioPlayHead {
    public:
        FelixPlayHead(const TransportEngine& t, const std::atomic<double>& sr)
            : transport_(t), sampleRate_(sr) {}

        juce::Optional<PositionInfo> getPosition() const override {
            PositionInfo info;
            const double bpm = transport_.getEffectiveBpm();
            const double ppq = transport_.getPlayheadBeat();
            const double sr = std::max(8000.0, sampleRate_.load(std::memory_order_relaxed));
            const int num = transport_.getTimeSigNum();
            const int den = transport_.getTimeSigDen();

            const double sec = ppq * (60.0 / std::max(20.0, bpm));
            const int64_t bar = static_cast<int64_t>(std::floor(ppq / std::max(1, num)));
            const double lastBarPpq = static_cast<double>(bar * num);

            info.setBpm(bpm);
            info.setTimeSignature(TimeSignature{ num, den });
            info.setPpqPosition(ppq);
            info.setPpqPositionOfLastBarStart(lastBarPpq);
            info.setBarCount(bar);
            info.setTimeInSeconds(sec);
            info.setTimeInSamples(static_cast<int64_t>(sec * sr));
            info.setIsPlaying(transport_.isPlaying());
            info.setIsRecording(transport_.isRecording());
            info.setIsLooping(transport_.isLoopEnabled());
            info.setLoopPoints(LoopPoints{ transport_.getLoopStartBeat(), transport_.getLoopEndBeat() });
            return info;
        }

    private:
        const TransportEngine& transport_;
        const std::atomic<double>& sampleRate_;
    };

    void ensureTrackRuntimesLocked(const ProjectState& state);
    void enableAllMidiInputs();
    void renderBlockInternal(const float* const* inputChannelData,
                             int numInputChannels,
                             float* const* outputChannelData,
                             int numOutputChannels,
                             int numSamples,
                             bool isOffline);
    void processVst3Safe(juce::AudioPluginInstance& inst, float* tL, float* tR, int numSamples, juce::MidiBuffer& midi);

    juce::AudioDeviceManager deviceManager_;
    juce::AudioFormatManager audioFormatManager_;
    PluginHostManager pluginHost_;
    TransportEngine transport_;
    std::atomic<double> atomicSampleRate_{48000.0};
    FelixPlayHead playHead_{transport_, atomicSampleRate_};

    mutable juce::SpinLock graphLock_;
    ProjectState project_;
    std::unordered_map<std::string, std::unique_ptr<TrackRuntime>> trackRuntimes_;
    std::unordered_map<std::string, std::shared_ptr<DecodedAudioAsset>> audioAssets_;

    // Background disk writer thread & lock-free active multitrack recorders
    juce::TimeSliceThread recordWriterThread_{"FelixMultitrackDiskWriter"};
    mutable juce::SpinLock recordLock_;
    std::vector<std::unique_ptr<ActiveTrackRecorder>> activeRecorders_;
    std::unordered_map<std::string, ActiveMidiTrackRecorder> activeMidiRecorders_;
    std::atomic<int> activeRecorderCount_{0};
    std::atomic<double> recordStartBeat_{0.0};
    std::function<void(const ProjectState&)> onProjectUpdated_;

    // Pre-allocated real-time scratch buffers
    juce::AudioBuffer<float> trackScratch_;
    juce::AudioBuffer<float> masterScratch_;
    juce::AudioBuffer<float> reverbSendScratch_;
    juce::AudioBuffer<float> delaySendScratch_;
    juce::AudioBuffer<float> pluginScratch_;
    std::vector<float> zeroScratch_;
    juce::MidiBuffer trackMidiScratch_;
    juce::MidiBuffer chordMidiScratch_;
    juce::MidiBuffer arpMidiScratch_;

    // Cached decoded drum pad samples (path -> decoded stereo buffer)
    std::unordered_map<std::string, std::shared_ptr<DrumPadSampleData>> drumSampleCache_;

    // Global Master Bus, Per-Track FFT Analyzer & Aux Return Buses
    MasterBusProcessor masterBus_;
    MasterBusProcessor trackAnalyzer_;
    std::string inspectedTrackId_;
    ChannelStripFX reverbReturnFx_;
    ChannelStripFX delayReturnFx_;

    // Lock-free FIFO for live MIDI audition from UI & USB MIDI controllers
    static constexpr int kLiveFifoSize = 256;
    juce::AbstractFifo liveMidiFifo_{kLiveFifoSize};
    std::array<LiveMidiEvent, kLiveFifoSize> liveMidiQueue_{};

    double sampleRate_ = 48000.0;
    int blockSize_ = 512;
    int numActiveInputs_ = 0;
    int numActiveOutputs_ = 2;
    int connectedMidiInputs_ = 0;
    bool wasPlaying_ = false;
    mutable std::atomic<float> masterPeakL_{0.0f};
    mutable std::atomic<float> masterPeakR_{0.0f};
    mutable std::array<std::atomic<float>, kMaxHardwareChannels> inputChannelPeaks_{};
    std::atomic<bool> audioRunning_{false};
};

} // namespace felix
