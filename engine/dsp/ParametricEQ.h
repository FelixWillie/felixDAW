#pragma once

#include <array>
#include <cmath>
#include <algorithm>

namespace felix {

enum class EqBandType : int {
    HighPass = 0,
    LowShelf = 1,
    Bell = 2,
    HighShelf = 3
};

struct EqBandParams {
    EqBandType type = EqBandType::Bell;
    bool enabled = true;
    float freqHz = 1000.0f;
    float gainDb = 0.0f;
    float q = 1.0f;
};

struct ParametricEqParams {
    bool enabled = true;
    std::array<EqBandParams, 5> bands = {{
        { EqBandType::HighPass,  false,   80.0f, 0.0f, 0.707f }, // Band 0: Low-Cut / HPF
        { EqBandType::LowShelf,  true,   120.0f, 0.0f, 0.707f }, // Band 1: Low Shelf
        { EqBandType::Bell,      true,   650.0f, 0.0f, 1.1f   }, // Band 2: Low-Mid Bell
        { EqBandType::Bell,      true,  2400.0f, 0.0f, 1.1f   }, // Band 3: High-Mid Bell
        { EqBandType::HighShelf, true,  6500.0f, 0.0f, 0.707f }  // Band 4: High Shelf
    }};
};

// Real-time zero-allocation 5-Band Stereo Parametric EQ (Logic Channel EQ / Ableton EQ Eight style)
class ParametricEQ {
public:
    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
        updateAllCoeffs();
    }

    void reset() {
        for (auto& st : stagesL_) st.reset();
        for (auto& st : stagesR_) st.reset();
    }

    void setParams(const ParametricEqParams& p) {
        bool dirty = (p.enabled != params_.enabled);
        for (size_t i = 0; i < 5; ++i) {
            if (p.bands[i].type != params_.bands[i].type
                || p.bands[i].enabled != params_.bands[i].enabled
                || std::fabs(p.bands[i].freqHz - params_.bands[i].freqHz) > 0.1f
                || std::fabs(p.bands[i].gainDb - params_.bands[i].gainDb) > 0.01f
                || std::fabs(p.bands[i].q - params_.bands[i].q) > 0.005f) {
                dirty = true;
            }
        }
        params_ = p;
        if (dirty) updateAllCoeffs();
    }

    void processBlock(float* left, float* right, int numSamples) {
        if (!params_.enabled) return;

        for (size_t b = 0; b < 5; ++b) {
            if (!params_.bands[b].enabled) continue;
            if (params_.bands[b].type != EqBandType::HighPass && std::fabs(params_.bands[b].gainDb) < 0.02f) {
                continue;
            }
            auto& stL = stagesL_[b];
            auto& stR = stagesR_[b];
            for (int i = 0; i < numSamples; ++i) {
                left[i] = stL.process(left[i]);
                right[i] = stR.process(right[i]);
            }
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

        void setIdentity() {
            b0 = 1.0f; b1 = b2 = a1 = a2 = 0.0f;
        }

        void setFromBand(double sr, const EqBandParams& band) {
            const double freq = std::clamp(static_cast<double>(band.freqHz), 20.0, sr * 0.44);
            const double q = std::clamp(static_cast<double>(band.q), 0.3, 12.0);
            const double gainDb = std::clamp(static_cast<double>(band.gainDb), -24.0, 24.0);
            const double w0 = 2.0 * 3.141592653589793 * freq / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);

            switch (band.type) {
                case EqBandType::HighPass: {
                    const double alpha = sn / (2.0 * q);
                    const double a0 = 1.0 + alpha;
                    b0 = static_cast<float>(((1.0 + cs) * 0.5) / a0);
                    b1 = static_cast<float>((-(1.0 + cs)) / a0);
                    b2 = static_cast<float>(((1.0 + cs) * 0.5) / a0);
                    a1 = static_cast<float>((-2.0 * cs) / a0);
                    a2 = static_cast<float>((1.0 - alpha) / a0);
                    break;
                }
                case EqBandType::LowShelf: {
                    const double A = std::pow(10.0, gainDb / 40.0);
                    const double alpha = sn / (2.0 * q);
                    const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
                    const double a0 = (A + 1.0) + (A - 1.0) * cs + twoSqrtAAlpha;
                    b0 = static_cast<float>((A * ((A + 1.0) - (A - 1.0) * cs + twoSqrtAAlpha)) / a0);
                    b1 = static_cast<float>((2.0 * A * ((A - 1.0) - (A + 1.0) * cs)) / a0);
                    b2 = static_cast<float>((A * ((A + 1.0) - (A - 1.0) * cs - twoSqrtAAlpha)) / a0);
                    a1 = static_cast<float>((-2.0 * ((A - 1.0) + (A + 1.0) * cs)) / a0);
                    a2 = static_cast<float>(((A + 1.0) + (A - 1.0) * cs - twoSqrtAAlpha) / a0);
                    break;
                }
                case EqBandType::HighShelf: {
                    const double A = std::pow(10.0, gainDb / 40.0);
                    const double alpha = sn / (2.0 * q);
                    const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
                    const double a0 = (A + 1.0) - (A - 1.0) * cs + twoSqrtAAlpha;
                    b0 = static_cast<float>((A * ((A + 1.0) + (A - 1.0) * cs + twoSqrtAAlpha)) / a0);
                    b1 = static_cast<float>((-2.0 * A * ((A - 1.0) + (A + 1.0) * cs)) / a0);
                    b2 = static_cast<float>((A * ((A + 1.0) + (A - 1.0) * cs - twoSqrtAAlpha)) / a0);
                    a1 = static_cast<float>((2.0 * ((A - 1.0) - (A + 1.0) * cs)) / a0);
                    a2 = static_cast<float>(((A + 1.0) - (A - 1.0) * cs - twoSqrtAAlpha) / a0);
                    break;
                }
                case EqBandType::Bell:
                default: {
                    const double A = std::pow(10.0, gainDb / 40.0);
                    const double alpha = sn / (2.0 * q);
                    const double a0 = 1.0 + alpha / A;
                    b0 = static_cast<float>((1.0 + alpha * A) / a0);
                    b1 = static_cast<float>((-2.0 * cs) / a0);
                    b2 = static_cast<float>((1.0 - alpha * A) / a0);
                    a1 = static_cast<float>((-2.0 * cs) / a0);
                    a2 = static_cast<float>((1.0 - alpha / A) / a0);
                    break;
                }
            }
        }
    };

    void updateAllCoeffs() {
        for (size_t i = 0; i < 5; ++i) {
            if (params_.bands[i].enabled) {
                stagesL_[i].setFromBand(sampleRate_, params_.bands[i]);
                stagesR_[i].setFromBand(sampleRate_, params_.bands[i]);
            } else {
                stagesL_[i].setIdentity();
                stagesR_[i].setIdentity();
            }
        }
    }

    double sampleRate_ = 48000.0;
    ParametricEqParams params_;
    std::array<Biquad, 5> stagesL_{};
    std::array<Biquad, 5> stagesR_{};
};

} // namespace felix
