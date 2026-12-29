#pragma once

#include <atomic>
#include <cmath>
#include <algorithm>

namespace felix {

class TransportEngine {
public:
    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
    }

    void play() { isPlaying_.store(true, std::memory_order_relaxed); }
    void stop() {
        isPlaying_.store(false, std::memory_order_relaxed);
        isRecording_.store(false, std::memory_order_relaxed);
    }
    void setRecording(bool r) {
        isRecording_.store(r, std::memory_order_relaxed);
        if (r) isPlaying_.store(true, std::memory_order_relaxed);
    }

    bool isPlaying() const { return isPlaying_.load(std::memory_order_relaxed); }
    bool isRecording() const { return isRecording_.load(std::memory_order_relaxed); }

    void setBpm(double bpm) {
        const double c = std::clamp(bpm, 30.0, 300.0);
        bpm_.store(c, std::memory_order_relaxed);
        effectiveBpm_.store(c, std::memory_order_relaxed);
    }
    double getBpm() const { return bpm_.load(std::memory_order_relaxed); }

    void setTimeSignature(int num, int den) {
        timeSigNum_.store(std::clamp(num, 1, 16), std::memory_order_relaxed);
        timeSigDen_.store(std::clamp(den, 2, 16), std::memory_order_relaxed);
    }
    int getTimeSigNum() const { return timeSigNum_.load(std::memory_order_relaxed); }
    int getTimeSigDen() const { return timeSigDen_.load(std::memory_order_relaxed); }

    void setLoop(bool enabled, double startBeat, double endBeat) {
        loopEnabled_.store(enabled, std::memory_order_relaxed);
        const double s = std::max(0.0, startBeat);
        const double e = std::max(s + 1.0, endBeat);
        loopStartBeat_.store(s, std::memory_order_relaxed);
        loopEndBeat_.store(e, std::memory_order_relaxed);
    }
    bool isLoopEnabled() const { return loopEnabled_.load(std::memory_order_relaxed); }
    double getLoopStartBeat() const { return loopStartBeat_.load(std::memory_order_relaxed); }
    double getLoopEndBeat() const { return loopEndBeat_.load(std::memory_order_relaxed); }

    void setMetronomeEnabled(bool enabled) { metronomeEnabled_.store(enabled, std::memory_order_relaxed); }
    bool isMetronomeEnabled() const { return metronomeEnabled_.load(std::memory_order_relaxed); }

    void setPlayheadBeat(double beat) {
        playheadBeat_.store(std::max(0.0, beat), std::memory_order_relaxed);
    }
    double getPlayheadBeat() const {
        return playheadBeat_.load(std::memory_order_relaxed);
    }

    double beatsPerSample() const {
        return getBpm() / (60.0 * sampleRate_);
    }

    double samplesPerBeat() const {
        return (60.0 * sampleRate_) / std::max(20.0, getBpm());
    }

    // Advances playhead by numSamples using effective BPM (supports Tempo Automation!)
    void advanceWithBpm(int numSamples, double effectiveBpm, double& outStartBeat, double& outEndBeat, bool& outWrapped) {
        const double clampedBpm = std::clamp(effectiveBpm, 30.0, 300.0);
        effectiveBpm_.store(clampedBpm, std::memory_order_relaxed);
        const double start = playheadBeat_.load(std::memory_order_relaxed);
        outStartBeat = start;
        outWrapped = false;

        if (!isPlaying()) {
            outEndBeat = start;
            return;
        }

        const double bps = clampedBpm / (60.0 * sampleRate_);
        double next = start + static_cast<double>(numSamples) * bps;
        // Never loop-wrap while actively recording a live session!
        if (isLoopEnabled() && !isRecording()) {
            const double loopStart = getLoopStartBeat();
            const double loopEnd = getLoopEndBeat();
            if (start < loopEnd && next >= loopEnd) {
                next = loopStart + (next - loopEnd);
                outWrapped = true;
            }
        }
        outEndBeat = next;
        playheadBeat_.store(next, std::memory_order_relaxed);
    }

    // Backwards-compatible advance using static base BPM
    void advance(int numSamples, double& outStartBeat, double& outEndBeat, bool& outWrapped) {
        advanceWithBpm(numSamples, getBpm(), outStartBeat, outEndBeat, outWrapped);
    }

    double getEffectiveBpm() const {
        return effectiveBpm_.load(std::memory_order_relaxed);
    }

    void renderMetronome(float* outL, float* outR, int numSamples, double blockStartBeat, double effectiveBpm = -1.0) {
        if (!isPlaying() || !isMetronomeEnabled()) {
            clickEnv_ = 0.0f;
            return;
        }

        const double activeBpm = (effectiveBpm > 0.0) ? std::clamp(effectiveBpm, 30.0, 300.0) : getEffectiveBpm();
        const double bps = activeBpm / (60.0 * sampleRate_);
        const int num = std::max(1, getTimeSigNum());
        const int den = std::max(2, getTimeSigDen());
        // Quarter-note beat unit for x/4; eighth-note pulse (0.5 beat) for x/8 (e.g. 6/8, 7/8)!
        const double clickStepBeats = (den == 8) ? 0.5 : 1.0;
        const float dt = 1.0f / static_cast<float>(sampleRate_);
        constexpr float twoPi = 6.283185307f;

        for (int i = 0; i < numSamples; ++i) {
            const double beat = blockStartBeat + static_cast<double>(i) * bps;
            const int clickIdx = static_cast<int>(std::floor(beat / clickStepBeats));
            if (clickIdx != lastMetronomeBeat_) {
                lastMetronomeBeat_ = clickIdx;
                const int posInBar = ((clickIdx % num) + num) % num;
                const bool downbeat = (posInBar == 0);
                const bool secondaryAccent = (den == 8 && num == 6 && posInBar == 3);
                clickFreq_ = downbeat ? 1320.0f : (secondaryAccent ? 1046.5f : 880.0f);
                clickEnv_ = downbeat ? 0.30f : (secondaryAccent ? 0.23f : 0.17f);
                clickPhase_ = 0.0f;
            }

            if (clickEnv_ > 0.0005f) {
                clickPhase_ += clickFreq_ * dt;
                const float s = std::sin(twoPi * clickPhase_) * clickEnv_;
                outL[i] += s;
                outR[i] += s;
                clickEnv_ *= std::exp(-dt * 42.0f);
            }
        }
    }

    void resetMetronomeTracker() {
        lastMetronomeBeat_ = -1;
        clickEnv_ = 0.0f;
    }

private:
    double sampleRate_ = 48000.0;
    std::atomic<bool> isPlaying_{false};
    std::atomic<bool> isRecording_{false};
    std::atomic<double> bpm_{122.0};
    std::atomic<double> effectiveBpm_{122.0};
    std::atomic<int> timeSigNum_{4};
    std::atomic<int> timeSigDen_{4};
    std::atomic<bool> loopEnabled_{true};
    std::atomic<double> loopStartBeat_{0.0};
    std::atomic<double> loopEndBeat_{16.0};
    std::atomic<bool> metronomeEnabled_{false};
    std::atomic<double> playheadBeat_{0.0};

    int lastMetronomeBeat_ = -1;
    float clickPhase_ = 0.0f;
    float clickFreq_ = 880.0f;
    float clickEnv_ = 0.0f;
};

} // namespace felix
