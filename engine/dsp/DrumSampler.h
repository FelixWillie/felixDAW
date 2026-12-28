#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace felix {

// Real-time zero-allocation 808/909-inspired Drum Rack
class DrumSampler {
public:
    static constexpr int kMaxVoices = 16;

    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() {
        for (auto& v : voices_) v = DrumVoice{};
    }

    void trigger(int pitch, float velocity) {
        const float vel = std::clamp(velocity, 0.05f, 1.0f);

        // Closed hat (42/44) chokes Open hat (46)
        if (pitch == 42 || pitch == 44) {
            for (auto& v : voices_) {
                if (v.active && v.kind == Kind::OpenHat) {
                    v.decayRate *= 12.0f;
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
        slot->velocity = vel;
        slot->timeSec = 0.0f;

        switch (pitch) {
            case 36: // Kick
                slot->kind = Kind::Kick;
                slot->baseFreq = 48.0f;
                slot->startFreq = 165.0f;
                slot->decayRate = 7.5f;
                slot->pan = 0.0f;
                break;
            case 37: // Rimshot
                slot->kind = Kind::Rim;
                slot->baseFreq = 420.0f;
                slot->decayRate = 48.0f;
                slot->pan = 0.1f;
                break;
            case 38: // Snare
            case 40:
                slot->kind = Kind::Snare;
                slot->baseFreq = 185.0f;
                slot->startFreq = 310.0f;
                slot->decayRate = 13.5f;
                slot->pan = 0.0f;
                break;
            case 39: // Clap
                slot->kind = Kind::Clap;
                slot->decayRate = 11.0f;
                slot->pan = -0.08f;
                break;
            case 41: // Low Tom
                slot->kind = Kind::Tom;
                slot->baseFreq = 85.0f;
                slot->startFreq = 140.0f;
                slot->decayRate = 8.0f;
                slot->pan = -0.35f;
                break;
            case 43: // Mid Tom
                slot->kind = Kind::Tom;
                slot->baseFreq = 115.0f;
                slot->startFreq = 185.0f;
                slot->decayRate = 9.0f;
                slot->pan = 0.05f;
                break;
            case 45: // Hi Tom
                slot->kind = Kind::Tom;
                slot->baseFreq = 155.0f;
                slot->startFreq = 240.0f;
                slot->decayRate = 10.0f;
                slot->pan = 0.35f;
                break;
            case 42: // Closed Hat
            case 44:
                slot->kind = Kind::ClosedHat;
                slot->decayRate = 42.0f;
                slot->pan = 0.18f;
                break;
            case 46: // Open Hat
                slot->kind = Kind::OpenHat;
                slot->decayRate = 5.5f;
                slot->pan = 0.22f;
                break;
            case 49: // Crash
            case 51: // Ride
                slot->kind = Kind::Cymbal;
                slot->decayRate = (pitch == 49) ? 2.4f : 4.2f;
                slot->pan = (pitch == 49) ? -0.25f : 0.28f;
                break;
            default: {
                // Map any other MIDI pitch to tuned percussive tom/blip
                slot->kind = Kind::Tom;
                slot->baseFreq = 440.0f * std::pow(2.0f, (static_cast<float>(pitch) - 69.0f) / 12.0f);
                slot->startFreq = slot->baseFreq * 1.45f;
                slot->decayRate = 12.0f;
                slot->pan = 0.0f;
                break;
            }
        }
    }

    void renderBlock(float* outL, float* outR, int numSamples) {
        const float dt = 1.0f / static_cast<float>(sampleRate_);
        constexpr float twoPi = 6.283185307f;

        for (auto& v : voices_) {
            if (!v.active) continue;

            const float gainL = std::sqrt(0.5f * (1.0f - v.pan)) * v.velocity;
            const float gainR = std::sqrt(0.5f * (1.0f + v.pan)) * v.velocity;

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
                        // Simple 1-pole highpass for crisp snare wires
                        v.hpState = 0.72f * (v.hpState + n - v.prevNoise);
                        v.prevNoise = n;
                        const float wires = v.hpState * env * 0.75f;
                        s = std::tanh((body + wires) * 1.15f) * 0.72f;
                        break;
                    }
                    case Kind::Clap: {
                        // 3 staggered micro-bursts + tail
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
                        // Metallic square shimmer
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
                }

                outL[i] += s * gainL;
                outR[i] += s * gainR;
                v.timeSec += dt;
            }
        }
    }

private:
    enum class Kind { Kick, Snare, Clap, ClosedHat, OpenHat, Cymbal, Tom, Rim };

    struct DrumVoice {
        bool active = false;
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
};

} // namespace felix
