#pragma once

#include <vector>
#include <string>
#include <atomic>
#include <cmath>
#include <algorithm>

namespace felix {

struct PitchCorrectionParams {
    bool enabled = false;
    int keyRoot = 0;               // 0=C, 1=C#, ..., 9=A, 11=B
    std::string scale = "major";   // "chromatic" | "major" | "minor" | "pent_major" | "pent_minor"
    float retuneSpeedMs = 25.0f;   // 1 ms (hard pop auto-tune) .. 120 ms (natural vocal polish)
    float amount = 1.0f;           // 0.0 .. 1.0 correction strength
    float mix = 1.0f;              // 0.0 (dry) .. 1.0 (wet)
};

// Real-time zero-allocation (in processBlock) Vocal Pitch Correction:
// YIN f0 detector + Musical Scale Quantizer + Dual-Tap Hann Pitch Shifter
class VocalPitchCorrector {
public:
    static constexpr int kAnalysisSize = 1024;
    static constexpr int kYinWindow = 512;
    static constexpr int kHopSize = 256;
    static constexpr int kDelayBufSize = 4096;
    static constexpr int kShiftWindow = 1024;

    void prepare(double sampleRate) {
        sampleRate_ = std::max(8000.0, sampleRate);
        analysisBuf_.assign(kAnalysisSize, 0.0f);
        delayL_.assign(kDelayBufSize, 0.0f);
        delayR_.assign(kDelayBufSize, 0.0f);
        workX_.assign(kAnalysisSize, 0.0f);
        workCmndf_.assign(kYinWindow, 1.0f);
        reset();
    }

    void reset() {
        std::fill(analysisBuf_.begin(), analysisBuf_.end(), 0.0f);
        analysisWritePos_ = 0;
        hopCounter_ = 0;
        std::fill(delayL_.begin(), delayL_.end(), 0.0f);
        std::fill(delayR_.begin(), delayR_.end(), 0.0f);
        delayWritePos_ = 0;
        phasor_ = 0.0;
        targetRatio_ = 1.0f;
        smoothRatio_ = 1.0f;
        detectedHz_.store(0.0f, std::memory_order_relaxed);
        targetHz_.store(0.0f, std::memory_order_relaxed);
    }

    void setParams(const PitchCorrectionParams& p) {
        params_ = p;
    }

    float getDetectedHz() const { return detectedHz_.load(std::memory_order_relaxed); }
    float getTargetHz() const { return targetHz_.load(std::memory_order_relaxed); }

    void processBlock(float* left, float* right, int numSamples) {
        if (!params_.enabled || numSamples <= 0 || delayL_.size() < kDelayBufSize || analysisBuf_.size() < kAnalysisSize) {
            return;
        }

        const float retuneSec = std::clamp(params_.retuneSpeedMs, 1.0f, 200.0f) * 0.001f;
        const float smoothCoeff = std::exp(-1.0f / std::max(1.0f, retuneSec * static_cast<float>(sampleRate_)));
        const float mix = std::clamp(params_.mix, 0.0f, 1.0f);
        constexpr double twoPi = 6.283185307179586;

        for (int i = 0; i < numSamples; ++i) {
            const float inL = left[i];
            const float inR = right[i];
            const float mono = 0.5f * (inL + inR);

            // 1. Feed circular pitch analysis buffer
            analysisBuf_[static_cast<size_t>(analysisWritePos_)] = mono;
            analysisWritePos_ = (analysisWritePos_ + 1) % kAnalysisSize;
            if (++hopCounter_ >= kHopSize) {
                hopCounter_ = 0;
                updatePitchTarget();
            }

            // 2. Smooth pitch shift ratio according to Retune Speed
            smoothRatio_ = smoothCoeff * smoothRatio_ + (1.0f - smoothCoeff) * targetRatio_;
            const double ratio = std::clamp(static_cast<double>(smoothRatio_), 0.72, 1.38);

            // 3. Push incoming stereo sample into pitch-shift ring buffer
            delayL_[static_cast<size_t>(delayWritePos_)] = inL;
            delayR_[static_cast<size_t>(delayWritePos_)] = inR;

            // 4. Dual 180-deg Hann-windowed fractional delay pitch shifter
            const double deltaP = (1.0 - ratio) / static_cast<double>(kShiftWindow);
            phasor_ += deltaP;
            while (phasor_ >= 1.0) phasor_ -= 1.0;
            while (phasor_ < 0.0)  phasor_ += 1.0;

            const double p1 = phasor_;
            double p2 = phasor_ + 0.5;
            if (p2 >= 1.0) p2 -= 1.0;

            const double d1 = 2.0 + p1 * static_cast<double>(kShiftWindow);
            const double d2 = 2.0 + p2 * static_cast<double>(kShiftWindow);

            const float w1 = static_cast<float>(0.5 * (1.0 - std::cos(twoPi * p1)));
            const float w2 = static_cast<float>(0.5 * (1.0 - std::cos(twoPi * p2)));

            const float wetL = readDelay(delayL_, d1) * w1 + readDelay(delayL_, d2) * w2;
            const float wetR = readDelay(delayR_, d1) * w1 + readDelay(delayR_, d2) * w2;

            delayWritePos_ = (delayWritePos_ + 1) % kDelayBufSize;

            left[i] = inL * (1.0f - mix) + wetL * mix;
            right[i] = inR * (1.0f - mix) + wetR * mix;
        }
    }

