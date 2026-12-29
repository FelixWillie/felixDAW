#pragma once

#include <cmath>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>

namespace felix {

// Stateless, zero-allocation dual-grain Hann overlap-add Audio Time-Stretcher & Pitch-Shifter
// Decouples playback timeline speed (time-stretch) from pitch transposition (semitones)
// in real-time without heap allocations (Ableton Warp / Logic Flex Time core!).
class AudioWarpSampler {
public:
    static void sampleWarpedStereo(
        const float* srcL,
        const float* srcR,
        int assetLen,
        double assetSampleRate,
        double timelineSecInClip,
        double timeStretchRate,     // timeline speed factor (e.g. 0.5 = half speed, 2.0 = double speed)
        double pitchSemitones,      // independent pitch transpose (-12 .. +12 st)
        bool reversed,
        double clipWindowSamples,
        double baseOffsetSamples,
        float& outL,
        float& outR)
    {
        outL = 0.0f;
        outR = 0.0f;
        if (assetLen < 4) return;

        const double pitchRatio = std::pow(2.0, std::clamp(pitchSemitones, -24.0, 24.0) / 12.0);
        const double rate = std::clamp(timeStretchRate, 0.25, 4.0);

        // Grain size ~42 ms gives smooth, artifact-minimal overlap for vocals, pads & loops
        const double grainLen = std::max(256.0, assetSampleRate * 0.042);

        // Current anchor position inside the source buffer (advances at timeStretchRate)
        const double rawAnchor = timelineSecInClip * assetSampleRate * rate;
        const double revMax = std::min(static_cast<double>(assetLen - 2), baseOffsetSamples + clipWindowSamples);
        const double anchor = reversed ? (revMax - rawAnchor) : (baseOffsetSamples + rawAnchor);

        // Two half-period staggered Hann-windowed grains (sum of squared/linear Hann windows = 1.0!)
        const double phaseA = std::fmod(std::max(0.0, timelineSecInClip * assetSampleRate), grainLen) / grainLen;
        const double phaseB = std::fmod(phaseA + 0.5, 1.0);

        auto evalGrain = [&](double phase, float& gL, float& gR) {
            // Smooth Hann window: 0.5 * (1 - cos(2*pi*phase))
            const float win = 0.5f * (1.0f - std::cos(6.283185307f * static_cast<float>(phase)));
            // Offset within grain scaled by pitchRatio (changes pitch independently of anchor speed!)
            const double grainCenterDelta = (phase - 0.5) * grainLen * pitchRatio;
            const double pos = reversed ? (anchor - grainCenterDelta) : (anchor + grainCenterDelta);
            const int idx = static_cast<int>(std::floor(pos));
            if (idx >= 0 && idx + 1 < assetLen) {
                const float frac = static_cast<float>(pos - idx);
                gL = (srcL[idx] + frac * (srcL[idx + 1] - srcL[idx])) * win;
                gR = (srcR[idx] + frac * (srcR[idx + 1] - srcR[idx])) * win;
            } else {
                gL = 0.0f;
                gR = 0.0f;
            }
        };

        float aL = 0.0f, aR = 0.0f, bL = 0.0f, bR = 0.0f;
        evalGrain(phaseA, aL, aR);
        evalGrain(phaseB, bL, bR);

        outL = aL + bL;
        outR = aR + bR;
    }
};

} // namespace felix
