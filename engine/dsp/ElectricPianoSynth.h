#pragma once

#include <array>
#include <string>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace felix {

struct ElectricPianoParams {
    std::string preset = "rhodes"; // "rhodes" | "wurlitzer" | "fm_bell" | "organ"
    float brightness = 0.55f;      // 0.0 .. 1.0 (harmonic / FM index brightness)
    float tineAmount = 0.45f;      // 0.0 .. 1.0 (bell/attack transient clarity)
    float tremoloDepth = 0.28f;    // 0.0 .. 1.0 (classic stereo Rhodes autopan / rotary)
    float tremoloRateHz = 4.2f;    // 0.5 .. 9.0 Hz
    float releaseSec = 0.35f;      // 0.04 .. 2.5 s
    float gainDb = -2.0f;          // -24 .. +12 dB
};

// 16-Voice Polyphonic FM Electric Piano (Rhodes/Wurlitzer/DX Bell) & Tonewheel Organ Engine
// Real-time zero-allocation DSP with Sustain Pedal (CC64) and Mod Wheel (CC1) support!
class ElectricPianoSynth {
public:
    static constexpr int kMaxVoices = 16;

    ElectricPianoSynth() { reset(); }

    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() {
        for (auto& v : voices_) v = Voice{};
        sustainPedal_ = false;
        modWheel_ = 0.0f;
        tremPhase_ = 0.0;
    }

    void setParams(const ElectricPianoParams& p) {
        params_ = p;
    }

    void setSustainPedal(bool down) {
        sustainPedal_ = down;
        if (!down) {
            for (auto& v : voices_) {
                if (v.active && v.sustained) {
                    v.sustained = false;
                    v.releasing = true;
                }
            }
        }
    }

    void setModWheel(float norm01) {
        modWheel_ = std::clamp(norm01, 0.0f, 1.0f);
    }

    void noteOn(int pitch, float velocity) {
        if (pitch < 0 || pitch > 127) return;
        const float vel = std::clamp(velocity, 0.02f, 1.0f);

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
        target->releasing = false;
        target->sustained = false;
        target->pitch = pitch;
        target->velocity = vel;
        target->freqHz = 440.0 * std::pow(2.0, (static_cast<double>(pitch) - 69.0) / 12.0);
        target->carPhase = 0.0;
        target->modPhase = 0.0;
        target->tinePhase = 0.0;
        target->ampEnv = 0.0f;
        target->tineEnv = 1.0f;
        target->attacking = true;
        target->age = 0;
    }

    void noteOff(int pitch) {
        for (auto& v : voices_) {
            if (v.active && v.pitch == pitch && !v.releasing) {
                if (sustainPedal_) {
                    v.sustained = true;
                } else {
                    v.releasing = true;
                }
            }
        }
    }

    void allNotesOff() {
        sustainPedal_ = false;
        for (auto& v : voices_) {
            if (v.active) {
                v.sustained = false;
                v.releasing = true;
            }
        }
    }

