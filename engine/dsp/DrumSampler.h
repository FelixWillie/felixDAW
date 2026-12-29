#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>

namespace felix {

struct DrumPadSampleData {
    std::string filePath;
    double sampleRate = 48000.0;
    juce::AudioBuffer<float> buffer;
};

struct DrumPadConfig {
    int pitch = 36;
    std::string name;
    std::string samplePath;
    float gainDb = 0.0f;
    float pitchSemitones = 0.0f;
    float pan = 0.0f;
    bool muted = false;
};

// Real-time zero-allocation Hybrid Drum Rack:
// Supports BOTH custom loaded WAV/MP3/FLAC one-shot samples per pad AND built-in 808/909 drum synthesis!
class DrumSampler {
public:
    static constexpr int kMaxVoices = 24;

    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() {
        for (auto& v : voices_) v = DrumVoice{};
    }

    void setPadConfig(int pitch, const DrumPadConfig& cfg, std::shared_ptr<DrumPadSampleData> sample) {
        if (pitch < 0 || pitch > 127) return;
        padConfigs_[static_cast<size_t>(pitch)] = cfg;
        padHasConfig_[static_cast<size_t>(pitch)] = true;
        padSamples_[static_cast<size_t>(pitch)] = std::move(sample);
    }

    void clearCustomPads() {
        padHasConfig_.fill(false);
        for (auto& s : padSamples_) s.reset();
    }

    void trigger(int pitch, float velocity) {
        if (pitch < 0 || pitch > 127) return;

        const bool hasCfg = padHasConfig_[static_cast<size_t>(pitch)];
        const DrumPadConfig cfg = hasCfg ? padConfigs_[static_cast<size_t>(pitch)] : DrumPadConfig{};
        if (hasCfg && cfg.muted) return;

        const float vel = std::clamp(velocity, 0.05f, 1.0f);

        // Closed hat (42/44) chokes Open hat (46)
        if (pitch == 42 || pitch == 44) {
            for (auto& v : voices_) {
                if (v.active && (v.kind == Kind::OpenHat || v.sourcePitch == 46)) {
                    v.decayRate = std::max(v.decayRate * 12.0f, 80.0f);
                    v.choking = true;
                }
            }
        }

        DrumVoice* slot = nullptr;
        for (auto& v : voices_) {
            if (!v.active) {
                slot = &v;
                break;
            }
        }
        if (!slot) slot = &voices_[0];

        *slot = DrumVoice{};
        slot->active = true;
        slot->sourcePitch = pitch;
        slot->velocity = vel * (hasCfg ? std::pow(10.0f, cfg.gainDb / 20.0f) : 1.0f);
        slot->timeSec = 0.0f;

        // If custom audio sample is loaded for this pad, use Sample playback voice!
        auto samplePtr = padSamples_[static_cast<size_t>(pitch)];
        if (samplePtr && samplePtr->buffer.getNumSamples() > 1) {
            slot->kind = Kind::CustomSample;
            slot->sampleData = std::move(samplePtr);
            slot->samplePos = 0.0;
            const double srRatio = slot->sampleData->sampleRate / sampleRate_;
            const double pitchRatio = std::pow(2.0, static_cast<double>(cfg.pitchSemitones) / 12.0);
            slot->sampleInc = std::clamp(srRatio * pitchRatio, 0.125, 4.0);
            slot->pan = std::clamp(cfg.pan, -1.0f, 1.0f);
            slot->chokeEnv = 1.0f;
            return;
        }

        const float tuneFactor = hasCfg ? std::pow(2.0f, cfg.pitchSemitones / 12.0f) : 1.0f;
        const float customPan = hasCfg ? cfg.pan : 0.0f;

        switch (pitch) {
            case 36: // Kick
                slot->kind = Kind::Kick;
                slot->baseFreq = 48.0f * tuneFactor;
                slot->startFreq = 165.0f * tuneFactor;
                slot->decayRate = 7.5f;
                slot->pan = customPan;
                break;
            case 37: // Rimshot
                slot->kind = Kind::Rim;
                slot->baseFreq = 420.0f * tuneFactor;
                slot->decayRate = 48.0f;
                slot->pan = hasCfg ? customPan : 0.1f;
                break;
            case 38: // Snare
            case 40:
                slot->kind = Kind::Snare;
                slot->baseFreq = 185.0f * tuneFactor;
                slot->startFreq = 310.0f * tuneFactor;
                slot->decayRate = 13.5f;
                slot->pan = customPan;
                break;
            case 39: // Clap
                slot->kind = Kind::Clap;
                slot->decayRate = 11.0f;
                slot->pan = hasCfg ? customPan : -0.08f;
                break;
            case 41: // Low Tom
                slot->kind = Kind::Tom;
                slot->baseFreq = 85.0f * tuneFactor;
                slot->startFreq = 140.0f * tuneFactor;
                slot->decayRate = 8.0f;
                slot->pan = hasCfg ? customPan : -0.35f;
                break;
            case 43: // Mid Tom
                slot->kind = Kind::Tom;
                slot->baseFreq = 115.0f * tuneFactor;
                slot->startFreq = 185.0f * tuneFactor;
                slot->decayRate = 9.0f;
                slot->pan = hasCfg ? customPan : 0.05f;
                break;
            case 45: // Hi Tom
                slot->kind = Kind::Tom;
                slot->baseFreq = 155.0f * tuneFactor;
                slot->startFreq = 240.0f * tuneFactor;
                slot->decayRate = 10.0f;
                slot->pan = hasCfg ? customPan : 0.35f;
                break;
            case 42: // Closed Hat
            case 44:
                slot->kind = Kind::ClosedHat;
                slot->decayRate = 42.0f;
                slot->pan = hasCfg ? customPan : 0.18f;
                break;
            case 46: // Open Hat
                slot->kind = Kind::OpenHat;
                slot->decayRate = 5.5f;
                slot->pan = hasCfg ? customPan : 0.22f;
                break;
            case 49: // Crash
            case 51: // Ride
                slot->kind = Kind::Cymbal;
                slot->decayRate = (pitch == 49) ? 2.4f : 4.2f;
                slot->pan = hasCfg ? customPan : ((pitch == 49) ? -0.25f : 0.28f);
                break;
            default: {
                slot->kind = Kind::Tom;
                slot->baseFreq = 440.0f * std::pow(2.0f, (static_cast<float>(pitch) - 69.0f) / 12.0f) * tuneFactor;
                slot->startFreq = slot->baseFreq * 1.45f;
                slot->decayRate = 12.0f;
                slot->pan = customPan;
                break;
            }
        }
    }

