#pragma once

#include <vector>
#include <cmath>
#include <algorithm>

namespace felix {

struct CreativeFxParams {
    // 1. Noise Gate (removes room hum / mic bleed before EQ & Comp!)
    bool gateEnabled = false;
    float gateThresholdDb = -40.0f; // -65 .. -6 dB
    float gateReleaseMs = 80.0f;    // 15 .. 400 ms

    // 2. Vocal De-Esser (dynamic high-frequency sibilance reducer @ 4k..10kHz)
    bool deEsserEnabled = false;
    float deEsserFreqHz = 6500.0f;      // 4000 .. 10000 Hz
    float deEsserThresholdDb = -18.0f;  // -36 .. 0 dB
    float deEsserAmount = 0.65f;        // 0.0 .. 1.0

    // 3. Analog Tape / Tube Saturation (warm harmonic drive + soft clipper)
    bool satEnabled = false;
    float satDrive = 0.35f; // 0.0 .. 1.0
    float satMix = 0.65f;   // 0.0 .. 1.0

    // 4. Stereo Analog Chorus / Flanger (quadrature L/R modulated delay)
    bool chorusEnabled = false;
    float chorusRateHz = 0.85f;  // 0.1 .. 5.0 Hz
    float chorusDepthMs = 4.5f;  // 0.5 .. 12.0 ms
    float chorusMix = 0.40f;     // 0.0 .. 0.85
};

// Real-time zero-allocation (in process*) Studio & Creative FX Suite
class CreativeFX {
public:
    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        const size_t chorusBufLen = static_cast<size_t>(sampleRate_ * 0.06) + 64; // 60 ms max delay
        chorusBufL_.assign(chorusBufLen, 0.0f);
        chorusBufR_.assign(chorusBufLen, 0.0f);
        chorusWritePos_ = 0;
        chorusPhase_ = 0.0;
        reset();
        updateDeEsserFilter();
    }

    void reset() {
        gateEnv_ = 0.0f;
        gateGain_ = 1.0f;
        deEsserEnv_ = 0.0f;
        deEsserLpL_ = 0.0f;
        deEsserLpR_ = 0.0f;
        deEsserBpL_.reset();
        deEsserBpR_.reset();
        std::fill(chorusBufL_.begin(), chorusBufL_.end(), 0.0f);
        std::fill(chorusBufR_.begin(), chorusBufR_.end(), 0.0f);
        chorusWritePos_ = 0;
        chorusPhase_ = 0.0;
    }

    void setParams(const CreativeFxParams& p) {
        const bool freqChanged = (std::fabs(p.deEsserFreqHz - params_.deEsserFreqHz) > 1.0f);
        params_ = p;
        if (freqChanged) {
            updateDeEsserFilter();
        }
    }

    // Stage A (Pre-Pitch/Pre-EQ): Noise Gate
    void processGate(float* left, float* right, int numSamples) {
        if (!params_.gateEnabled || numSamples <= 0) return;

        const float openThresh = std::pow(10.0f, std::clamp(params_.gateThresholdDb, -70.0f, -3.0f) / 20.0f);
        const float closeThresh = openThresh * 0.78f; // ~2.2 dB hysteresis prevents chatter
        const float atk = std::exp(-1.0f / (0.002f * static_cast<float>(sampleRate_)));
        const float rel = std::exp(-1.0f / (std::clamp(params_.gateReleaseMs, 10.0f, 500.0f) * 0.001f * static_cast<float>(sampleRate_)));
        const float gainAtk = std::exp(-1.0f / (0.0015f * static_cast<float>(sampleRate_)));
        const float gainRel = std::exp(-1.0f / (std::clamp(params_.gateReleaseMs, 10.0f, 500.0f) * 0.001f * static_cast<float>(sampleRate_)));

        for (int i = 0; i < numSamples; ++i) {
            const float pk = std::max(std::fabs(left[i]), std::fabs(right[i]));
            if (pk > gateEnv_)
                gateEnv_ = atk * gateEnv_ + (1.0f - atk) * pk;
            else
                gateEnv_ = rel * gateEnv_ + (1.0f - rel) * pk;

            float targetGain = gateGain_ > 0.5f
                ? (gateEnv_ >= closeThresh ? 1.0f : 0.005f)
                : (gateEnv_ >= openThresh ? 1.0f : 0.005f);

            if (targetGain > gateGain_)
                gateGain_ = gainAtk * gateGain_ + (1.0f - gainAtk) * targetGain;
            else
                gateGain_ = gainRel * gateGain_ + (1.0f - gainRel) * targetGain;

            left[i] *= gateGain_;
            right[i] *= gateGain_;
        }
    }

