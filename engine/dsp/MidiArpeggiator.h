#pragma once

#include <array>
#include <string>
#include <cmath>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>

namespace felix {

struct ArpeggiatorParams {
    bool enabled = false;
    std::string mode = "up"; // "up" | "down" | "updown"
    double rateBeats = 0.25; // 1.0 (1/4), 0.5 (1/8), 0.25 (1/16)
    int octaves = 1;         // 1 .. 3
    float gate = 0.72f;      // 0.2 .. 0.95
};

// Real-time zero-allocation MIDI Arpeggiator (Ableton Arp / Logic Arpeggiator MIDI FX)
class MidiArpeggiator {
public:
    void reset() {
        heldCount_ = 0;
        lastStepIndex_ = -1;
        stepCounter_ = 0;
        currentPitch_ = -1;
        noteIsDown_ = false;
    }

    void setParams(const ArpeggiatorParams& p) {
        params_ = p;
    }

    void processBlock(const juce::MidiBuffer& inMidi,
                      juce::MidiBuffer& outMidi,
                      int numSamples,
                      double blockStartBeat,
                      double beatsPerSample,
                      double samplesPerBeat,
                      bool transportPlaying)
    {
        if (!params_.enabled) {
            outMidi.addEvents(inMidi, 0, numSamples, 0);
            if (noteIsDown_ && currentPitch_ >= 0) {
                outMidi.addEvent(juce::MidiMessage::noteOff(1, currentPitch_), 0);
                noteIsDown_ = false;
                currentPitch_ = -1;
            }
            return;
        }

        // Update held-note chord state from incoming MIDI buffer
        for (const auto metadata : inMidi) {
            const auto msg = metadata.getMessage();
            if (msg.isNoteOn()) {
                addHeldNote(msg.getNoteNumber(), msg.getFloatVelocity());
            } else if (msg.isNoteOff()) {
                removeHeldNote(msg.getNoteNumber());
            }
        }

        if (heldCount_ == 0 || !transportPlaying) {
            if (noteIsDown_ && currentPitch_ >= 0) {
                outMidi.addEvent(juce::MidiMessage::noteOff(1, currentPitch_), 0);
                noteIsDown_ = false;
                currentPitch_ = -1;
            }
            if (!transportPlaying) {
                lastStepIndex_ = -1;
            }
            return;
        }

        const double stepLen = std::clamp(params_.rateBeats, 0.0625, 2.0);
        const double gateRatio = std::clamp(static_cast<double>(params_.gate), 0.15, 0.95);
        const int octaves = std::clamp(params_.octaves, 1, 3);

        // Build expanded pitch sequence (max 16 * 3 = 48 notes, stack array zero-alloc)
        std::array<int, 48> seq{};
        int seqLen = 0;
        for (int oct = 0; oct < octaves; ++oct) {
            for (int i = 0; i < heldCount_ && seqLen < 48; ++i) {
                int p = heldPitches_[static_cast<size_t>(i)] + oct * 12;
                if (p <= 127) seq[static_cast<size_t>(seqLen++)] = p;
            }
        }
        if (seqLen == 0) return;

        for (int s = 0; s < numSamples; ++s) {
            const double beat = blockStartBeat + static_cast<double>(s) * beatsPerSample;
            const int64_t stepIdx = static_cast<int64_t>(std::floor(beat / stepLen));
            const double stepFrac = (beat / stepLen) - static_cast<double>(stepIdx);

            // Step trigger
            if (stepIdx != lastStepIndex_) {
                lastStepIndex_ = stepIdx;
                if (noteIsDown_ && currentPitch_ >= 0) {
                    outMidi.addEvent(juce::MidiMessage::noteOff(1, currentPitch_), s);
                    noteIsDown_ = false;
                }

                int pickIdx = 0;
                if (params_.mode == "down") {
                    pickIdx = (seqLen - 1) - static_cast<int>(stepCounter_ % seqLen);
                } else if (params_.mode == "updown" && seqLen > 1) {
                    const int period = (seqLen - 1) * 2;
                    const int pos = static_cast<int>(stepCounter_ % period);
                    pickIdx = (pos < seqLen) ? pos : (period - pos);
                } else {
                    pickIdx = static_cast<int>(stepCounter_ % seqLen);
                }
                ++stepCounter_;

                currentPitch_ = seq[static_cast<size_t>(std::clamp(pickIdx, 0, seqLen - 1))];
                outMidi.addEvent(juce::MidiMessage::noteOn(1, currentPitch_, lastVelocity_), s);
                noteIsDown_ = true;
            } else if (noteIsDown_ && stepFrac >= gateRatio && currentPitch_ >= 0) {
                outMidi.addEvent(juce::MidiMessage::noteOff(1, currentPitch_), s);
                noteIsDown_ = false;
            }
        }
        (void)samplesPerBeat;
    }

private:
    void addHeldNote(int pitch, float vel) {
        lastVelocity_ = std::clamp(vel, 0.1f, 1.0f);
        for (int i = 0; i < heldCount_; ++i) {
            if (heldPitches_[static_cast<size_t>(i)] == pitch) return;
        }
        if (heldCount_ < 16) {
            heldPitches_[static_cast<size_t>(heldCount_++)] = pitch;
            std::sort(heldPitches_.begin(), heldPitches_.begin() + heldCount_);
        }
    }

    void removeHeldNote(int pitch) {
        for (int i = 0; i < heldCount_; ++i) {
            if (heldPitches_[static_cast<size_t>(i)] == pitch) {
                for (int j = i; j + 1 < heldCount_; ++j) {
                    heldPitches_[static_cast<size_t>(j)] = heldPitches_[static_cast<size_t>(j + 1)];
                }
                --heldCount_;
                return;
            }
        }
    }

    ArpeggiatorParams params_;
    std::array<int, 16> heldPitches_{};
    int heldCount_ = 0;
    float lastVelocity_ = 0.85f;
    int64_t lastStepIndex_ = -1;
    uint64_t stepCounter_ = 0;
    int currentPitch_ = -1;
    bool noteIsDown_ = false;
};

} // namespace felix
