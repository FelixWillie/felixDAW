#pragma once

#include <array>
#include <vector>
#include <string>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>

namespace felix {

struct ChordTriggerParams {
    bool enabled = false;
    // "diatonic_triad" | "diatonic_7th" | "major" | "minor" | "maj7" | "min7" | "sus2" | "sus4" | "power5" | "octave"
    std::string preset = "diatonic_triad";
    int scaleRoot = 0;               // 0=C .. 11=B (used for diatonic chords)
    std::string scaleMode = "major"; // "major" | "minor"
    int inversion = 0;               // 0..2
};

// Real-time zero-allocation 1-Key Chord Trigger MIDI FX (Logic Chord Trigger / Ableton Chord)
class MidiChordTrigger {
public:
    void reset() {
        for (auto& c : activeCounts_) c = 0;
    }

    void setParams(const ChordTriggerParams& p) {
        params_ = p;
    }

    void processBlock(const juce::MidiBuffer& inMidi, juce::MidiBuffer& outMidi, int numSamples) {
        if (!params_.enabled) {
            outMidi.addEvents(inMidi, 0, numSamples, 0);
            return;
        }

        for (const auto metadata : inMidi) {
            const auto msg = metadata.getMessage();
            const int samplePos = std::clamp(metadata.samplePosition, 0, std::max(0, numSamples - 1));

            if (msg.isNoteOn()) {
                const int rootNote = std::clamp(msg.getNoteNumber(), 0, 127);
                const float vel = msg.getFloatVelocity();

                // Clean up any previously held chord for same root key
                releaseKey(rootNote, outMidi, samplePos);

                std::array<int, 5> chord{};
                const int count = buildChordPitches(rootNote, chord);
                activeCounts_[static_cast<size_t>(rootNote)] = count;
                activePitches_[static_cast<size_t>(rootNote)] = chord;

                for (int i = 0; i < count; ++i) {
                    outMidi.addEvent(juce::MidiMessage::noteOn(1, chord[static_cast<size_t>(i)], vel), samplePos);
                }
            } else if (msg.isNoteOff()) {
                const int rootNote = std::clamp(msg.getNoteNumber(), 0, 127);
                releaseKey(rootNote, outMidi, samplePos);
            } else {
                outMidi.addEvent(msg, samplePos);
            }
        }
    }

    int buildChordPitches(int rootNote, std::array<int, 5>& outPitches) const {
        int count = 0;
        auto push = [&](int p) {
            if (count < 5 && p >= 0 && p <= 127) {
                outPitches[static_cast<size_t>(count++)] = p;
            }
        };

        if (params_.preset == "diatonic_triad" || params_.preset == "diatonic_7th") {
            static constexpr int kMajScale[7] = { 0, 2, 4, 5, 7, 9, 11 };
            static constexpr int kMinScale[7] = { 0, 2, 3, 5, 7, 8, 10 };
            const int* sc = (params_.scaleMode == "minor") ? kMinScale : kMajScale;
            const int keyRoot = ((params_.scaleRoot % 12) + 12) % 12;

            // Snap incoming pitch to nearest scale degree
            const int relFromKey = rootNote - keyRoot;
            const int oct = static_cast<int>(std::floor(static_cast<double>(relFromKey) / 12.0));
            const int pc = ((relFromKey % 12) + 12) % 12;
            int bestDeg = 0;
            int bestDist = 99;
            for (int d = 0; d < 7; ++d) {
                int dist = std::abs(sc[d] - pc);
                if (dist < bestDist) {
                    bestDist = dist;
                    bestDeg = d;
                }
            }

            auto degreeToMidi = [&](int degOffset) {
                const int totalDeg = bestDeg + degOffset;
                const int addOct = totalDeg / 7;
                const int d = totalDeg % 7;
                return keyRoot + (oct + addOct) * 12 + sc[d];
            };

            push(degreeToMidi(0));
            push(degreeToMidi(2));
            push(degreeToMidi(4));
            if (params_.preset == "diatonic_7th") {
                push(degreeToMidi(6));
            }
        } else if (params_.preset == "minor") {
            push(rootNote); push(rootNote + 3); push(rootNote + 7);
        } else if (params_.preset == "maj7") {
            push(rootNote); push(rootNote + 4); push(rootNote + 7); push(rootNote + 11);
        } else if (params_.preset == "min7") {
            push(rootNote); push(rootNote + 3); push(rootNote + 7); push(rootNote + 10);
        } else if (params_.preset == "sus2") {
            push(rootNote); push(rootNote + 2); push(rootNote + 7);
        } else if (params_.preset == "sus4") {
            push(rootNote); push(rootNote + 5); push(rootNote + 7);
        } else if (params_.preset == "power5") {
            push(rootNote); push(rootNote + 7); push(rootNote + 12);
        } else if (params_.preset == "octave") {
            push(rootNote); push(rootNote + 12);
        } else {
            // "major"
            push(rootNote); push(rootNote + 4); push(rootNote + 7);
        }

        // Apply chord inversion (raise lowest notes by 12 semitones)
        const int inv = std::clamp(params_.inversion, 0, std::max(0, count - 1));
        for (int i = 0; i < inv; ++i) {
            if (outPitches[static_cast<size_t>(i)] + 12 <= 127) {
                outPitches[static_cast<size_t>(i)] += 12;
            }
        }
        std::sort(outPitches.begin(), outPitches.begin() + count);
        return count;
    }