    // Stage B (Post-Pitch, Pre-EQ): Split-Band Vocal De-Esser
    void processDeEsser(float* left, float* right, int numSamples) {
        if (!params_.deEsserEnabled || numSamples <= 0) return;

        const float threshLin = std::pow(10.0f, std::clamp(params_.deEsserThresholdDb, -40.0f, 0.0f) / 20.0f);
        const float amount = std::clamp(params_.deEsserAmount, 0.0f, 1.0f);
        const float atk = std::exp(-1.0f / (0.001f * static_cast<float>(sampleRate_)));
        const float rel = std::exp(-1.0f / (0.045f * static_cast<float>(sampleRate_)));

        // Split signal at 0.55 * deEsserFreqHz using 1-pole LP/HP crossover (sum == exact original!)
        const float splitHz = std::clamp(params_.deEsserFreqHz * 0.55f, 1800.0f, 6000.0f);
        const float lpCoeff = std::exp(-2.0f * 3.14159265f * splitHz / static_cast<float>(sampleRate_));

        for (int i = 0; i < numSamples; ++i) {
            const float inL = left[i];
            const float inR = right[i];

            // Bandpass sidechain detects sibilant "S / SH" energy
            const float scL = deEsserBpL_.process(inL);
            const float scR = deEsserBpR_.process(inR);
            const float sibPk = std::max(std::fabs(scL), std::fabs(scR));

            if (sibPk > deEsserEnv_)
                deEsserEnv_ = atk * deEsserEnv_ + (1.0f - atk) * sibPk;
            else
                deEsserEnv_ = rel * deEsserEnv_ + (1.0f - rel) * sibPk;

            float highGain = 1.0f;
            if (deEsserEnv_ > threshLin && deEsserEnv_ > 1e-6f) {
                const float overDb = 20.0f * std::log10(deEsserEnv_ / threshLin);
                const float redDb = std::min(16.0f, overDb * (0.35f + 0.65f * amount));
                highGain = std::pow(10.0f, -redDb / 20.0f);
            }

            // Phase-coherent LP + attenuated HP reconstruction (low/mid voice stays 100% untouched!)
            deEsserLpL_ = (1.0f - lpCoeff) * inL + lpCoeff * deEsserLpL_;
            deEsserLpR_ = (1.0f - lpCoeff) * inR + lpCoeff * deEsserLpR_;
            const float hiL = inL - deEsserLpL_;
            const float hiR = inR - deEsserLpR_;

            left[i] = deEsserLpL_ + hiL * highGain;
            right[i] = deEsserLpR_ + hiR * highGain;
        }
    }

    // Stage C (Post-EQ, Pre-Comp): Analog Tape / Tube Saturation
    void processSaturation(float* left, float* right, int numSamples) {
        if (!params_.satEnabled || numSamples <= 0) return;

        const float driveAmt = std::clamp(params_.satDrive, 0.0f, 1.0f);
        const float mix = std::clamp(params_.satMix, 0.0f, 1.0f);
        const float preGain = 1.0f + driveAmt * 7.5f;
        const float normComp = 1.0f / std::max(0.25f, std::tanh(preGain * 0.65f) / 0.65f);
        const float asymBias = 0.08f * driveAmt; // subtle even-harmonic tube warmth

        for (int i = 0; i < numSamples; ++i) {
            const float inL = left[i];
            const float inR = right[i];

            const float satL = (std::tanh(inL * preGain + asymBias) - std::tanh(asymBias)) * normComp;
            const float satR = (std::tanh(inR * preGain + asymBias) - std::tanh(asymBias)) * normComp;

            left[i] = inL * (1.0f - mix) + satL * mix;
            right[i] = inR * (1.0f - mix) + satR * mix;
        }
    }

