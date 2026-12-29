#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <algorithm>
#include "dsp/ChannelStripFX.h"

namespace felix {

struct MasterBusParams {
    float volumeDb = -1.5f;
    bool eqEnabled = false;
    float eqLowDb = 0.0f;
    float eqMidDb = 0.0f;
    float eqHighDb = 0.0f;
    bool glueCompEnabled = false;
    float glueThresholdDb = -12.0f;
    float glueRatio = 2.5f;
    float stereoWidth = 1.0f;      // 0.0 = mono, 1.0 = normal, 1.6 = wide
    bool limiterEnabled = true;
    float limiterCeilingDb = -0.8f; // -6.0 .. -0.1 dBFS
};

struct ReturnBusParams {
    float reverbRoomSize = 0.72f;
    float reverbDamping = 0.38f;
    float reverbReturnDb = -3.0f;
    float delayTimeBeats = 0.75f;
    float delayFeedback = 0.38f;
    float delayReturnDb = -4.0f;
};

// Real-time zero-allocation 512-point Radix-2 FFT Spectrum Analyzer (32 log bands)
// + Momentary LUFS/RMS Loudness + Master Bus Processor (EQ, Glue Comp, M/S Width, Limiter)
class MasterBusProcessor {
public:
    static constexpr int kFftOrder = 9;
    static constexpr int kFftSize = 1 << kFftOrder; // 512
    static constexpr int kNumBands = 32;

    MasterBusProcessor() {
        for (int i = 0; i < kFftSize; ++i) {
            hann_[static_cast<size_t>(i)] =
                0.5f * (1.0f - std::cos(6.283185307f * static_cast<float>(i) / static_cast<float>(kFftSize - 1)));
        }
        for (auto& b : smoothedBands_) b.store(0.0f, std::memory_order_relaxed);
    }

    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        strip_.prepare(sampleRate_);
        ringPos_ = 0;
        ring_.fill(0.0f);
        lufsMeanSq_ = 0.0f;
        limGain_ = 1.0f;
        syncStripParams();
    }

    void reset() {
        strip_.reset();
        ring_.fill(0.0f);
        ringPos_ = 0;
        lufsMeanSq_ = 0.0f;
        limGain_ = 1.0f;
    }

    void setParams(const MasterBusParams& p) {
        params_ = p;
        syncStripParams();
    }

    void processBlock(float* left, float* right, int numSamples, double bpm, bool updateAnalysis) {
        // 1. Master 3-Band EQ + Glue Compressor (reuses ChannelStripFX cleanly with delay/reverb off)
        strip_.processBlock(left, right, numSamples, bpm);

        // 2. Mid/Side Stereo Width + Master Gain + Smooth Brickwall Safety Limiter
        const float width = std::clamp(params_.stereoWidth, 0.0f, 1.8f);
        const float masterGain = (params_.volumeDb <= -59.5f) ? 0.0f : std::pow(10.0f, params_.volumeDb / 20.0f);
        const float ceilingLin = std::pow(10.0f, std::clamp(params_.limiterCeilingDb, -6.0f, -0.05f) / 20.0f);
        const float limRelease = std::exp(-1.0f / (0.065f * static_cast<float>(sampleRate_)));
        const float lufsAlpha = std::exp(-1.0f / (0.400f * static_cast<float>(sampleRate_))); // 400ms momentary window

        float peakL = 0.0f;
        float peakR = 0.0f;

        for (int i = 0; i < numSamples; ++i) {
            float l = left[i] * masterGain;
            float r = right[i] * masterGain;

            // M/S Stereo Width
            if (std::fabs(width - 1.0f) > 0.001f) {
                const float mid = 0.5f * (l + r);
                const float side = 0.5f * (l - r) * width;
                l = mid + side;
                r = mid - side;
            }

            // Lookahead-free smooth Brickwall Limiter + gentle safety clamp
            if (params_.limiterEnabled) {
                const float absMax = std::max(std::fabs(l), std::fabs(r));
                const float desiredGain = (absMax > ceilingLin && absMax > 1e-6f) ? (ceilingLin / absMax) : 1.0f;
                if (desiredGain < limGain_) {
                    limGain_ = desiredGain; // instant attack to stop digital clipping
                } else {
                    limGain_ = limRelease * limGain_ + (1.0f - limRelease) * desiredGain;
                }
                l *= limGain_;
                r *= limGain_;
            } else {
                if (std::fabs(l) > 0.96f) l = std::tanh(l);
                if (std::fabs(r) > 0.96f) r = std::tanh(r);
            }

            left[i] = l;
            right[i] = r;

            peakL = std::max(peakL, std::fabs(l));
            peakR = std::max(peakR, std::fabs(r));

            if (updateAnalysis) {
                const float mono = 0.5f * (l + r);
                const float sq = 0.5f * (l * l + r * r);
                lufsMeanSq_ = lufsAlpha * lufsMeanSq_ + (1.0f - lufsAlpha) * sq;

                ring_[static_cast<size_t>(ringPos_)] = mono;
                ringPos_ = (ringPos_ + 1) & (kFftSize - 1);
                ++samplesSinceFft_;
                if (samplesSinceFft_ >= kFftSize) {
                    samplesSinceFft_ = 0;
                    computeSpectrumBins();
                }
            }
        }

        if (updateAnalysis) {
            const float lufs = (lufsMeanSq_ > 1e-9f)
                                   ? (-0.691f + 10.0f * std::log10(lufsMeanSq_))
                                   : -70.0f;
            momentaryLufs_.store(std::clamp(lufs, -70.0f, 3.0f), std::memory_order_relaxed);
            gainReductionDb_.store(limGain_ < 0.999f ? (20.0f * std::log10(std::max(limGain_, 1e-4f))) : 0.0f,
                                   std::memory_order_relaxed);
        }
    }