    // Pure Groove / Swing & Humanize processor (mirrors Piano Roll Groove tools for QA & engine utilities)
    template <typename NoteT>
    static void applySwingAndHumanize(std::vector<NoteT>& notes,
                                      double gridStepBeats,
                                      double swingAmount,
                                      double humanizeTimingBeats,
                                      int humanizeVel,
                                      uint32_t seed = 1337u)
    {
        uint32_t rng = seed ? seed : 1337u;
        auto nextSigned = [&]() -> double {
            rng = rng * 1664525u + 1013904223u;
            const double u = static_cast<double>((rng >> 8) & 0xFFFFFFu) / static_cast<double>(0xFFFFFFu);
            return u * 2.0 - 1.0;
        };

        const double step = std::max(0.125, gridStepBeats);
        const double sw = std::clamp(swingAmount, 0.0, 0.75);
        for (auto& n : notes) {
            if (sw > 0.001) {
                const double idxFloat = n.startBeat / step;
                const int idx = static_cast<int>(std::round(idxFloat));
                if (std::fabs(idxFloat - static_cast<double>(idx)) < 0.2 && (idx % 2 == 1)) {
                    n.startBeat = std::max(0.0, n.startBeat + step * sw * 0.5);
                }
            }
            if (humanizeTimingBeats > 0.0) {
                n.startBeat = std::max(0.0, n.startBeat + nextSigned() * humanizeTimingBeats);
            }
            if (humanizeVel > 0) {
                const int dv = static_cast<int>(std::round(nextSigned() * static_cast<double>(humanizeVel)));
                n.velocity = std::clamp(n.velocity + dv, 10, 127);
            }
        }
    }

private:
    void releaseKey(int rootNote, juce::MidiBuffer& outMidi, int samplePos) {
        const int count = activeCounts_[static_cast<size_t>(rootNote)];
        for (int i = 0; i < count; ++i) {
            outMidi.addEvent(
                juce::MidiMessage::noteOff(1, activePitches_[static_cast<size_t>(rootNote)][static_cast<size_t>(i)]),
                samplePos);
        }
        activeCounts_[static_cast<size_t>(rootNote)] = 0;
    }

    ChordTriggerParams params_;
    std::array<std::array<int, 5>, 128> activePitches_{};
    std::array<int, 128> activeCounts_{};
};

} // namespace felix