    void renderBlock(float* outL, float* outR, int numSamples) {
        const float dt = 1.0f / static_cast<float>(sampleRate_);
        constexpr float twoPi = 6.283185307f;

        for (auto& v : voices_) {
            if (!v.active) continue;

            const float gainL = std::sqrt(0.5f * (1.0f - std::clamp(v.pan, -1.0f, 1.0f))) * v.velocity;
            const float gainR = std::sqrt(0.5f * (1.0f + std::clamp(v.pan, -1.0f, 1.0f))) * v.velocity;

            if (v.kind == Kind::CustomSample) {
                if (!v.sampleData) {
                    v.active = false;
                    continue;
                }
                const int len = v.sampleData->buffer.getNumSamples();
                const float* sL = v.sampleData->buffer.getReadPointer(0);
                const float* sR = v.sampleData->buffer.getNumChannels() > 1
                                      ? v.sampleData->buffer.getReadPointer(1)
                                      : sL;
                for (int i = 0; i < numSamples; ++i) {
                    const int idx = static_cast<int>(v.samplePos);
                    if (idx < 0 || idx + 1 >= len) {
                        v.active = false;
                        break;
                    }
                    if (v.choking) {
                        v.chokeEnv *= std::exp(-dt * 95.0f);
                        if (v.chokeEnv < 0.001f) {
                            v.active = false;
                            break;
                        }
                    }
                    const float frac = static_cast<float>(v.samplePos - idx);
                    const float l = (sL[idx] + frac * (sL[idx + 1] - sL[idx])) * v.chokeEnv;
                    const float r = (sR[idx] + frac * (sR[idx + 1] - sR[idx])) * v.chokeEnv;
                    outL[i] += l * gainL;
                    outR[i] += r * gainR;
                    v.samplePos += v.sampleInc;
                }
                continue;
            }

            for (int i = 0; i < numSamples; ++i) {
                const float t = v.timeSec;
                const float env = std::exp(-t * v.decayRate);

                if (env < 0.0008f && t > 0.03f) {
                    v.active = false;
                    break;
                }

                float s = 0.0f;
                switch (v.kind) {
                    case Kind::Kick: {
                        const float pitchEnv = std::exp(-t * 46.0f);
                        const float freq = v.baseFreq + (v.startFreq - v.baseFreq) * pitchEnv;
                        v.phase += freq * dt;
                        const float body = std::sin(twoPi * v.phase) * env;
                        const float click = std::exp(-t * 280.0f) * nextNoise() * 0.35f;
                        s = std::tanh((body * 1.35f + click) * 1.25f) * 0.85f;
                        break;
                    }
                    case Kind::Snare: {
                        const float pitchEnv = std::exp(-t * 35.0f);
                        const float freq = v.baseFreq + (v.startFreq - v.baseFreq) * pitchEnv;
                        v.phase += freq * dt;
                        const float body = std::sin(twoPi * v.phase) * std::exp(-t * 18.0f) * 0.55f;
                        const float n = nextNoise();
                        v.hpState = 0.72f * (v.hpState + n - v.prevNoise);
                        v.prevNoise = n;
                        const float wires = v.hpState * env * 0.75f;
                        s = std::tanh((body + wires) * 1.15f) * 0.72f;
                        break;
                    }
                    case Kind::Clap: {
                        float burst = 0.0f;
                        if (t < 0.008f) burst = 1.0f;
                        else if (t >= 0.011f && t < 0.019f) burst = 0.9f;
                        else if (t >= 0.022f && t < 0.030f) burst = 0.85f;
                        const float tail = std::exp(-std::max(0.0f, t - 0.025f) * v.decayRate);
                        const float n = nextNoise();
                        v.hpState = 0.65f * (v.hpState + n - v.prevNoise);
                        v.prevNoise = n;
                        s = v.hpState * (burst * 0.65f + tail * 0.75f) * 0.6f;
                        break;
                    }
                    case Kind::ClosedHat:
                    case Kind::OpenHat:
                    case Kind::Cymbal: {
                        const float n = nextNoise();
                        v.hpState = 0.86f * (v.hpState + n - v.prevNoise);
                        v.prevNoise = n;
                        v.phase += 420.0f * dt;
                        const float metal = (std::sin(twoPi * v.phase * 1.0f)
                                           + std::sin(twoPi * v.phase * 1.47f)
                                           + std::sin(twoPi * v.phase * 2.09f)) * 0.16f;
                        s = (v.hpState * 0.82f + metal * 0.35f) * env * 0.45f;
                        break;
                    }
                    case Kind::Tom: {
                        const float pitchEnv = std::exp(-t * 28.0f);
                        const float freq = v.baseFreq + (v.startFreq - v.baseFreq) * pitchEnv;
                        v.phase += freq * dt;
                        s = std::sin(twoPi * v.phase) * env * 0.65f;
                        break;
                    }
                    case Kind::Rim: {
                        v.phase += v.baseFreq * dt;
                        s = std::tanh(std::sin(twoPi * v.phase) * 2.2f) * env * 0.55f;
                        break;
                    }
                    case Kind::CustomSample:
                        break;
                }

                outL[i] += s * gainL;
                outR[i] += s * gainR;
                v.timeSec += dt;
            }
        }
    }

private:
    enum class Kind { Kick, Snare, Clap, ClosedHat, OpenHat, Cymbal, Tom, Rim, CustomSample };