    static int quantizeMidiToScale(double midiFloat, int keyRoot, const std::string& scale) {
        static constexpr int kMajor[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static constexpr int kMinor[7] = { 0, 2, 3, 5, 7, 8, 10 };
        static constexpr int kPentMaj[5] = { 0, 2, 4, 7, 9 };
        static constexpr int kPentMin[5] = { 0, 3, 5, 7, 10 };

        if (scale == "chromatic") {
            return std::clamp(static_cast<int>(std::round(midiFloat)), 24, 108);
        }

        const int* intervals = kMajor;
        int count = 7;
        if (scale == "minor") {
            intervals = kMinor;
            count = 7;
        } else if (scale == "pent_major") {
            intervals = kPentMaj;
            count = 5;
        } else if (scale == "pent_minor") {
            intervals = kPentMin;
            count = 5;
        }

        const int root = ((keyRoot % 12) + 12) % 12;
        const int centerNote = static_cast<int>(std::round(midiFloat));
        int bestNote = centerNote;
        double bestDist = 1e9;

        for (int n = centerNote - 6; n <= centerNote + 6; ++n) {
            const int pc = (((n - root) % 12) + 12) % 12;
            bool allowed = false;
            for (int k = 0; k < count; ++k) {
                if (intervals[k] == pc) {
                    allowed = true;
                    break;
                }
            }
            if (allowed) {
                const double dist = std::fabs(static_cast<double>(n) - midiFloat);
                if (dist < bestDist) {
                    bestDist = dist;
                    bestNote = n;
                }
            }
        }
        return std::clamp(bestNote, 24, 108);
    }

private:
    float readDelay(const std::vector<float>& buf, double delaySamples) const {
        double rPos = static_cast<double>(delayWritePos_) - delaySamples;
        while (rPos < 0.0) rPos += static_cast<double>(kDelayBufSize);
        const int i0 = static_cast<int>(rPos) % kDelayBufSize;
        const int i1 = (i0 + 1) % kDelayBufSize;
        const float frac = static_cast<float>(rPos - std::floor(rPos));
        return buf[static_cast<size_t>(i0)] + frac * (buf[static_cast<size_t>(i1)] - buf[static_cast<size_t>(i0)]);
    }

    void updatePitchTarget() {
        double sumSq = 0.0;
        for (int i = 0; i < kAnalysisSize; ++i) {
            const int idx = (analysisWritePos_ + i) % kAnalysisSize;
            const float v = analysisBuf_[static_cast<size_t>(idx)];
            workX_[static_cast<size_t>(i)] = v;
            sumSq += static_cast<double>(v) * static_cast<double>(v);
        }

        const double rms = std::sqrt(sumSq / static_cast<double>(kAnalysisSize));
        if (rms < 0.008) {
            targetRatio_ = 1.0f;
            detectedHz_.store(0.0f, std::memory_order_relaxed);
            targetHz_.store(0.0f, std::memory_order_relaxed);
            return;
        }

        const int minLag = std::max(24, static_cast<int>(sampleRate_ / 950.0));
        const int maxLag = std::min(kYinWindow - 2, static_cast<int>(sampleRate_ / 75.0));
        if (maxLag <= minLag + 2) return;

        workCmndf_[0] = 1.0f;
        double runningSum = 0.0;

        for (int tau = 1; tau <= maxLag; ++tau) {
            double diff = 0.0;
            for (int j = 0; j < kYinWindow; ++j) {
                const float d = workX_[static_cast<size_t>(j)] - workX_[static_cast<size_t>(j + tau)];
                diff += static_cast<double>(d) * static_cast<double>(d);
            }
            runningSum += diff;
            workCmndf_[static_cast<size_t>(tau)] = (runningSum > 1e-12)
                ? static_cast<float>(diff * static_cast<double>(tau) / runningSum)
                : 1.0f;
        }

        int bestTau = -1;
        for (int tau = minLag; tau <= maxLag - 1; ++tau) {
            if (workCmndf_[static_cast<size_t>(tau)] < 0.20f) {
                while (tau + 1 <= maxLag - 1 && workCmndf_[static_cast<size_t>(tau + 1)] < workCmndf_[static_cast<size_t>(tau)]) {
                    ++tau;
                }
                bestTau = tau;
                break;
            }
        }
        if (bestTau < 0) {
            float minVal = 1.0f;
            for (int tau = minLag; tau <= maxLag - 1; ++tau) {
                if (workCmndf_[static_cast<size_t>(tau)] < minVal) {
                    minVal = workCmndf_[static_cast<size_t>(tau)];
                    bestTau = tau;
                }
            }
            if (minVal > 0.30f) {
                targetRatio_ = 1.0f;
                return;
            }
        }

        double refinedTau = static_cast<double>(bestTau);
        if (bestTau > minLag && bestTau < maxLag - 1) {
            const double y0 = workCmndf_[static_cast<size_t>(bestTau - 1)];
            const double y1 = workCmndf_[static_cast<size_t>(bestTau)];
            const double y2 = workCmndf_[static_cast<size_t>(bestTau + 1)];
            const double denom = 2.0 * (y0 - 2.0 * y1 + y2);
            if (std::fabs(denom) > 1e-9) {
                const double shift = std::clamp((y0 - y2) / denom, -0.5, 0.5);
                refinedTau += shift;
            }
        }

        const double f0 = sampleRate_ / std::max(1.0, refinedTau);
        if (f0 < 70.0 || f0 > 1000.0) {
            targetRatio_ = 1.0f;
            return;
        }

        const double midiFloat = 69.0 + 12.0 * std::log2(f0 / 440.0);
        const int targetMidi = quantizeMidiToScale(midiFloat, params_.keyRoot, params_.scale);
        const double targetFreq = 440.0 * std::pow(2.0, (static_cast<double>(targetMidi) - 69.0) / 12.0);
        const double semitoneShift = (static_cast<double>(targetMidi) - midiFloat) * std::clamp(static_cast<double>(params_.amount), 0.0, 1.0);
        const double ratio = std::pow(2.0, semitoneShift / 12.0);

        targetRatio_ = static_cast<float>(std::clamp(ratio, 0.72, 1.38));
        detectedHz_.store(static_cast<float>(f0), std::memory_order_relaxed);
        targetHz_.store(static_cast<float>(targetFreq), std::memory_order_relaxed);
    }

    double sampleRate_ = 48000.0;
    PitchCorrectionParams params_;

    std::vector<float> analysisBuf_;
    std::vector<float> delayL_;
    std::vector<float> delayR_;
    std::vector<float> workX_;
    std::vector<float> workCmndf_;
    int analysisWritePos_ = 0;
    int hopCounter_ = 0;
    int delayWritePos_ = 0;
    double phasor_ = 0.0;

    float targetRatio_ = 1.0f;
    float smoothRatio_ = 1.0f;
    std::atomic<float> detectedHz_{0.0f};
    std::atomic<float> targetHz_{0.0f};
};

} // namespace felix
