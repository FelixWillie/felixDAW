#pragma once

#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>
#include "dsp/ParametricEQ.h"
#include "dsp/VocalPitchCorrector.h"
#include "dsp/CreativeFX.h"

namespace felix {

struct ChannelStripParams {
    CreativeFxParams creative;             // v0.9 Noise Gate, De-Esser, Tape Saturation, Stereo Chorus!
    PitchCorrectionParams pitchCorrection; // v0.8 Built-in Real-Time Vocal Auto-Tune DSP!
    bool eqEnabled = true;
    float eqLowDb = 0.0f;
    float eqMidDb = 0.0f;
    float eqHighDb = 0.0f;
    ParametricEqParams paramEq; // v0.7 5-Band Visual Parametric EQ!

    bool compEnabled = false;
    float compThresholdDb = -16.0f;
    float compRatio = 3.5f;
    std::string compSidechainTrackId; // Empty = Self compression; Track ID = Sidechain ducking!

    bool delayEnabled = false;
    float delayTimeBeats = 0.5f;
    float delayFeedback = 0.35f;
    float delayMix = 0.22f;

    bool reverbEnabled = false;
    float reverbRoomSize = 0.55f;
    float reverbDamping = 0.45f;
    float reverbMix = 0.20f;
};

class ChannelStripFX {
public:
    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        const size_t maxDelaySamples = static_cast<size_t>(sampleRate_ * 4.0) + 16;
        delayBufL_.assign(maxDelaySamples, 0.0f);
        delayBufR_.assign(maxDelaySamples, 0.0f);
        delayWritePos_ = 0;

        reverb_.setSampleRate(sampleRate_);
        reverb_.reset();
        compEnv_ = 0.0f;
        creativeFx_.prepare(sampleRate_);
        pitchCorrector_.prepare(sampleRate_);
        paramEq_.prepare(sampleRate_);
        updateEqCoefficients(true);
    }

    void reset() {
        std::fill(delayBufL_.begin(), delayBufL_.end(), 0.0f);
        std::fill(delayBufR_.begin(), delayBufR_.end(), 0.0f);
        lowL_.reset(); lowR_.reset();
        midL_.reset(); midR_.reset();
        highL_.reset(); highR_.reset();
        creativeFx_.reset();
        pitchCorrector_.reset();
        paramEq_.reset();
        reverb_.reset();
        compEnv_ = 0.0f;
    }

    void setParams(const ChannelStripParams& p) {
        const bool eqChanged = (p.eqLowDb != params_.eqLowDb
                             || p.eqMidDb != params_.eqMidDb
                             || p.eqHighDb != params_.eqHighDb);
        params_ = p;
        creativeFx_.setParams(p.creative);
        pitchCorrector_.setParams(p.pitchCorrection);
        paramEq_.setParams(p.paramEq);
        if (eqChanged) {
            updateEqCoefficients(false);
        }

        juce::Reverb::Parameters rp;
        rp.roomSize = std::clamp(p.reverbRoomSize, 0.0f, 1.0f);
        rp.damping = std::clamp(p.reverbDamping, 0.0f, 1.0f);
        rp.wetLevel = std::clamp(p.reverbMix, 0.0f, 1.0f);
        rp.dryLevel = 1.0f - rp.wetLevel * 0.5f;
        rp.width = 1.0f;
        rp.freezeMode = 0.0f;
        reverb_.setParameters(rp);
    }

