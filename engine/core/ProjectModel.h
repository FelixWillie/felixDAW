#pragma once

#include <string>
#include <vector>
#include <juce_core/juce_core.h>
#include "dsp/PolySynth.h"
#include "dsp/ChannelStripFX.h"

namespace felix {

struct MidiNote {
    std::string id;
    int pitch = 60;
    double startBeat = 0.0;
    double lengthBeats = 1.0;
    int velocity = 100;
};

struct Clip {
    std::string id;
    std::string kind = "midi"; // "midi" | "audio"
    std::string name = "Clip";
    double startBeat = 0.0;
    double lengthBeats = 4.0;
    std::string color;
    // MIDI
    std::vector<MidiNote> notes;
    // Audio
    std::string filePath;
    double offsetBeats = 0.0;
    float gainDb = 0.0f;
    std::vector<float> peaks;
};

// Hybrid-ready Session View slot (Phase 2: Ableton Session View / Logic Live Loops)
struct SessionClipSlot {
    int sceneIndex = 0;
    bool hasClip = false;
    Clip clip;
    std::string state = "empty"; // "empty" | "stopped" | "queued" | "playing"
};

struct PluginSlot {
    std::string id;
    std::string pluginId;       // JUCE PluginDescription::createIdentifierString()
    std::string name;
    std::string manufacturer;
    std::string format = "VST3";
    bool isInstrument = false;
    bool bypassed = false;
    bool hasEditor = true;
    bool loaded = false;
    std::string stateBase64;
};

struct Track {
    std::string id;
    std::string name = "Track";
    std::string type = "midi"; // "midi" | "drum" | "audio"
    std::string color = "#38bdf8";
    float volumeDb = 0.0f;
    float pan = 0.0f;
    bool muted = false;
    bool solo = false;
    bool armed = false;
    int inputChannel = 0;        // 0-based hardware input channel (-1 = none)
    bool inputStereo = false;    // false = mono (inputChannel), true = stereo pair (inputChannel, inputChannel+1)
    bool inputMonitor = false;   // live input monitoring through track FX/mixer
    int outputBus = 0;           // 0 = Master Stereo (1-2), 1..64 = Direct Hardware Out (Virtual Soundcheck)
    std::string instrumentType = "poly_synth"; // "poly_synth" | "drum_rack" | "vst3" | "none"
    SynthParams synthParams;
    ChannelStripParams fx;
    std::vector<PluginSlot> plugins;
    std::vector<Clip> clips;
    std::vector<SessionClipSlot> sessionSlots;
    std::string playbackSource = "arrangement"; // "arrangement" | "session"
};

struct ProjectState {
    std::string name = "Untitled Song";
    double bpm = 122.0;
    int timeSigNum = 4;
    int timeSigDen = 4;
    bool loopEnabled = true;
    double loopStartBeat = 0.0;
    double loopEndBeat = 16.0;
    bool metronomeEnabled = false;
    float masterVolumeDb = -1.5f;
    std::vector<Track> tracks;
};

// Serialization helpers
juce::var projectToVar(const ProjectState& project);
ProjectState projectFromVar(const juce::var& v);

juce::var clipToVar(const Clip& clip);
Clip clipFromVar(const juce::var& v);

// Rich playable starter template (Drums + Bass + Chords)
ProjectState createStarterProject();

} // namespace felix
