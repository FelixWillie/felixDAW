#pragma once

#include <memory>
#include <string>
#include <vector>
#include <unordered_map>
#include <atomic>
#include <mutex>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "core/ProjectModel.h"
#include "core/TransportEngine.h"
#include "dsp/PolySynth.h"
#include "dsp/DrumSampler.h"
#include "dsp/ChannelStripFX.h"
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
    double cpuLoad = 0.0;
    double sampleRate = 48000.0;
    int bufferSize = 512;
    std::string deviceName;
    float masterPeakL = 0.0f;
    float masterPeakR = 0.0f;
    std::unordered_map<std::string, std::pair<float, float>> trackPeaks;
};

class AudioEngine : public juce::AudioIODeviceCallback {
public:
    AudioEngine();
    ~AudioEngine() override;

    bool initialiseAudio();
    void shutdownAudio();

    // Project state sync
    ProjectState getProjectState() const;
    void setProjectState(const ProjectState& state);

    // Transport controls
    void play();
    void stop();
    void setRecording(bool rec);
    void setPlayheadBeat(double beat);
    void setBpm(double bpm);
    void setLoop(bool enabled, double startBeat, double endBeat);
    void setMetronome(bool enabled);

    // Live MIDI audition (from Piano Roll / virtual keyboard)
    void triggerLiveNote(const std::string& trackId, int pitch, float velocity, bool isNoteOn);

    // Audio asset import (WAV/AIFF/FLAC/MP3/OGG)
    bool loadAudioClipAsset(const juce::File& file, Clip& outClip, std::string& outError);

    // Local VST3 plugin hosting
    PluginHostManager& getPluginHost() { return pluginHost_; }
    bool attachVst3PluginToTrack(const std::string& trackId,
                                 const std::string& pluginId,
                                 PluginSlot& outSlot,
                                 std::string& outError);
    bool removeVst3PluginFromTrack(const std::string& trackId, const std::string& slotId);

    // Save / Load / Offline Export
    bool saveProjectToFile(const juce::File& file, std::string& outError) const;
    bool loadProjectFromFile(const juce::File& file, ProjectState& outState, std::string& outError);
    bool exportProjectToWav(const juce::File& file, std::string& outError);

    // Audio device telemetry & setup
    TelemetrySnapshot getTelemetry() const;
    juce::var getAudioDeviceInfoVar() const;
    bool selectAudioDevice(const std::string& deviceName);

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

private:
    struct TrackRuntime {
        std::string trackId;
        PolySynth synth;
        DrumSampler drums;
        ChannelStripFX fx;
        std::atomic<float> peakL{0.0f};
        std::atomic<float> peakR{0.0f};
    };

    struct LiveMidiEvent {
        int trackIndex = -1;
        int pitch = 60;
        float velocity = 0.8f;
        bool noteOn = true;
    };

    class FelixPlayHead : public juce::AudioPlayHead {
    public:
        FelixPlayHead(const TransportEngine& t, const std::atomic<double>& sr)
            : transport_(t), sampleRate_(sr) {}

        juce::Optional<PositionInfo> getPosition() const override {
            PositionInfo info;
            const double bpm = transport_.getBpm();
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
    void renderBlockInternal(float* outL, float* outR, int numSamples, bool isOffline);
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

    // Pre-allocated real-time scratch buffers
    juce::AudioBuffer<float> trackScratch_;
    juce::AudioBuffer<float> masterScratch_;
    juce::AudioBuffer<float> pluginScratch_;
    juce::MidiBuffer trackMidiScratch_;

    // Lock-free FIFO for live MIDI audition from UI
    static constexpr int kLiveFifoSize = 256;
    juce::AbstractFifo liveMidiFifo_{kLiveFifoSize};
    std::array<LiveMidiEvent, kLiveFifoSize> liveMidiQueue_{};

    double sampleRate_ = 48000.0;
    int blockSize_ = 512;
    bool wasPlaying_ = false;
    mutable std::atomic<float> masterPeakL_{0.0f};
    mutable std::atomic<float> masterPeakR_{0.0f};
    std::atomic<bool> audioRunning_{false};
};

} // namespace felix