    struct DrumVoice {
        bool active = false;
        int sourcePitch = 36;
        Kind kind = Kind::Kick;
        float velocity = 1.0f;
        float timeSec = 0.0f;
        float baseFreq = 60.0f;
        float startFreq = 160.0f;
        float decayRate = 10.0f;
        float phase = 0.0f;
        float pan = 0.0f;
        float hpState = 0.0f;
        float prevNoise = 0.0f;
        // Custom sample playback state
        std::shared_ptr<DrumPadSampleData> sampleData;
        double samplePos = 0.0;
        double sampleInc = 1.0;
        bool choking = false;
        float chokeEnv = 1.0f;
    };

    float nextNoise() {
        rngState_ ^= rngState_ << 13;
        rngState_ ^= rngState_ >> 17;
        rngState_ ^= rngState_ << 5;
        return (static_cast<float>(rngState_ & 0xFFFF) / 32768.0f) - 1.0f;
    }

    double sampleRate_ = 48000.0;
    uint32_t rngState_ = 0x9E3779B9u;
    std::array<DrumVoice, kMaxVoices> voices_{};
    std::array<DrumPadConfig, 128> padConfigs_{};
    std::array<bool, 128> padHasConfig_{};
    std::array<std::shared_ptr<DrumPadSampleData>, 128> padSamples_{};
};

} // namespace felix