    void renderBlock(float* outL, float* outR, int numSamples) {
        if (numSamples <= 0) return;

        constexpr double twoPi = 6.283185307179586;
        const double invSr = 1.0 / sampleRate_;
        const float masterGain = std::pow(10.0f, params_.gainDb / 20.0f) * 0.30f;
        const float bright = std::clamp(params_.brightness + modWheel_ * 0.35f, 0.05f, 1.25f);
        const float tineAmt = std::clamp(params_.tineAmount, 0.0f, 1.0f);
        const float tremDepth = std::clamp(params_.tremoloDepth + modWheel_ * 0.35f, 0.0f, 0.95f);
        const double tremInc = std::clamp(static_cast<double>(params_.tremoloRateHz), 0.3, 12.0) * invSr;

        const bool isOrgan = (params_.preset == "organ");
        const bool isBell = (params_.preset == "fm_bell");
        const bool isWurli = (params_.preset == "wurlitzer");

        const float atkInc = static_cast<float>(invSr / (isOrgan ? 0.005 : 0.003));
        const float bodyDecayCoeff = std::exp(static_cast<float>(-invSr / (isOrgan ? 999.0 : (isBell ? 1.85 : 2.9))));
        const float tineDecayCoeff = std::exp(static_cast<float>(-invSr / (isBell ? 0.55 : 0.14)));
        const float relCoeff = std::exp(static_cast<float>(-invSr / std::clamp(static_cast<double>(params_.releaseSec), 0.025, 3.0)));

        for (int s = 0; s < numSamples; ++s) {
            const float tremLfo = static_cast<float>(std::sin(twoPi * tremPhase_));
            tremPhase_ += tremInc;
            if (tremPhase_ >= 1.0) tremPhase_ -= 1.0;

            // Classic Stereo Rhodes suitcase autopan / rotary shimmer
            const float panL = 1.0f - tremDepth * (0.5f * (1.0f + tremLfo)) * 0.55f;
            const float panR = 1.0f - tremDepth * (0.5f * (1.0f - tremLfo)) * 0.55f;

            float sum = 0.0f;

            for (auto& v : voices_) {
                if (!v.active) continue;
                ++v.age;

                if (v.attacking) {
                    v.ampEnv += atkInc;
                    if (v.ampEnv >= 1.0f) {
                        v.ampEnv = 1.0f;
                        v.attacking = false;
                    }
                } else if (v.releasing) {
                    v.ampEnv *= relCoeff;
                    if (v.ampEnv < 0.0004f) {
                        v.active = false;
                        continue;
                    }
                } else if (!isOrgan) {
                    v.ampEnv *= bodyDecayCoeff;
                    if (v.ampEnv < 0.0004f) {
                        v.active = false;
                        continue;
                    }
                }

                v.tineEnv *= tineDecayCoeff;

                const double phInc = v.freqHz * invSr;
                v.carPhase += phInc;
                if (v.carPhase >= 1.0) v.carPhase -= 1.0;

                float sample = 0.0f;

                if (isOrgan) {
                    // Tonewheel Drawbar Organ (16' sub + 8' fund + 5-1/3' 3rd + 4' oct + 2' shimmer)
                    const double p = twoPi * v.carPhase;
                    const float d16 = 0.32f * static_cast<float>(std::sin(0.5 * p));
                    const float d8  = 0.55f * static_cast<float>(std::sin(p));
                    const float d5  = 0.25f * bright * static_cast<float>(std::sin(1.5 * p));
                    const float d4  = 0.34f * bright * static_cast<float>(std::sin(2.0 * p));
                    const float d2  = 0.22f * bright * static_cast<float>(std::sin(4.0 * p));
                    const float keyClick = tineAmt * v.tineEnv * 0.25f * static_cast<float>(std::sin(6.0 * p));
                    sample = std::tanh((d16 + d8 + d5 + d4 + d2 + keyClick) * 0.85f);
                } else if (isBell) {
                    // DX7 Crystal FM Electric Bell (Carrier + 3.5:1 & 1:1 modulators)
                    v.modPhase += phInc * 3.5;
                    if (v.modPhase >= 1.0) v.modPhase -= 1.0;
                    v.tinePhase += phInc * 7.0;
                    if (v.tinePhase >= 1.0) v.tinePhase -= 1.0;

                    const double fmIdx = (0.45 + 2.4 * bright * v.velocity) * (0.25 + 0.75 * v.tineEnv);
                    const double mod = fmIdx * std::sin(twoPi * v.modPhase);
                    const double bell = 0.38 * tineAmt * v.tineEnv * std::sin(twoPi * v.tinePhase);
                    sample = static_cast<float>(std::sin(twoPi * v.carPhase + mod) + bell);
                } else if (isWurli) {
                    // Wurlitzer 200A Vintage Reed (warm barky 2:1 & 3:1 FM + soft tube grit)
                    v.modPhase += phInc * 2.0;
                    if (v.modPhase >= 1.0) v.modPhase -= 1.0;
                    v.tinePhase += phInc * 3.0;
                    if (v.tinePhase >= 1.0) v.tinePhase -= 1.0;

                    const double bark = (0.35 + 1.55 * bright * v.velocity) * (0.2 + 0.8 * v.tineEnv);
                    const double sig = std::sin(twoPi * v.carPhase + bark * std::sin(twoPi * v.modPhase))
                                     + 0.24 * tineAmt * v.tineEnv * std::sin(twoPi * v.tinePhase);
                    sample = std::tanh(static_cast<float>(sig) * (1.1f + 0.7f * v.velocity));
                } else {
                    // Warm Fender Rhodes Suitcase EP (smooth fundamental + glassy 14:1 tine attack!)
                    v.modPhase += phInc * 1.0;
                    if (v.modPhase >= 1.0) v.modPhase -= 1.0;
                    v.tinePhase += phInc * 14.0;
                    if (v.tinePhase >= 1.0) v.tinePhase -= 1.0;

                    const double bodyMod = (0.18 + 0.95 * bright * v.velocity) * (0.25 + 0.75 * v.ampEnv);
                    const double body = std::sin(twoPi * v.carPhase + bodyMod * std::sin(twoPi * v.modPhase));
                    const double tine = 0.30 * tineAmt * v.velocity * v.tineEnv * std::sin(twoPi * v.tinePhase);
                    sample = std::tanh(static_cast<float>(body + tine) * 1.05f);
                }

                // Velocity-scaled expressive dynamics (soft play = mellow, hard play = rich & loud)
                const float velGain = 0.22f + 0.78f * v.velocity;
                sum += sample * v.ampEnv * velGain;
            }

            outL[s] += sum * masterGain * panL;
            outR[s] += sum * masterGain * panR;
        }
    }

private:
    struct Voice {
        bool active = false;
        bool attacking = false;
        bool releasing = false;
        bool sustained = false;
        int pitch = 60;
        float velocity = 0.8f;
        double freqHz = 261.63;
        double carPhase = 0.0;
        double modPhase = 0.0;
        double tinePhase = 0.0;
        float ampEnv = 0.0f;
        float tineEnv = 0.0f;
        uint64_t age = 0;
    };

    double sampleRate_ = 48000.0;
    ElectricPianoParams params_;
    std::array<Voice, kMaxVoices> voices_{};
    bool sustainPedal_ = false;
    float modWheel_ = 0.0f;
    double tremPhase_ = 0.0;
};

} // namespace felix
