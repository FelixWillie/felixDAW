#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>
#include "dsp/DrumSampler.h"

namespace felix {

struct SamplerParams {
    std::string samplePath;
    std::string sampleName;
    int rootPitch = 60;         // MIDI C4 = 60
    float startNorm = 0.0f;     // 0.0 .. 0.9
    float endNorm = 1.0f;       // 0.1 .. 1.0
    float cutoffHz = 12000.0f;
    float resonance = 0.12f;
    float attackSec = 0.008f;
    float decaySec = 0.25f;
    float sustain = 0.85f;
    float releaseSec = 0.30f;
    float gainDb = 0.0f;
    bool loopSample = false;
};

// 16-Voice Polyphonic Chromatic Melodic Sampler (Ableton Simpler / Logic Quick Sampler style)
class MelodicSampler {
public:
    static constexpr int kMaxVoices = 16;

    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() {
        for (auto& v : voices_) v = Voice{};
        sustainPedal_ = false;
        modWheel_ = 0.0f;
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

    void setParams(const SamplerParams& p, std::shared_ptr<DrumPadSampleData> sample) {
        params_ = p;
        if (sample) sample_ = std::move(sample);
    }

    void clearSample() {
        sample_.reset();
        reset();
    }

    void noteOn(int pitch, float velocity) {
        if (!sample_ || sample_->buffer.getNumSamples() < 4) return;
        if (pitch < 0 || pitch > 127) return;

        Voice* target = nullptr;
        for (auto& v : voices_) {
            if (!v.active) {
                target = &v;
                break;
            }
        }
        if (!target) {
            target = &voices_[0];
            for (auto& v : voices_) {
                if (v.age > target->age) target = &v;
            }
        }

        const int totalLen = sample_->buffer.getNumSamples();
        const float sN = std::clamp(params_.startNorm, 0.0f, 0.92f);
        const float eN = std::clamp(params_.endNorm, sN + 0.05f, 1.0f);

        target->active = true;
        target->sustained = false;
        target->pitch = pitch;
        target->velocity = std::clamp(velocity, 0.05f, 1.0f);
        target->startPos = static_cast<double>(sN) * static_cast<double>(totalLen - 2);
        target->endPos = static_cast<double>(eN) * static_cast<double>(totalLen - 2);
        target->pos = target->startPos;
        const double srRatio = sample_->sampleRate / sampleRate_;
        const double pitchRatio = std::pow(2.0, static_cast<double>(pitch - params_.rootPitch) / 12.0);
        target->inc = std::clamp(srRatio * pitchRatio, 0.0625, 8.0);
        target->envStage = EnvStage::Attack;
        target->envLevel = 0.0f;
        target->age = 0;
        target->ic1L = target->ic2L = target->ic1R = target->ic2R = 0.0f;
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

    void renderBlock(float* outL, float* outR, int numSamples) {
        if (!sample_ || sample_->buffer.getNumSamples() < 4) return;

        const float sr = static_cast<float>(sampleRate_);
        const float gain = std::pow(10.0f, params_.gainDb / 20.0f) * 0.72f;
        const float attackInc = 1.0f / std::max(1.0f, params_.attackSec * sr);
        const float sustainLvl = std::clamp(params_.sustain, 0.0f, 1.0f);
        const float decayDec = (1.0f - sustainLvl) / std::max(1.0f, params_.decaySec * sr);
        const float releaseDec = 1.0f / std::max(1.0f, params_.releaseSec * sr);

        const float cutoff = std::clamp(params_.cutoffHz * (1.0f + modWheel_ * 1.5f), 80.0f, std::min(18000.0f, sr * 0.44f));
        const float k = 2.0f - 1.85f * std::clamp(params_.resonance, 0.0f, 0.9f);
        const float g = std::tan(3.14159265f * cutoff / sr);
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;

        const int len = sample_->buffer.getNumSamples();
        const float* sL = sample_->buffer.getReadPointer(0);
        const float* sR = sample_->buffer.getNumChannels() > 1 ? sample_->buffer.getReadPointer(1) : sL;

        for (auto& v : voices_) {
            if (!v.active) continue;

            for (int i = 0; i < numSamples; ++i) {
                ++v.age;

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
                        if (v.envLevel <= 0.0002f) {
                            v.active = false;
                        }
                        break;
                }
                if (!v.active) break;

                if (v.pos >= v.endPos) {
                    if (params_.loopSample && v.endPos > v.startPos + 16.0) {
                        v.pos = v.startPos + std::fmod(v.pos - v.startPos, v.endPos - v.startPos);
                    } else {
                        v.active = false;
                        break;
                    }
                }

                const int idx = static_cast<int>(v.pos);
                if (idx < 0 || idx + 1 >= len) {
                    v.active = false;
                    break;
                }
                const float frac = static_cast<float>(v.pos - idx);
                const float rawL = sL[idx] + frac * (sL[idx + 1] - sL[idx]);
                const float rawR = sR[idx] + frac * (sR[idx + 1] - sR[idx]);
                v.pos += v.inc;

                // Dual-channel SVF lowpass filter
                const float v3L = rawL - v.ic2L;
                const float v1L = a1 * v.ic1L + a2 * v3L;
                const float v2L = v.ic2L + a2 * v.ic1L + a3 * v3L;
                v.ic1L = 2.0f * v1L - v.ic1L;
                v.ic2L = 2.0f * v2L - v.ic2L;

                const float v3R = rawR - v.ic2R;
                const float v1R = a1 * v.ic1R + a2 * v3R;
                const float v2R = v.ic2R + a2 * v.ic1R + a3 * v3R;
                v.ic1R = 2.0f * v1R - v.ic1R;
                v.ic2R = 2.0f * v2R - v.ic2R;

                const float amp = v.envLevel * v.velocity * gain;
                outL[i] += v2L * amp;
                outR[i] += v2R * amp;
            }
        }
    }

private:
    enum class EnvStage { Attack, Decay, Sustain, Release };

    struct Voice {
        bool active = false;
        bool sustained = false;
        int pitch = 60;
        float velocity = 0.85f;
        double pos = 0.0;
        double startPos = 0.0;
        double endPos = 0.0;
        double inc = 1.0;
        float envLevel = 0.0f;
        EnvStage envStage = EnvStage::Release;
        uint64_t age = 0;
        float ic1L = 0.0f, ic2L = 0.0f;
        float ic1R = 0.0f, ic2R = 0.0f;
    };

    double sampleRate_ = 48000.0;
    SamplerParams params_;
    std::shared_ptr<DrumPadSampleData> sample_;
    std::array<Voice, kMaxVoices> voices_{};
    bool sustainPedal_ = false;
    float modWheel_ = 0.0f;
};

} // namespace felix