    float getMomentaryLufs() const { return momentaryLufs_.load(std::memory_order_relaxed); }
    float getLimiterGrDb() const { return gainReductionDb_.load(std::memory_order_relaxed); }

    std::array<float, kNumBands> getSpectrumBands() const {
        std::array<float, kNumBands> out{};
        for (int i = 0; i < kNumBands; ++i) {
            out[static_cast<size_t>(i)] = smoothedBands_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        }
        return out;
    }

private:
    void syncStripParams() {
        ChannelStripParams sp;
        sp.eqEnabled = params_.eqEnabled;
        sp.eqLowDb = params_.eqLowDb;
        sp.eqMidDb = params_.eqMidDb;
        sp.eqHighDb = params_.eqHighDb;
        sp.compEnabled = params_.glueCompEnabled;
        sp.compThresholdDb = params_.glueThresholdDb;
        sp.compRatio = params_.glueRatio;
        sp.delayEnabled = false;
        sp.reverbEnabled = false;
        strip_.setParams(sp);
    }

    void computeSpectrumBins() {
        // Copy circular buffer in chronological order with Hann window
        for (int i = 0; i < kFftSize; ++i) {
            const int idx = (ringPos_ + i) & (kFftSize - 1);
            fftBuf_[static_cast<size_t>(i)] = std::complex<float>(
                ring_[static_cast<size_t>(idx)] * hann_[static_cast<size_t>(i)], 0.0f);
        }

        // In-place iterative Radix-2 Cooley-Tukey FFT (zero allocation)
        int j = 0;
        for (int i = 1; i < kFftSize; ++i) {
            int bit = kFftSize >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(fftBuf_[static_cast<size_t>(i)], fftBuf_[static_cast<size_t>(j)]);
        }

        for (int len = 2; len <= kFftSize; len <<= 1) {
            const float ang = -6.283185307f / static_cast<float>(len);
            const std::complex<float> wlen(std::cos(ang), std::sin(ang));
            for (int i = 0; i < kFftSize; i += len) {
                std::complex<float> w(1.0f, 0.0f);
                const int half = len >> 1;
                for (int k = 0; k < half; ++k) {
                    const auto u = fftBuf_[static_cast<size_t>(i + k)];
                    const auto v = fftBuf_[static_cast<size_t>(i + k + half)] * w;
                    fftBuf_[static_cast<size_t>(i + k)] = u + v;
                    fftBuf_[static_cast<size_t>(i + k + half)] = u - v;
                    w *= wlen;
                }
            }
        }

        // Group into 32 logarithmic perceptual bands from ~45Hz to ~18kHz
        const double minFreq = 45.0;
        const double maxFreq = std::min(18000.0, sampleRate_ * 0.45);
        const double ratio = maxFreq / minFreq;
        const double binHz = sampleRate_ / static_cast<double>(kFftSize);

        for (int b = 0; b < kNumBands; ++b) {
            const double f0 = minFreq * std::pow(ratio, static_cast<double>(b) / kNumBands);
            const double f1 = minFreq * std::pow(ratio, static_cast<double>(b + 1) / kNumBands);
            int k0 = std::clamp(static_cast<int>(std::floor(f0 / binHz)), 1, kFftSize / 2 - 1);
            int k1 = std::clamp(static_cast<int>(std::ceil(f1 / binHz)), k0, kFftSize / 2 - 1);

            float maxMag = 0.0f;
            for (int k = k0; k <= k1; ++k) {
                const auto c = fftBuf_[static_cast<size_t>(k)];
                const float mag = std::sqrt(c.real() * c.real() + c.imag() * c.imag()) / (kFftSize * 0.25f);
                maxMag = std::max(maxMag, mag);
            }

            const float db = (maxMag > 1e-6f) ? (20.0f * std::log10(maxMag)) : -72.0f;
            const float norm = std::clamp((db + 64.0f) / 64.0f, 0.0f, 1.0f);
            const float prev = smoothedBands_[static_cast<size_t>(b)].load(std::memory_order_relaxed);
            const float next = (norm > prev) ? (0.65f * norm + 0.35f * prev) : (0.22f * norm + 0.78f * prev);
            smoothedBands_[static_cast<size_t>(b)].store(next, std::memory_order_relaxed);
        }
    }

    double sampleRate_ = 48000.0;
    MasterBusParams params_;
    ChannelStripFX strip_;
    float limGain_ = 1.0f;
    float lufsMeanSq_ = 0.0f;

    std::array<float, kFftSize> hann_{};
    std::array<float, kFftSize> ring_{};
    std::array<std::complex<float>, kFftSize> fftBuf_{};
    int ringPos_ = 0;
    int samplesSinceFft_ = 0;

    mutable std::array<std::atomic<float>, kNumBands> smoothedBands_{};
    std::atomic<float> momentaryLufs_{-70.0f};
    std::atomic<float> gainReductionDb_{0.0f};
};

} // namespace felix

