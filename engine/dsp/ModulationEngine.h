#pragma once

#include <string>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace felix {

struct ModulationParams {
    // Tempo-Synced LFO
    bool lfoEnabled = false;
    std::string lfoWaveform = "sine"; // "sine" | "triangle" | "saw" | "square" | "random"
    double lfoRateBeats = 1.0;        // 0.25 (1/16), 0.5 (1/8), 1.0 (1/4), 2.0 (1/2), 4.0 (1 Bar)
    float lfoDepth = 0.45f;           // 0.0 .. 1.0
    std::string lfoTarget = "cutoff"; // "cutoff" | "pan" | "volume" | "eqMid"

    // 4 Ableton-Style Rack Macro Knobs (one-knob multi-parameter tone shaping!)
    bool macrosEnabled = false;
    float macroTone = 0.5f;   // 0.0 (dark/warm) .. 0.5 (neutral) .. 1.0 (bright/airy)
    float macroSpace = 0.0f;  // 0.0 (dry) .. 1.0 (lush reverb + delay space)
    float macroPunch = 0.0f;  // 0.0 (clean) .. 1.0 (punchy compression + sub warmth)
    float macroMotion = 0.0f; // 0.0 (still) .. 1.0 (amplifies LFO motion & auto-animation)
};

// Real-time zero-allocation Modulation Engine (Tempo-Synced LFO + 4 Macro Knobs)
class ModulationEngine {
public:
    static float evaluateLfo(double beat, const ModulationParams& p) {
        const double period = std::clamp(p.lfoRateBeats, 0.0625, 16.0);
        const double cycles = std::max(0.0, beat) / period;
        const int64_t stepIdx = static_cast<int64_t>(std::floor(cycles));
        const double ph = cycles - static_cast<double>(stepIdx); // [0, 1)

        if (p.lfoWaveform == "triangle") {
            // 0 -> 1 at 0.25, -1 at 0.75, 0 at 1.0
            const double shifted = std::fmod(ph + 0.25, 1.0);
            return static_cast<float>(1.0 - 4.0 * std::fabs(shifted - 0.5));
        }
        if (p.lfoWaveform == "saw") {
            return static_cast<float>(2.0 * ph - 1.0);
        }
        if (p.lfoWaveform == "square") {
            return (ph < 0.5) ? 1.0f : -1.0f;
        }
        if (p.lfoWaveform == "random") {
            // Deterministic Sample & Hold hash per musical step
            uint64_t x = static_cast<uint64_t>(stepIdx) * 6364136223846793005ULL + 1442695040888963407ULL;
            x ^= (x >> 33);
            x *= 0xff51afd7ed558ccdULL;
            x ^= (x >> 33);
            const double norm = static_cast<double>(x & 0xFFFFFFULL) / static_cast<double>(0xFFFFFFULL);
            return static_cast<float>(norm * 2.0 - 1.0);
        }
        // Default: Sine
        constexpr double twoPi = 6.283185307179586;
        return static_cast<float>(std::sin(twoPi * ph));
    }
};

} // namespace felix