    // Stage D (Post-Comp, Pre-Delay): Quadrature Stereo Analog Chorus / Flanger
    void processChorus(float* left, float* right, int numSamples) {
        if (!params_.chorusEnabled || numSamples <= 0 || chorusBufL_.size() < 64) return;

        const size_t bufLen = chorusBufL_.size();
        const double rateHz = std::clamp(static_cast<double>(params_.chorusRateHz), 0.05, 8.0);
        const double depthSamples = std::clamp(static_cast<double>(params_.chorusDepthMs), 0.3, 15.0) * 0.001 * sampleRate_;
        const double baseDelaySamples = std::min(static_cast<double>(bufLen - 8) * 0.5, depthSamples + 0.005 * sampleRate_);
        const float mix = std::clamp(params_.chorusMix, 0.0f, 0.90f);
        const double phaseInc = rateHz / sampleRate_;
        constexpr double twoPi = 6.283185307179586;

        auto readInterp = [&](const std::vector<float>& buf, double delaySmp) -> float {
            double rPos = static_cast<double>(chorusWritePos_) - delaySmp;
            while (rPos < 0.0) rPos += static_cast<double>(bufLen);
            const size_t i0 = static_cast<size_t>(rPos) % bufLen;
            const size_t i1 = (i0 + 1) % bufLen;
            const float frac = static_cast<float>(rPos - std::floor(rPos));
            return buf[i0] + frac * (buf[i1] - buf[i0]);
        };

        for (int i = 0; i < numSamples; ++i) {
            const float inL = left[i];
            const float inR = right[i];

            chorusBufL_[chorusWritePos_] = inL;
            chorusBufR_[chorusWritePos_] = inR;

            // 90-degree quadrature LFO creates lush stereo width even on mono inputs!
            const double modL = std::sin(twoPi * chorusPhase_);
            const double modR = std::cos(twoPi * chorusPhase_);
            chorusPhase_ += phaseInc;
            if (chorusPhase_ >= 1.0) chorusPhase_ -= 1.0;

            const double dL = std::clamp(baseDelaySamples + modL * depthSamples, 2.0, static_cast<double>(bufLen - 4));
            const double dR = std::clamp(baseDelaySamples + modR * depthSamples, 2.0, static_cast<double>(bufLen - 4));

            const float wetL = readInterp(chorusBufL_, dL);
            const float wetR = readInterp(chorusBufR_, dR);

            chorusWritePos_ = (chorusWritePos_ + 1) % bufLen;

            left[i] = inL * (1.0f - mix * 0.45f) + wetL * mix;
            right[i] = inR * (1.0f - mix * 0.45f) + wetR * mix;
        }
    }

private:
    struct BandpassBiquad {
        float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() { z1 = z2 = 0.0f; }

        float process(float x) {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }

        void setBandpass(double sr, double freq, double q) {
            const double clampedF = std::clamp(freq, 200.0, sr * 0.45);
            const double w0 = 2.0 * 3.141592653589793 * clampedF / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);
            const double alpha = sn / (2.0 * std::max(0.2, q));
            const double a0 = 1.0 + alpha;
            b0 = static_cast<float>(alpha / a0);
            b1 = 0.0f;
            b2 = static_cast<float>(-alpha / a0);
            a1 = static_cast<float>((-2.0 * cs) / a0);
            a2 = static_cast<float>((1.0 - alpha) / a0);
        }
    };

    void updateDeEsserFilter() {
        deEsserBpL_.setBandpass(sampleRate_, params_.deEsserFreqHz, 1.8);
        deEsserBpR_.setBandpass(sampleRate_, params_.deEsserFreqHz, 1.8);
    }

    double sampleRate_ = 48000.0;
    CreativeFxParams params_;

    float gateEnv_ = 0.0f;
    float gateGain_ = 1.0f;

    float deEsserEnv_ = 0.0f;
    float deEsserLpL_ = 0.0f;
    float deEsserLpR_ = 0.0f;
    BandpassBiquad deEsserBpL_;
    BandpassBiquad deEsserBpR_;

    std::vector<float> chorusBufL_;
    std::vector<float> chorusBufR_;
    size_t chorusWritePos_ = 0;
    double chorusPhase_ = 0.0;
};

} // namespace felix
