#pragma once

#include <string>
#include <vector>
#include <juce_core/juce_core.h>
#include "dsp/PolySynth.h"
#include "dsp/ElectricPianoSynth.h"
#include "dsp/DrumSampler.h"
#include "dsp/MelodicSampler.h"
#include "dsp/ChannelStripFX.h"
#include "dsp/MasterBusProcessor.h"
#include "dsp/MidiArpeggiator.h"
#include "dsp/MidiChordTrigger.h"
#include "dsp/ModulationEngine.h"

namespace felix {

struct MidiNote {
    std::string id;
    int pitch = 60;
    double startBeat = 0.0;
    double lengthBeats = 1.0;
    int velocity = 100;
};

struct AudioTake {
    std::string id;
    std::string name;
    std::string filePath;
    double lengthBeats = 4.0;
    std::vector<float> peaks;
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
    float pitchSemitones = 0.0f; // -12 .. +12 semitones transpose
    float playbackRate = 1.0f;   // 0.5 .. 2.0 speed / warp factor
    bool warpEnabled = false;    // Pitch-preserving granular time-stretch (Ableton Warp / Logic Flex Time!)
    double fadeInBeats = 0.0;    // smooth edge fade-in
    double fadeOutBeats = 0.0;   // smooth edge fade-out
    bool reversed = false;       // Ableton-style instant audio reverse!
    std::vector<float> peaks;
    // Logic Pro-style Take Folders (multiple takes recorded on same section)
    std::vector<AudioTake> takes;
    int activeTakeIndex = 0;
};

// Phase 2 Hybrid Session View slot (Ableton Session View / Logic Live Loops)
struct SessionClipSlot {
    int sceneIndex = 0;
    bool hasClip = false;
    Clip clip;
    std::string state = "empty"; // "empty" | "stopped" | "queued" | "playing"
};

// Phase 3 Automation Lanes (Volume, Pan, Synth Filter Cutoff, Reverb Mix)
struct AutomationPoint {
    std::string id;
    double beat = 0.0;
    float value = 0.0f; // parameter's real unit (e.g. dB, -1..1, Hz, 0..1)
};

struct AutomationLane {
    std::string param = "volumeDb"; // "volumeDb" | "pan" | "cutoffHz" | "reverbMix"
    bool enabled = true;
    std::vector<AutomationPoint> points;
};

struct TempoPoint {
    std::string id;
    double beat = 0.0;
    double bpm = 122.0;
};

struct ArrangementMarker {
    std::string id;
    std::string name = "Section";
    double beat = 0.0;
    std::string color = "#38bdf8";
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
    std::string type = "midi"; // "midi" | "drum" | "audio" | "bus"
    std::string color = "#38bdf8";
    float volumeDb = 0.0f;
    float pan = 0.0f;
    float sendReverb = 0.0f;     // 0.0 .. 1.0 Send A -> Global Studio Reverb Return Bus
    float sendDelay = 0.0f;      // 0.0 .. 1.0 Send B -> Global Tempo Delay Return Bus
    std::string routeToBusId;    // Empty = Master Out, else ID of a "bus" Group Track!
    bool muted = false;
    bool solo = false;
    bool armed = false;
    int inputChannel = 0;        // 0-based hardware input channel (-1 = none)
    bool inputStereo = false;    // false = mono, true = stereo pair
    bool inputMonitor = false;   // live hardware input monitoring
    int outputBus = 0;           // 0 = Master Stereo (1-2), 1..64 = Direct Hardware Out (Virtual Soundcheck)
    std::string instrumentType = "poly_synth"; // "poly_synth" | "electric_piano" | "drum_rack" | "sampler" | "vst3" | "none"
    SynthParams synthParams;
    ElectricPianoParams epianoParams;
    SamplerParams samplerParams;
    ChordTriggerParams chordTrigger;
    ArpeggiatorParams arp;
    ModulationParams modulation;
    std::vector<DrumPadConfig> drumPads;
    ChannelStripParams fx;
    std::vector<PluginSlot> plugins;
    std::vector<Clip> clips;
    std::vector<SessionClipSlot> sessionSlots;
    std::vector<AutomationLane> automation;
    std::string playbackSource = "arrangement"; // "arrangement" | "session"
    int activeSessionScene = -1; // -1 = stopped in session mode, 0..N = playing slot index
};

struct ProjectState {
    std::string name = "Untitled Song";
    double bpm = 122.0;
    bool tempoAutomationEnabled = false;
    std::vector<TempoPoint> tempoPoints;
    int timeSigNum = 4;
    int timeSigDen = 4;
    bool loopEnabled = true;
    double loopStartBeat = 0.0;
    double loopEndBeat = 16.0;
    bool metronomeEnabled = false;
    float masterVolumeDb = -1.5f;
    MasterBusParams masterBus;
    ReturnBusParams returnBus;
    std::vector<std::string> sceneNames = { "1. Intro", "2. Full Groove", "3. Breakdown", "4. Outro" };
    std::vector<ArrangementMarker> markers;
    std::vector<Track> tracks;
};

// Serialization helpers
juce::var projectToVar(const ProjectState& project);
ProjectState projectFromVar(const juce::var& v);

juce::var clipToVar(const Clip& clip);
Clip clipFromVar(const juce::var& v);

// Evaluate automation curve at beat (linear interpolation). Returns false if lane has no points.
bool evaluateAutomationLane(const AutomationLane& lane, double beat, float& outValue);

// Evaluate global tempo map at beat (linear interpolation). Returns project.bpm if disabled/empty.
double evaluateTempoAtBeat(const ProjectState& project, double beat);

// Rich playable starter template (Drums + Bass + Chords + Audio, with Arrangement, Session Scenes & Automation)
ProjectState createStarterProject();

} // namespace felix