    void processBlock(float* left,
                      float* right,
                      int numSamples,
                      double bpm,
                      const float* sidechainL = nullptr,
                      const float* sidechainR = nullptr) {
        // 0.0 Studio Noise Gate (clean mic bleed/hum before pitch & dynamics!)
        creativeFx_.processGate(left, right, numSamples);

        // 0.1 Real-Time Vocal Pitch Correction (first tuned stage!)
        pitchCorrector_.processBlock(left, right, numSamples);

        // 0.2 Split-Band Vocal De-Esser (tame harsh 4-10kHz sibilance!)
        creativeFx_.processDeEsser(left, right, numSamples);

        // 1. 3-Band Quick EQ + 5-Band Visual Parametric EQ
        if (params_.eqEnabled) {
            for (int i = 0; i < numSamples; ++i) {
                float l = left[i];
                float r = right[i];
                l = highL_.process(midL_.process(lowL_.process(l)));
                r = highR_.process(midR_.process(lowR_.process(r)));
                left[i] = l;
                right[i] = r;
            }
        }
        paramEq_.processBlock(left, right, numSamples);

        // 1.5 Analog Tape / Tube Saturation (post-EQ warmth before compressor!)
        creativeFx_.processSaturation(left, right, numSamples);

        // 2. Stereo Compressor (supports True External Sidechain Keying!)
        if (params_.compEnabled) {
            const bool externalSc = (sidechainL != nullptr && sidechainR != nullptr);
            const float threshLin = std::pow(10.0f, params_.compThresholdDb / 20.0f);
            const float ratio = std::max(1.0f, params_.compRatio);
            const float atk = std::exp(-1.0f / ((externalSc ? 0.003f : 0.008f) * static_cast<float>(sampleRate_)));
            const float rel = std::exp(-1.0f / ((externalSc ? 0.140f : 0.110f) * static_cast<float>(sampleRate_)));
            // No auto makeup gain during external sidechain so pumping ducks cleanly!
            const float makeup = externalSc
                ? 1.0f
                : std::pow(10.0f, std::clamp(-params_.compThresholdDb * 0.25f, 0.0f, 6.0f) / 20.0f);

            for (int i = 0; i < numSamples; ++i) {
                const float keyL = externalSc ? sidechainL[i] : left[i];
                const float keyR = externalSc ? sidechainR[i] : right[i];
                const float peak = std::max(std::fabs(keyL), std::fabs(keyR));
                if (peak > compEnv_)
                    compEnv_ = atk * compEnv_ + (1.0f - atk) * peak;
                else
                    compEnv_ = rel * compEnv_ + (1.0f - rel) * peak;

                float gain = 1.0f;
                if (compEnv_ > threshLin && compEnv_ > 1e-6f) {
                    const float overDb = 20.0f * std::log10(compEnv_ / threshLin);
                    const float reducedDb = overDb * (1.0f - 1.0f / ratio);
                    gain = std::pow(10.0f, -reducedDb / 20.0f);
                }
                left[i] *= gain * makeup;
                right[i] *= gain * makeup;
            }
        }

        // 2.5 Stereo Analog Chorus / Flanger (post-comp lush widening before delay/reverb!)
        creativeFx_.processChorus(left, right, numSamples);

        // 3. Tempo-synced Stereo Delay
        if (params_.delayEnabled && !delayBufL_.empty()) {
            const double secPerBeat = 60.0 / std::max(20.0, bpm);
            const size_t maxLen = delayBufL_.size();
            const size_t delaySamplesL = std::clamp(
                static_cast<size_t>(params_.delayTimeBeats * secPerBeat * sampleRate_),
                static_cast<size_t>(64), maxLen - 2);
            const size_t delaySamplesR = std::clamp(
                static_cast<size_t>(params_.delayTimeBeats * 0.75 * secPerBeat * sampleRate_),
                static_cast<size_t>(64), maxLen - 2);

            const float fb = std::clamp(params_.delayFeedback, 0.0f, 0.88f);
            const float mix = std::clamp(params_.delayMix, 0.0f, 1.0f);

            for (int i = 0; i < numSamples; ++i) {
                const size_t readL = (delayWritePos_ + maxLen - delaySamplesL) % maxLen;
                const size_t readR = (delayWritePos_ + maxLen - delaySamplesR) % maxLen;

                const float dL = delayBufL_[readL];
                const float dR = delayBufR_[readR];

                const float inL = left[i];
                const float inR = right[i];

                // Gentle cross-feed stereo ping-pong
                delayBufL_[delayWritePos_] = inL + dR * fb;
                delayBufR_[delayWritePos_] = inR + dL * fb;
                delayWritePos_ = (delayWritePos_ + 1) % maxLen;

                left[i] = inL * (1.0f - mix * 0.4f) + dL * mix;
                right[i] = inR * (1.0f - mix * 0.4f) + dR * mix;
            }
        }

        // 4. Algorithmic Stereo Reverb
        if (params_.reverbEnabled) {
            reverb_.processStereo(left, right, numSamples);
        }
    }

private:
    struct Biquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() { z1 = z2 = 0.0f; }

