# Felix DAW

Personal Hybrid Desktop DAW inspired by **Logic Pro** and **Ableton Live**, built with a real-time **C++20 + JUCE 9** audio engine and a **React + TypeScript + HTML5 Canvas** studio UI embedded via **WebView2**.

## Architecture

- **`engine/` (C++20 + JUCE 9.0.7)**:
  - `core/AudioEngine`: Real-time WASAPI/Windows Audio mixer, zero-allocation audio callback, lock-free live MIDI audition FIFO, WAV/MP3/FLAC/OGG audio clip loader, offline 24-bit WAV exporter.
  - `core/ProjectModel`: Hybrid-ready data model (`Arrangement Clips` + `SessionClipSlot` / `playbackSource` prepared for Phase 2 Session View) + `.fdaw` JSON serialization.
  - `core/TransportEngine`: Sample-accurate Play/Stop/Loop/Seek, BPM, Time Signature, and Metronome click generator.
  - `dsp/PolySynth`: 16-voice PolyBLEP virtual analog synthesizer with dual detuned oscillators, SVF resonant lowpass filter, and ADSR envelope.
  - `dsp/DrumSampler`: Synthesized 808/909 Drum Rack with choke groups.
  - `dsp/ChannelStripFX`: Per-track 3-Band EQ, Compressor, Tempo-Synced Ping-Pong Delay, and Studio Reverb.
  - `hosting/PluginHostManager`: Local **VST3** scanner (`C:\Program Files\Common Files\VST3`), track instrument/FX loader, and native floating VST3 editor window host.
  - `bridge/WebViewBridge`: JUCE 9 `WebBrowserComponent` (WebView2 static linking) with async native RPC and 30Hz telemetry streaming.
- **`ui/` (React 19 + TypeScript + Vite + HTML5 Canvas)**:
  - Transport Bar with Logic-style LCD, Loop/Metronome, Import Audio, Save/Load `.fdaw`, Export WAV.
  - High-DPI Canvas **Arrangement Timeline** (clip move, edge trim, MIDI preview, Audio waveform, Split/Duplicate/Delete, Zoom/Snap).
  - High-DPI Canvas **Piano Roll** (audible piano keyboard, Drum Rack pad labels, click-to-draw, drag move/resize, right-click delete).
  - **Track Inspector** (Poly Synth controls, Local VST3 Scanner & Inserts, Channel Strip FX) + **Mixer Console** with dual stereo peak meters.

## Build & Run (Windows)

```powershell
# 1. Build React UI
cd D:\Felix_DAW\ui
npm run build

# 2. Configure & Build C++ Desktop App (Release)
cd D:\Felix_DAW
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel

# 3. Launch Felix DAW
.\build\FelixDAW_artefacts\Release\Felix DAW.exe
```

### Live UI Hot-Reload Mode (Optional for UI development)
```powershell
# Terminal 1: start Vite dev server
cd D:\Felix_DAW\ui
npm run dev

# Terminal 2: launch Felix DAW pointing at Vite
$env:FELIX_DEV_URL="http://localhost:5173"
.\build\FelixDAW_artefacts\Release\"Felix DAW.exe"
```
