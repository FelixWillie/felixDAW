#pragma once

#include <vector>
#include <cmath>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>

namespace felix {

struct AudioSliceRegion {
    int startSample = 0;
    int endSample = 0;
};

// Audio Transient Slicer ("Slice to Drum Rack" ala Ableton Live!)
class TransientSlicer {
public:
    static std::vector<AudioSliceRegion> detectSlices(const juce::AudioBuffer<float>& buffer,
                                                      double sampleRate,
                                                      int maxSlices = 12,
                                                      float sensitivity = 0.55f)
    {
        std::vector<AudioSliceRegion> slices;
        const int totalSamples = buffer.getNumSamples();
        if (totalSamples < 512 || sampleRate < 8000.0 || maxSlices <= 0) {
            return slices;
        }

        const int numCh = buffer.getNumChannels();
        const float* c0 = buffer.getReadPointer(0);
        const float* c1 = (numCh > 1) ? buffer.getReadPointer(1) : c0;

        // 1. Compute 5 ms RMS envelope frames
        const int hop = std::max(64, static_cast<int>(sampleRate * 0.005));
        const int numFrames = totalSamples / hop;
        if (numFrames < 4) {
            slices.push_back({ 0, totalSamples });
            return slices;
        }

        std::vector<float> env(static_cast<size_t>(numFrames), 0.0f);
        float maxEnv = 0.0f;
        for (int f = 0; f < numFrames; ++f) {
            double sumSq = 0.0;
            const int base = f * hop;
            for (int j = 0; j < hop && (base + j) < totalSamples; ++j) {
                const float m = 0.5f * (c0[base + j] + c1[base + j]);
                sumSq += static_cast<double>(m) * static_cast<double>(m);
            }
            const float r = static_cast<float>(std::sqrt(sumSq / static_cast<double>(hop)));
            env[static_cast<size_t>(f)] = r;
            maxEnv = std::max(maxEnv, r);
        }

        if (maxEnv < 1e-5f) {
            return slices;
        }

        // 2. Positive spectral-energy flux / onset novelty score
        std::vector<std::pair<float, int>> candidates;
        const float floorThresh = maxEnv * (0.28f - std::clamp(sensitivity, 0.0f, 1.0f) * 0.20f);
        const int minGapFrames = std::max(8, static_cast<int>(0.085 * sampleRate / static_cast<double>(hop))); // ~85 ms min gap

        // Always inspect start of audio if signal begins right away
        if (env[0] > floorThresh * 0.6f) {
            candidates.push_back({ env[0] * 1.5f, 0 });
        }

        for (int f = 1; f + 1 < numFrames; ++f) {
            const float prev = env[static_cast<size_t>(f - 1)];
            const float cur = env[static_cast<size_t>(f)];
            const float flux = cur - prev;
            if (flux > floorThresh * 0.45f && cur > floorThresh) {
                // Local onset rise peak check
                const float nextFlux = env[static_cast<size_t>(f + 1)] - cur;
                if (flux >= nextFlux) {
                    candidates.push_back({ flux + cur * 0.35f, f });
                }
            }
        }

        // 3. Greedy non-maximum suppression keeping strongest transients separated by minGapFrames
        std::sort(candidates.begin(), candidates.end(),
                  [](const auto& a, const auto& b) { return a.first > b.first; });

        std::vector<int> chosenFrames;
        for (const auto& [score, frame] : candidates) {
            if (static_cast<int>(chosenFrames.size()) >= maxSlices) break;
            bool tooClose = false;
            for (int existing : chosenFrames) {
                if (std::abs(existing - frame) < minGapFrames) {
                    tooClose = true;
                    break;
                }
            }
            if (!tooClose) {
                chosenFrames.push_back(frame);
            }
        }

        // 4. Fallback for smooth/pad audio: evenly split into 4..8 musical slices
        if (chosenFrames.size() < 2) {
            chosenFrames.clear();
            const int fallbackCount = std::clamp(maxSlices, 2, 8);
            for (int k = 0; k < fallbackCount; ++k) {
                chosenFrames.push_back((k * numFrames) / fallbackCount);
            }
        }

        std::sort(chosenFrames.begin(), chosenFrames.end());

        // 5. Convert onset frames into [startSample, endSample] slice regions
        for (size_t i = 0; i < chosenFrames.size(); ++i) {
            const int startSmp = std::clamp(chosenFrames[i] * hop, 0, totalSamples - 1);
            const int endSmp = (i + 1 < chosenFrames.size())
                ? std::clamp(chosenFrames[i + 1] * hop, startSmp + 64, totalSamples)
                : totalSamples;
            if (endSmp - startSmp >= 128) {
                slices.push_back({ startSmp, endSmp });
            }
        }
        return slices;
    }
};

} // namespace felix