        float process(float x) {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }

        void setLowShelf(double sr, double freq, double gainDb) {
            const double A = std::pow(10.0, gainDb / 40.0);
            const double w0 = 2.0 * 3.141592653589793 * freq / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);
            const double alpha = sn / 2.0 * std::sqrt(2.0);
            const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
            const double a0 = (A + 1.0) + (A - 1.0) * cs + twoSqrtAAlpha;
            b0 = static_cast<float>((A * ((A + 1.0) - (A - 1.0) * cs + twoSqrtAAlpha)) / a0);
            b1 = static_cast<float>((2.0 * A * ((A - 1.0) - (A + 1.0) * cs)) / a0);
            b2 = static_cast<float>((A * ((A + 1.0) - (A - 1.0) * cs - twoSqrtAAlpha)) / a0);
            a1 = static_cast<float>((-2.0 * ((A - 1.0) + (A + 1.0) * cs)) / a0);
            a2 = static_cast<float>(((A + 1.0) + (A - 1.0) * cs - twoSqrtAAlpha) / a0);
        }

        void setHighShelf(double sr, double freq, double gainDb) {
            const double A = std::pow(10.0, gainDb / 40.0);
            const double w0 = 2.0 * 3.141592653589793 * freq / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);
            const double alpha = sn / 2.0 * std::sqrt(2.0);
            const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
            const double a0 = (A + 1.0) - (A - 1.0) * cs + twoSqrtAAlpha;
            b0 = static_cast<float>((A * ((A + 1.0) + (A - 1.0) * cs + twoSqrtAAlpha)) / a0);
            b1 = static_cast<float>((-2.0 * A * ((A - 1.0) + (A + 1.0) * cs)) / a0);
            b2 = static_cast<float>((A * ((A + 1.0) + (A - 1.0) * cs - twoSqrtAAlpha)) / a0);
            a1 = static_cast<float>((2.0 * ((A - 1.0) - (A + 1.0) * cs)) / a0);
            a2 = static_cast<float>(((A + 1.0) - (A - 1.0) * cs - twoSqrtAAlpha) / a0);
        }

        void setPeaking(double sr, double freq, double q, double gainDb) {
            const double A = std::pow(10.0, gainDb / 40.0);
            const double w0 = 2.0 * 3.141592653589793 * freq / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);
            const double alpha = sn / (2.0 * q);
            const double a0 = 1.0 + alpha / A;
            b0 = static_cast<float>((1.0 + alpha * A) / a0);
            b1 = static_cast<float>((-2.0 * cs) / a0);
            b2 = static_cast<float>((1.0 - alpha * A) / a0);
            a1 = static_cast<float>((-2.0 * cs) / a0);
            a2 = static_cast<float>((1.0 - alpha / A) / a0);
        }
    };

    void updateEqCoefficients(bool resetState) {
        lowL_.setLowShelf(sampleRate_, 120.0, params_.eqLowDb);
        lowR_.setLowShelf(sampleRate_, 120.0, params_.eqLowDb);
        midL_.setPeaking(sampleRate_, 1200.0, 1.0, params_.eqMidDb);
        midR_.setPeaking(sampleRate_, 1200.0, 1.0, params_.eqMidDb);
        highL_.setHighShelf(sampleRate_, 6000.0, params_.eqHighDb);
        highR_.setHighShelf(sampleRate_, 6000.0, params_.eqHighDb);
        if (resetState) {
            lowL_.reset(); lowR_.reset();
            midL_.reset(); midR_.reset();
            highL_.reset(); highR_.reset();
        }
    }

    double sampleRate_ = 48000.0;
    ChannelStripParams params_;
    CreativeFX creativeFx_;
    VocalPitchCorrector pitchCorrector_;
    ParametricEQ paramEq_;
    Biquad lowL_, lowR_, midL_, midR_, highL_, highR_;
    float compEnv_ = 0.0f;
    std::vector<float> delayBufL_, delayBufR_;
    size_t delayWritePos_ = 0;
    juce::Reverb reverb_;
};

} // namespace felix
