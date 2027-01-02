#pragma once

#include <array>
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace felix {

enum class SynthWaveform : int {
    Saw = 0,
    Square = 1,
    Triangle = 2,
    Sine = 3
};

struct SynthParams {
    SynthWaveform waveform = SynthWaveform::Saw;
    float cutoffHz = 3200.0f;
    float resonance = 0.25f;
    float attackSec = 0.012f;
    float decaySec = 0.18f;
    float sustain = 0.65f;
    float releaseSec = 0.25f;
    float detuneCents = 6.0f;
    float gainDb = -4.0f;
};

class PolySynth {
public:
    static constexpr int kMaxVoices = 16;

    PolySynth() {
        reset();
    }

    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() {
        for (auto& v : voices_) {
            v = Voice{};
        }
        sustainPedal_ = false;
        modWheel_ = 0.0f;
    }

    void setParams(const SynthParams& p) {
        params_ = p;
    }

    void setSustainPedal(bool down) {
        sustainPedal_ = down;
        if (!down) {
            for (auto& v : voices_) {
                if (v.active && v.sustained) {
                    v.sustained = false;
                    v.envStage = EnvStage::Release;
                }
            }
        }
    }

    void setModWheel(float norm01) {
        modWheel_ = std::clamp(norm01, 0.0f, 1.0f);
    }

    void noteOn(int pitch, float velocity) {
        if (pitch < 0 || pitch > 127) return;
        const float vel = std::clamp(velocity, 0.01f, 1.0f);

        // Reuse voice with same pitch if active, otherwise free or oldest voice
        Voice* target = nullptr;
        for (auto& v : voices_) {
            if (v.active && v.pitch == pitch) {
                target = &v;
                break;
            }
        }
        if (!target) {
            for (auto& v : voices_) {
                if (!v.active) {
                    target = &v;
                    break;
                }
            }
        }
        if (!target) {
            target = &voices_[0];
            for (auto& v : voices_) {
                if (v.age > target->age) target = &v;
            }
        }

        target->active = true;
        target->sustained = false;
        target->pitch = pitch;
        target->velocity = vel;
        target->freqHz = 440.0f * std::pow(2.0f, (static_cast<float>(pitch) - 69.0f) / 12.0f);
        target->phase1 = 0.0f;
        target->phase2 = 0.25f;
        target->envStage = EnvStage::Attack;
        target->age = 0;
        // Keep subtle continuity in envLevel to avoid clicks on retrigger
        target->ic1eq = 0.0f;
        target->ic2eq = 0.0f;
    }

    void noteOff(int pitch) {
        for (auto& v : voices_) {
            if (v.active && v.pitch == pitch && v.envStage != EnvStage::Release) {
                if (sustainPedal_) {
                    v.sustained = true;
                } else {
                    v.envStage = EnvStage::Release;
                }
            }
        }
    }

    void allNotesOff() {
        sustainPedal_ = false;
        for (auto& v : voices_) {
            if (v.active) {
                v.sustained = false;
                v.envStage = EnvStage::Release;
            }
        }
    }

    void panic() {
        reset();
    }

    void renderBlock(float* outL, float* outR, int numSamples) {
        const float sr = static_cast<float>(sampleRate_);
        const float masterGain = std::pow(10.0f, params_.gainDb / 20.0f) * 0.28f;
        const float detuneRatio = std::pow(2.0f, params_.detuneCents / 1200.0f);
        const float invDetuneRatio = 1.0f / detuneRatio;

        const float attackInc = 1.0f / std::max(1.0f, params_.attackSec * sr);
        const float decayDec = (1.0f - std::clamp(params_.sustain, 0.0f, 1.0f)) / std::max(1.0f, params_.decaySec * sr);
        const float releaseDec = 1.0f / std::max(1.0f, params_.releaseSec * sr);
        const float sustainLvl = std::clamp(params_.sustain, 0.0f, 1.0f);
        const float modBoost = 1.0f + modWheel_ * 2.2f;
        const float baseCutoff = std::clamp(params_.cutoffHz * modBoost, 60.0f, std::min(18000.0f, sr * 0.44f));
        const float res = std::clamp(params_.resonance, 0.0f, 0.92f);
        const float k = 2.0f - 1.92f * res; // SVF damping

        for (auto& v : voices_) {
            if (!v.active) continue;

            const float dt1 = (v.freqHz * detuneRatio) / sr;
            const float dt2 = (v.freqHz * invDetuneRatio) / sr;

            for (int i = 0; i < numSamples; ++i) {
                ++v.age;

                // ADSR envelope
                switch (v.envStage) {
                    case EnvStage::Attack:
                        v.envLevel += attackInc;
                        if (v.envLevel >= 1.0f) {
                            v.envLevel = 1.0f;
                            v.envStage = EnvStage::Decay;
                        }
                        break;
                    case EnvStage::Decay:
                        v.envLevel -= decayDec;
                        if (v.envLevel <= sustainLvl) {
                            v.envLevel = sustainLvl;
                            v.envStage = EnvStage::Sustain;
                        }
                        break;
                    case EnvStage::Sustain:
                        v.envLevel = sustainLvl;
                        break;
                    case EnvStage::Release:
                        v.envLevel -= releaseDec;
                        if (v.envLevel <= 0.0001f) {
                            v.envLevel = 0.0f;
                            v.active = false;
                        }
                        break;
                }

                if (!v.active) break;

                // Dual oscillators with slight stereo spread
                const float osc1 = sampleOsc(v.phase1, dt1, params_.waveform);
                const float osc2 = sampleOsc(v.phase2, dt2, params_.waveform);

                v.phase1 += dt1;
                if (v.phase1 >= 1.0f) v.phase1 -= 1.0f;
                v.phase2 += dt2;
                if (v.phase2 >= 1.0f) v.phase2 -= 1.0f;

                const float rawL = 0.65f * osc1 + 0.35f * osc2;
                const float rawR = 0.35f * osc1 + 0.65f * osc2;
                const float monoIn = 0.5f * (rawL + rawR);

                // Cytomic / trapezoidal SVF lowpass modulated slightly by envelope
                const float modCutoff = std::clamp(baseCutoff * (0.45f + 0.75f * v.envLevel), 60.0f, sr * 0.44f);
                const float g = std::tan(3.14159265f * modCutoff / sr);
                const float a1 = 1.0f / (1.0f + g * (g + k));
                const float a2 = g * a1;
                const float a3 = g * a2;

                const float v3 = monoIn - v.ic2eq;
                const float v1 = a1 * v.ic1eq + a2 * v3;
                const float v2 = v.ic2eq + a2 * v.ic1eq + a3 * v3;
                v.ic1eq = 2.0f * v1 - v.ic1eq;
                v.ic2eq = 2.0f * v2 - v.ic2eq;

                // Preserve subtle stereo shimmer
                const float stereoDiff = (rawL - rawR) * 0.25f;
                const float amp = v.envLevel * v.velocity * masterGain;

                outL[i] += (v2 + stereoDiff) * amp;
                outR[i] += (v2 - stereoDiff) * amp;
            }
        }
    }

private:
    enum class EnvStage { Attack, Decay, Sustain, Release };

    struct Voice {
        bool active = false;
        bool sustained = false;
        int pitch = 60;
        float freqHz = 261.63f;
        float velocity = 0.8f;
        float phase1 = 0.0f;
        float phase2 = 0.0f;
        float envLevel = 0.0f;
        EnvStage envStage = EnvStage::Release;
        uint64_t age = 0;
        float ic1eq = 0.0f;
        float ic2eq = 0.0f;
    };

    static float polyBlep(float t, float dt) {
        if (dt <= 0.0f) return 0.0f;
        if (t < dt) {
            t /= dt;
            return t + t - t * t - 1.0f;
        }
        if (t > 1.0f - dt) {
            t = (t - 1.0f) / dt;
            return t * t + t + t + 1.0f;
        }
        return 0.0f;
    }

    static float sampleOsc(float phase, float dt, SynthWaveform wf) {
        switch (wf) {
            case SynthWaveform::Saw: {
                float val = 2.0f * phase - 1.0f;
                val -= polyBlep(phase, dt);
                return val;
            }
            case SynthWaveform::Square: {
                float val = (phase < 0.5f) ? 1.0f : -1.0f;
                val += polyBlep(phase, dt);
                val -= polyBlep(std::fmod(phase + 0.5f, 1.0f), dt);
                return val * 0.85f;
            }
            case SynthWaveform::Triangle: {
                return 1.0f - 4.0f * std::fabs(phase - 0.5f);
            }
            case SynthWaveform::Sine:
            default:
                return std::sin(6.283185307f * phase);
        }
    }

    double sampleRate_ = 48000.0;
    SynthParams params_;
    std::array<Voice, kMaxVoices> voices_{};
    bool sustainPedal_ = false;
    float modWheel_ = 0.0f;
};

} // namespace felix
