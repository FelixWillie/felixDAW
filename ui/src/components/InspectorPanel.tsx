import React, { useState } from 'react';
import { RefreshCw, ExternalLink, Plus, X, Cpu, Sliders, Waves, Sparkles, HelpCircle, Mic, Scissors } from 'lucide-react';
import {
  ArpeggiatorParams,
  AudioDeviceInfo,
  AvailablePlugin,
  ChannelStripParams,
  ChordTriggerParams,
  Clip,
  CreativeFxParams,
  DRUM_PAD_NAMES,
  DrumPadConfig,
  ElectricPianoParams,
  InstrumentType,
  ModulationParams,
  PitchCorrectionParams,
  SamplerParams,
  SynthParams,
  SynthWaveform,
  TRACK_COLORS,
  Track,
  createDefaultArpParams,
  createDefaultChordTrigger,
  createDefaultCreativeFx,
  createDefaultElectricPianoParams,
  createDefaultModulation,
  createDefaultPitchCorrection,
  createDefaultSamplerParams,
} from '../types/daw';
import { MIXING_PRESETS, SYNTH_PRESETS } from '../data/presets';

const DRUM_GRID_PITCHES = [36, 37, 38, 39, 41, 42, 43, 45, 46, 49, 51, 40];
const KEY_ROOT_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];

interface InspectorPanelProps {
  width?: number;
  track: Track | null;
  allTracks: Track[];
  selectedClip: Clip | null;
  audioDevice: AudioDeviceInfo | null;
  availablePlugins: AvailablePlugin[];
  scanningPlugins: boolean;
  loadingPlugin: boolean;
  onUpdateTrack: (trackId: string, patch: Partial<Track>) => void;
  onUpdateClip: (trackId: string, clipId: string, patch: Partial<Clip>) => void;
  onAuditionNote: (trackId: string, pitch: number, velocity: number, isNoteOn: boolean) => void;
  onLoadDrumPadSample: (trackId: string, pitch: number) => void;
  onClearDrumPadSample: (trackId: string, pitch: number) => void;
  onLoadSamplerFile: (trackId: string) => void;
  onBounceTrack: (trackId: string) => void;
  onSliceClipToDrumRack: (trackId: string, clipId: string) => void;
  onScanVst3: () => void;
  onInsertVst3: (trackId: string, pluginId: string) => void;
  onRemoveVst3: (trackId: string, slotId: string) => void;
  onOpenVst3Editor: (slotId: string, title: string) => void;
  onOpenTutorial: () => void;
  onOpenAudioSettings: () => void;
}

export const InspectorPanel: React.FC<InspectorPanelProps> = ({
  width = 292,
  track,
  allTracks,
  selectedClip,
  audioDevice,
  availablePlugins,
  scanningPlugins,
  loadingPlugin,
  onUpdateTrack,
  onUpdateClip,
  onAuditionNote,
  onLoadDrumPadSample,
  onClearDrumPadSample,
  onLoadSamplerFile,
  onBounceTrack,
  onSliceClipToDrumRack,
  onScanVst3,
  onInsertVst3,
  onRemoveVst3,
  onOpenVst3Editor,
  onOpenTutorial,
  onOpenAudioSettings,
}) => {
  const [selectedPluginId, setSelectedPluginId] = useState<string>('');
  const [selectedPadPitch, setSelectedPadPitch] = useState<number>(36);
  const [inspectorTab, setInspectorTab] = useState<'source' | 'fx' | 'mod'>('source');

  if (!track) {
    return (
      <aside className="inspector-pane" style={{ width }}>
        <div className="inspector-header">
          <span style={{ fontWeight: 700 }}>Track Inspector</span>
        </div>
        <div style={{ padding: 16, color: 'var(--text-muted)' }}>
          Pilih sebuah track untuk mengatur instrumen, efek mixing, atau plugin VST3 lokal.
        </div>
      </aside>
    );
  }

  const updateSynth = (patch: Partial<SynthParams>) => {
    onUpdateTrack(track.id, { synthParams: { ...track.synthParams, ...patch } });
  };

  const updateEpiano = (patch: Partial<ElectricPianoParams>) => {
    const cur = track.epianoParams || createDefaultElectricPianoParams();
    onUpdateTrack(track.id, { epianoParams: { ...cur, ...patch } });
  };

  const updateFx = (patch: Partial<ChannelStripParams>) => {
    onUpdateTrack(track.id, { fx: { ...track.fx, ...patch } });
  };

  const updateArp = (patch: Partial<ArpeggiatorParams>) => {
    const cur = track.arp || createDefaultArpParams();
    onUpdateTrack(track.id, { arp: { ...cur, ...patch } });
  };

  const updateChordTrigger = (patch: Partial<ChordTriggerParams>) => {
    const cur = track.chordTrigger || createDefaultChordTrigger();
    onUpdateTrack(track.id, { chordTrigger: { ...cur, ...patch } });
  };

  const updateModulation = (patch: Partial<ModulationParams>) => {
    const cur = track.modulation || createDefaultModulation();
    onUpdateTrack(track.id, { modulation: { ...cur, ...patch } });
  };

  const updatePitchCorrection = (patch: Partial<PitchCorrectionParams>) => {
    const cur = track.fx.pitchCorrection || createDefaultPitchCorrection();
    updateFx({ pitchCorrection: { ...cur, ...patch } });
  };

  const updateCreativeFx = (patch: Partial<CreativeFxParams>) => {
    const cur = track.fx.creative || createDefaultCreativeFx();
    updateFx({ creative: { ...cur, ...patch } });
  };

  const updateSampler = (patch: Partial<SamplerParams>) => {
    const cur = track.samplerParams || createDefaultSamplerParams();
    onUpdateTrack(track.id, { samplerParams: { ...cur, ...patch } });
  };

  const busTracks = allTracks.filter((t) => t.type === 'bus' && t.id !== track.id);

  const getPadConfig = (pitch: number): DrumPadConfig => {
    const found = track.drumPads?.find((p) => p.pitch === pitch);
    return (
      found || {
        pitch,
        name: DRUM_PAD_NAMES[pitch] || `Pad ${pitch}`,
        samplePath: '',
        gainDb: 0,
        pitchSemitones: 0,
        pan: 0,
        muted: false,
      }
    );
  };

  const updatePadConfig = (pitch: number, patch: Partial<DrumPadConfig>) => {
    const curPads = track.drumPads || [];
    const exists = curPads.some((p) => p.pitch === pitch);
    const base = getPadConfig(pitch);
    const updated: DrumPadConfig = { ...base, ...patch };
    const nextPads = exists
      ? curPads.map((p) => (p.pitch === pitch ? updated : p))
      : [...curPads, updated];
    onUpdateTrack(track.id, { drumPads: nextPads });
  };

  const togglePluginBypass = (slotId: string) => {
    const next = track.plugins.map((p) =>
      p.id === slotId ? { ...p, bypassed: !p.bypassed } : p,
    );
    onUpdateTrack(track.id, { plugins: next });
  };

  const pluginChoice = selectedPluginId || availablePlugins[0]?.pluginId || '';

  const activeFxCount =
    (track.fx.eqEnabled ? 1 : 0) +
    (track.fx.compEnabled ? 1 : 0) +
    (track.fx.delayEnabled ? 1 : 0) +
    (track.fx.reverbEnabled ? 1 : 0) +
    (track.fx.pitchCorrection?.enabled ? 1 : 0) +
    (track.fx.creative?.gateEnabled ? 1 : 0) +
    (track.fx.creative?.deEsserEnabled ? 1 : 0) +
    (track.fx.creative?.satEnabled ? 1 : 0) +
    (track.fx.creative?.chorusEnabled ? 1 : 0);

  const activeModVstCount =
    (track.modulation?.macrosEnabled ? 1 : 0) +
    (track.modulation?.lfoEnabled ? 1 : 0) +
    track.plugins.filter((p) => !p.bypassed).length;

  const busChildren = track.type === 'bus'
    ? allTracks.filter((t) => t.routeToBusId === track.id)
    : [];

  return (
    <aside className="inspector-pane" style={{ width }}>
      {/* Track Header + 8-Color Swatch Picker */}
      <div className="inspector-header" style={{ flexDirection: 'column', alignItems: 'stretch', gap: 6 }}>
        <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 8 }}>
          <div style={{ display: 'flex', alignItems: 'center', gap: 8, minWidth: 0 }}>
            <span
              style={{
                width: 10,
                height: 10,
                borderRadius: 3,
                background: track.color,
                flexShrink: 0,
              }}
            />
            <span
              style={{
                fontWeight: 700,
                fontSize: 13,
                whiteSpace: 'nowrap',
                overflow: 'hidden',
                textOverflow: 'ellipsis',
              }}
            >
              {track.name}
            </span>
          </div>
          <span className="track-type-tag">{track.type}</span>
        </div>

        <div className="color-swatch-row" title="Klik warna untuk ubah warna identifikasi track">
          {TRACK_COLORS.map((col) => (
            <button
              key={col}
              className={`color-swatch-dot ${track.color === col ? 'active' : ''}`}
              style={{ background: col }}
              onClick={() => onUpdateTrack(track.id, { color: col })}
              aria-label={`Color ${col}`}
            />
          ))}
        </div>
      </div>

      {/* 3 Focused Inspector Sub-Tabs (eliminates endless vertical scrolling!) */}
      <div className="inspector-subtabs">
        <button
          className={`inspector-subtab ${inspectorTab === 'source' ? 'active' : ''}`}
          onClick={() => setInspectorTab('source')}
        >
          {track.type === 'audio' ? 'Audio' : track.type === 'bus' ? 'Bus' : 'Instrumen'}
        </button>
        <button
          className={`inspector-subtab ${inspectorTab === 'fx' ? 'active' : ''}`}
          onClick={() => setInspectorTab('fx')}
        >
          FX &amp; Mix
          {activeFxCount > 0 && <span className="inspector-badge">{activeFxCount}</span>}
        </button>
        <button
          className={`inspector-subtab ${inspectorTab === 'mod' ? 'active' : ''}`}
          onClick={() => setInspectorTab('mod')}
        >
          Mod / VST
          {activeModVstCount > 0 && <span className="inspector-badge">{activeModVstCount}</span>}
        </button>
      </div>

      {/* TAB 1: SOURCE / INSTRUMENT / CLIP / ROUTING */}
      {inspectorTab === 'source' && (
      <>
      {track.type === 'bus' && (
        <div className="inspector-section">
          <div className="fx-card">
            <div style={{ fontSize: 11, fontWeight: 700, color: '#fbbf24' }}>
              GROUP / SUBGROUP BUS
            </div>
            <div style={{ fontSize: 10.5, color: 'var(--text-secondary)', lineHeight: 1.45 }}>
              {busChildren.length > 0
                ? `Menerima sinyal dari ${busChildren.length} track: ${busChildren.map((c) => c.name).join(', ')}.`
                : 'Belum ada track yang diarahkan ke Bus ini. Pilih track lain lalu atur "Route To" ke Bus ini!'}
            </div>
            <button
              className="studio-btn active"
              style={{ height: 24, fontSize: 10.5 }}
              onClick={() => setInspectorTab('fx')}
            >
              Buka Efek Bus (EQ / Glue Comp) →
            </button>
          </div>
        </div>
      )}

      {/* Selected Clip Rename Pill (MIDI or Audio) */}
      {selectedClip && (
        <div className="inspector-section" style={{ paddingTop: 7, paddingBottom: 7 }}>
          <div className="param-row" title="Ubah nama clip yang sedang dipilih di Timeline">
            <span className="param-label">Clip Name</span>
            <input
              className="studio-select"
              style={{ flex: 1, minWidth: 0 }}
              value={selectedClip.name}
              onChange={(e) => onUpdateClip(track.id, selectedClip.id, { name: e.target.value })}
            />
          </div>
        </div>
      )}

      {/* Group Bus Routing & Track Bounce / Freeze */}
      {track.type !== 'bus' && (
        <div className="inspector-section" style={{ paddingTop: 7, paddingBottom: 7 }}>
          <div className="param-row" title="Kirim track ini ke Master atau ke Group Bus (mis. Drum Bus / Vocal Bus)">
            <span className="param-label">Route To</span>
            <select
              className="studio-select"
              style={{ flex: 1 }}
              value={track.routeToBusId || ''}
              onChange={(e) => onUpdateTrack(track.id, { routeToBusId: e.target.value })}
            >
              <option value="">Master Stereo Out</option>
              {busTracks.map((b) => (
                <option key={b.id} value={b.id}>
                  → Bus: {b.name}
                </option>
              ))}
            </select>
          </div>
          {track.type !== 'audio' && (
            <button
              className="studio-btn subtle"
              style={{ width: '100%', height: 23, fontSize: 10.5 }}
              onClick={() => onBounceTrack(track.id)}
              title="Render track MIDI/Synth/VST3 ini menjadi Audio WAV baru (Bounce in Place / Freeze)"
            >
              Bounce Track ke Audio WAV
            </button>
          )}
        </div>
      )}

      {/* Ableton-style Audio Clip Warp / Pitch / Fade / Reverse Editor */}
      {selectedClip && selectedClip.kind === 'audio' && (
        <div className="inspector-section">
          <div className="section-title">
            <span style={{ display: 'flex', alignItems: 'center', gap: 5 }}>
              <Scissors size={12} color="#fbbf24" /> Audio Clip: {selectedClip.name}
            </span>
          </div>
          <div className="fx-card">
            <div className="param-row" title="Ubah volume clip (Double-click = reset 0 dB)">
              <span className="param-label">Clip Gain</span>
              <input
                type="range"
                className="studio-range"
                min={-24}
                max={12}
                step={0.5}
                value={selectedClip.gainDb ?? 0}
                onDoubleClick={() => onUpdateClip(track.id, selectedClip.id, { gainDb: 0 })}
                onChange={(e) =>
                  onUpdateClip(track.id, selectedClip.id, { gainDb: Number(e.target.value) })
                }
              />
              <span className="param-value">{(selectedClip.gainDb ?? 0).toFixed(1)}dB</span>
            </div>

            <div className="param-row" title="Naik/turunkan nada audio (Double-click = reset 0 st)">
              <span className="param-label">Transpose</span>
              <input
                type="range"
                className="studio-range"
                min={-12}
                max={12}
                step={1}
                value={selectedClip.pitchSemitones ?? 0}
                onDoubleClick={() => onUpdateClip(track.id, selectedClip.id, { pitchSemitones: 0 })}
                onChange={(e) =>
                  onUpdateClip(track.id, selectedClip.id, { pitchSemitones: Number(e.target.value) })
                }
              />
              <span className="param-value">
                {(selectedClip.pitchSemitones ?? 0) > 0 ? '+' : ''}
                {selectedClip.pitchSemitones ?? 0} st
              </span>
            </div>

            <div className="param-row" title="Kecepatan putar clip audio (Double-click = reset 1.00x)">
              <span className="param-label">Speed / Rate</span>
              <input
                type="range"
                className="studio-range"
                min={0.5}
                max={2.0}
                step={0.05}
                value={selectedClip.playbackRate ?? 1.0}
                onDoubleClick={() => onUpdateClip(track.id, selectedClip.id, { playbackRate: 1.0 })}
                onChange={(e) =>
                  onUpdateClip(track.id, selectedClip.id, { playbackRate: Number(e.target.value) })
                }
              />
              <span className="param-value">{(selectedClip.playbackRate ?? 1.0).toFixed(2)}x</span>
            </div>

            <div className="param-row" title="Fade-in lembut di awal clip agar tidak ada bunyi 'klik'">
              <span className="param-label">Fade In</span>
              <input
                type="range"
                className="studio-range"
                min={0}
                max={4}
                step={0.125}
                value={selectedClip.fadeInBeats ?? 0}
                onChange={(e) =>
                  onUpdateClip(track.id, selectedClip.id, { fadeInBeats: Number(e.target.value) })
                }
              />
              <span className="param-value">{(selectedClip.fadeInBeats ?? 0).toFixed(2)}b</span>
            </div>

            <div className="param-row" title="Fade-out lembut di akhir clip">
              <span className="param-label">Fade Out</span>
              <input
                type="range"
                className="studio-range"
                min={0}
                max={4}
                step={0.125}
                value={selectedClip.fadeOutBeats ?? 0}
                onChange={(e) =>
                  onUpdateClip(track.id, selectedClip.id, { fadeOutBeats: Number(e.target.value) })
                }
              />
              <span className="param-value">{(selectedClip.fadeOutBeats ?? 0).toFixed(2)}b</span>
            </div>

            <div className="param-row" title="Aktifkan Warp agar mengubah Speed tidak mengubah pitch (suara tidak jadi chipmunk!), dan Transpose tidak mengubah tempo!">
              <span className="param-label">Audio Warp</span>
              <button
                className={`toggle-chip ${selectedClip.warpEnabled ? 'on' : ''}`}
                onClick={() =>
                  onUpdateClip(track.id, selectedClip.id, { warpEnabled: !selectedClip.warpEnabled })
                }
              >
                {selectedClip.warpEnabled ? 'WARP ON (Keep Pitch)' : 'VARISPEED'}
              </button>
            </div>

            <div className="param-row" title="Putar audio secara terbalik (efek swell/reverse ala Ableton!)">
              <span className="param-label">Reverse</span>
              <button
                className={`toggle-chip ${selectedClip.reversed ? 'on' : ''}`}
                onClick={() =>
                  onUpdateClip(track.id, selectedClip.id, { reversed: !selectedClip.reversed })
                }
              >
                {selectedClip.reversed ? 'REVERSED' : 'NORMAL'}
              </button>
            </div>

            <button
              className="studio-btn active"
              style={{
                width: '100%',
                height: 25,
                marginTop: 4,
                fontSize: 10.5,
                background: 'rgba(249,115,22,0.18)',
                borderColor: 'rgba(249,115,22,0.65)',
                color: '#fdba74',
              }}
              onClick={() => onSliceClipToDrumRack(track.id, selectedClip.id)}
              title="Ableton-style Transient Slicer: Potong otomatis clip audio berdasarkan pukulan/transien ke pad-pad Drum Rack siap remix!"
            >
              Slice to Drum Rack (Transient Slicer)
            </button>

            {/* Logic Pro-style Take Folder Switcher when multiple takes exist */}
            {selectedClip.takes && selectedClip.takes.length > 1 && (
              <div style={{ display: 'flex', flexDirection: 'column', gap: 5, marginTop: 4, paddingTop: 6, borderTop: '1px solid var(--border-subtle)' }}>
                <span style={{ fontSize: 10, fontWeight: 700, color: '#fbbf24' }}>
                  TAKE FOLDER ({selectedClip.takes.length} Takes)
                </span>
                <div style={{ display: 'flex', flexWrap: 'wrap', gap: 4 }}>
                  {selectedClip.takes.map((tk, idx) => {
                    const isActive = (selectedClip.activeTakeIndex ?? 0) === idx;
                    return (
                      <button
                        key={tk.id}
                        className={`toggle-chip ${isActive ? 'on' : ''}`}
                        onClick={() =>
                          onUpdateClip(track.id, selectedClip.id, {
                            activeTakeIndex: idx,
                            filePath: tk.filePath,
                            peaks: tk.peaks,
                            lengthBeats: tk.lengthBeats,
                          })
                        }
                      >
                        {tk.name}
                      </button>
                    );
                  })}
                </div>
              </div>
            )}
          </div>
        </div>
      )}

      {/* Audio Input / Output Routing (Universal Digital Mixer & Interface) */}
      {track.type === 'audio' && (
        <div className="inspector-section">
          <div className="section-title">
            <span style={{ display: 'flex', alignItems: 'center', gap: 5 }}>
              <Mic size={12} color="#34d399" /> Hardware Mixer I/O
            </span>
            <button
              className="studio-btn subtle"
              style={{ height: 20, padding: '0 6px', fontSize: 10 }}
              onClick={onOpenAudioSettings}
            >
              Setup ASIO
            </button>
          </div>

          <div className="fx-card">
            <div className="param-row">
              <span className="param-label">Input Ch</span>
              <select
                className="studio-select"
                style={{ flex: 1 }}
                value={track.inputChannel}
                onChange={(e) => onUpdateTrack(track.id, { inputChannel: Number(e.target.value) })}
              >
                <option value={-1}>No Input</option>
                {Array.from({
                  length: Math.max(32, audioDevice?.inputChannelNames?.length || 0),
                }).map((_, ch) => {
                  const hwName = audioDevice?.inputChannelNames?.[ch];
                  const pairLabel = track.inputStereo
                    ? `Ch ${ch + 1}-${ch + 2}`
                    : `Ch ${ch + 1}`;
                  return (
                    <option key={ch} value={ch}>
                      {pairLabel} {hwName ? `(${hwName})` : ''}
                    </option>
                  );
                })}
              </select>
            </div>

            <div className="param-row">
              <span className="param-label">Mode</span>
              <div style={{ display: 'flex', gap: 5, flex: 1 }}>
                <button
                  className={`toggle-chip ${!track.inputStereo ? 'on' : ''}`}
                  style={{ flex: 1 }}
                  onClick={() => onUpdateTrack(track.id, { inputStereo: false })}
                >
                  Mono
                </button>
                <button
                  className={`toggle-chip ${track.inputStereo ? 'on' : ''}`}
                  style={{ flex: 1 }}
                  onClick={() => onUpdateTrack(track.id, { inputStereo: true })}
                >
                  Stereo Pair
                </button>
              </div>
            </div>

            <div className="param-row" title="Dengar suara input secara live lewat speaker/headphone (hati-hati feedback jika tanpa headphone)">
              <span className="param-label">Live Monitor</span>
              <button
                className={`toggle-chip ${track.inputMonitor ? 'on' : ''}`}
                onClick={() => onUpdateTrack(track.id, { inputMonitor: !track.inputMonitor })}
              >
                {track.inputMonitor ? 'MONITOR ON' : 'OFF (Safe)'}
              </button>
            </div>

            <div className="param-row" title="Master 1-2 untuk mixing biasa, atau Direct Out Ch 1..32 untuk Virtual Soundcheck balik ke mixer">
              <span className="param-label">Output Bus</span>
              <select
                className="studio-select"
                style={{ flex: 1 }}
                value={track.outputBus}
                onChange={(e) => onUpdateTrack(track.id, { outputBus: Number(e.target.value) })}
              >
                <option value={0}>Master Out (1-2)</option>
                {Array.from({
                  length: Math.max(32, audioDevice?.outputChannelNames?.length || 0),
                }).map((_, ch) => (
                  <option key={ch + 1} value={ch + 1}>
                    Direct Out Ch {ch + 1} (Virtual Soundcheck)
                  </option>
                ))}
              </select>
            </div>

            <div className="param-row">
              <span className="param-label">Record Arm</span>
              <button
                className={`studio-btn ${track.armed ? 'record-active' : 'subtle'}`}
                style={{ height: 22, padding: '0 8px', fontSize: 10.5 }}
                onClick={() => onUpdateTrack(track.id, { armed: !track.armed })}
              >
                {track.armed ? '● ARMED (Siap Rekam)' : 'Arm Track (R)'}
              </button>
            </div>
          </div>
        </div>
      )}

      {/* Instrument Engine Section */}
      {track.type !== 'audio' && track.type !== 'bus' && (
        <div className="inspector-section">
          <div className="section-title">
            <span style={{ display: 'flex', alignItems: 'center', gap: 5 }}>
              <Waves size={12} /> Instrument Engine
            </span>
          </div>

          <select
            className="studio-select"
            value={track.instrumentType}
            onChange={(e) =>
              onUpdateTrack(track.id, { instrumentType: e.target.value as InstrumentType })
            }
          >
            <option value="poly_synth">Sonar Poly Synth (Built-in VA)</option>
            <option value="electric_piano">Sonar FM Electric Piano / Organ</option>
            <option value="drum_rack">Sonar 808/WAV Drum Rack</option>
            <option value="sampler">Sonar Melodic Sampler (Simpler)</option>
            <option value="vst3">Local VST3 Instrument</option>
          </select>

          {track.instrumentType === 'electric_piano' && (() => {
            const ep = track.epianoParams || createDefaultElectricPianoParams();
            return (
              <div className="fx-card">
                <div style={{ fontSize: 10.5, fontWeight: 700, color: '#fde68a' }}>
                  FM ELECTRIC PIANO &amp; ORGAN
                </div>
                <div className="param-row">
                  <span className="param-label">Model</span>
                  <select
                    className="studio-select"
                    style={{ flex: 1 }}
                    value={ep.preset}
                    onChange={(e) =>
                      updateEpiano({ preset: e.target.value as ElectricPianoParams['preset'] })
                    }
                  >
                    <option value="rhodes">Suitcase Rhodes (Warm EP)</option>
                    <option value="wurlitzer">Wurlitzer 200A (Vintage Reed)</option>
                    <option value="fm_bell">DX7 Crystal FM Keys</option>
                    <option value="organ">Tonewheel Drawbar Organ</option>
                  </select>
                </div>
                <div className="param-row">
                  <span className="param-label">Brightness</span>
                  <input
                    type="range"
                    className="studio-range"
                    min={0}
                    max={1}
                    step={0.02}
                    value={ep.brightness}
                    onChange={(e) => updateEpiano({ brightness: Number(e.target.value) })}
                  />
                  <span className="param-value">{Math.round(ep.brightness * 100)}%</span>
                </div>
                <div className="param-row">
                  <span className="param-label">Tine / Click</span>
                  <input
                    type="range"
                    className="studio-range"
                    min={0}
                    max={1}
                    step={0.02}
                    value={ep.tineAmount}
                    onChange={(e) => updateEpiano({ tineAmount: Number(e.target.value) })}
                  />
                  <span className="param-value">{Math.round(ep.tineAmount * 100)}%</span>
                </div>
                <div className="param-row">
                  <span className="param-label">Tremolo</span>
                  <input
                    type="range"
                    className="studio-range"
                    min={0}
                    max={0.95}
                    step={0.02}
                    value={ep.tremoloDepth}
                    onChange={(e) => updateEpiano({ tremoloDepth: Number(e.target.value) })}
                  />
                  <span className="param-value">{Math.round(ep.tremoloDepth * 100)}%</span>
                </div>
                <div className="param-row">
                  <span className="param-label">Trem Rate</span>
                  <input
                    type="range"
                    className="studio-range"
                    min={0.5}
                    max={9}
                    step={0.2}
                    value={ep.tremoloRateHz}
                    onChange={(e) => updateEpiano({ tremoloRateHz: Number(e.target.value) })}
                  />
                  <span className="param-value">{ep.tremoloRateHz.toFixed(1)}Hz</span>
                </div>
                <div className="param-row">
                  <span className="param-label">Release</span>
                  <input
                    type="range"
                    className="studio-range"
                    min={0.05}
                    max={2.0}
                    step={0.05}
                    value={ep.releaseSec}
                    onChange={(e) => updateEpiano({ releaseSec: Number(e.target.value) })}
                  />
                  <span className="param-value">{Math.round(ep.releaseSec * 1000)}ms</span>
                </div>
              </div>
            );
          })()}

          {track.instrumentType === 'sampler' && (
            <div className="fx-card">
              <div style={{ fontSize: 10.5, fontWeight: 700, color: '#38bdf8' }}>
                MELODIC SAMPLER (SIMPLER)
              </div>
              <div style={{ fontSize: 10.5, color: 'var(--text-secondary)' }}>
                Sample:{' '}
                <strong>{track.samplerParams?.sampleName || '(Belum ada sample dimuat)'}</strong>
              </div>
              <button
                className="studio-btn active"
                style={{ width: '100%', height: 25, fontSize: 10.5 }}
                onClick={() => onLoadSamplerFile(track.id)}
              >
                Load Sample WAV/MP3 untuk Dimainkan
              </button>
              <div className="param-row" title="Nada asli sample (default C4 = 60)">
                <span className="param-label">Root Note</span>
                <select
                  className="studio-select"
                  style={{ flex: 1 }}
                  value={track.samplerParams?.rootPitch ?? 60}
                  onChange={(e) => updateSampler({ rootPitch: Number(e.target.value) })}
                >
                  <option value={36}>C2 (36)</option>
                  <option value={48}>C3 (48)</option>
                  <option value={60}>C4 (60 — Default)</option>
                  <option value={72}>C5 (72)</option>
                </select>
              </div>
              <div className="param-row">
                <span className="param-label">Start Trim</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={0.85}
                  step={0.01}
                  value={track.samplerParams?.startNorm ?? 0}
                  onChange={(e) => updateSampler({ startNorm: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round((track.samplerParams?.startNorm ?? 0) * 100)}%</span>
              </div>
              <div className="param-row">
                <span className="param-label">Cutoff</span>
                <input
                  type="range"
                  className="studio-range"
                  min={200}
                  max={16000}
                  step={50}
                  value={track.samplerParams?.cutoffHz ?? 12000}
                  onChange={(e) => updateSampler({ cutoffHz: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.samplerParams?.cutoffHz ?? 12000)}Hz</span>
              </div>
              <div className="param-row">
                <span className="param-label">Release</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0.02}
                  max={2.0}
                  step={0.02}
                  value={track.samplerParams?.releaseSec ?? 0.3}
                  onChange={(e) => updateSampler({ releaseSec: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round((track.samplerParams?.releaseSec ?? 0.3) * 1000)}ms</span>
              </div>
              <div className="param-row">
                <span className="param-label">Loop</span>
                <button
                  className={`toggle-chip ${track.samplerParams?.loopSample ? 'on' : ''}`}
                  onClick={() => updateSampler({ loopSample: !(track.samplerParams?.loopSample ?? false) })}
                >
                  {track.samplerParams?.loopSample ? 'LOOP ON' : 'ONE-SHOT'}
                </button>
              </div>
            </div>
          )}

          {track.instrumentType === 'poly_synth' && (
            <div className="fx-card">
              <div className="param-row">
                <span className="param-label" style={{ display: 'flex', alignItems: 'center', gap: 4 }}>
                  <Sparkles size={11} color="#38bdf8" /> Preset
                </span>
                <select
                  className="studio-select"
                  style={{ flex: 1 }}
                  defaultValue=""
                  onChange={(e) => {
                    const preset = SYNTH_PRESETS.find((p) => p.id === e.target.value);
                    if (preset) onUpdateTrack(track.id, { synthParams: { ...preset.params } });
                  }}
                >
                  <option value="" disabled>
                    Pilih Preset Suara...
                  </option>
                  {SYNTH_PRESETS.map((pr) => (
                    <option key={pr.id} value={pr.id}>
                      {pr.name}
                    </option>
                  ))}
                </select>
              </div>

              <div className="param-row">
                <span className="param-label" title="Bentuk gelombang dasar pembentuk karakter suara">
                  Waveform
                </span>
                <select
                  className="studio-select"
                  style={{ flex: 1 }}
                  value={track.synthParams.waveform}
                  onChange={(e) => updateSynth({ waveform: e.target.value as SynthWaveform })}
                >
                  <option value="saw">Sawtooth (Hangat &amp; Kaya)</option>
                  <option value="square">Square (Tebal &amp; Retro)</option>
                  <option value="triangle">Triangle (Lembut / Keys)</option>
                  <option value="sine">Sine (Halus / Sub Bass)</option>
                </select>
              </div>

              <div className="param-row" title="Filter Lowpass: makin rendah = makin mendem/hangat, makin tinggi = makin cerah">
                <span className="param-label">Cutoff</span>
                <input
                  type="range"
                  className="studio-range"
                  min={120}
                  max={14000}
                  step={20}
                  value={track.synthParams.cutoffHz}
                  onChange={(e) => updateSynth({ cutoffHz: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.synthParams.cutoffHz)} Hz</span>
              </div>

              <div className="param-row" title="Penekanan di titik cutoff filter untuk efek synth elektronik">
                <span className="param-label">Resonance</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={0.88}
                  step={0.02}
                  value={track.synthParams.resonance}
                  onChange={(e) => updateSynth({ resonance: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.synthParams.resonance * 100)}%</span>
              </div>

              <div className="param-row" title="Kecepatan suara muncul setelah nada ditekan (kecil = instan, besar = fade-in)">
                <span className="param-label">Attack</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0.002}
                  max={0.8}
                  step={0.005}
                  value={track.synthParams.attackSec}
                  onChange={(e) => updateSynth({ attackSec: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.synthParams.attackSec * 1000)}ms</span>
              </div>

              <div className="param-row" title="Lama ekor suara setelah nada dilepas">
                <span className="param-label">Release</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0.02}
                  max={2.0}
                  step={0.02}
                  value={track.synthParams.releaseSec}
                  onChange={(e) => updateSynth({ releaseSec: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.synthParams.releaseSec * 1000)}ms</span>
              </div>

              <div className="param-row" title="Sedikit beda nada antar 2 osilator agar suara lebih lebar (supersaw)">
                <span className="param-label">Detune</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={30}
                  step={1}
                  value={track.synthParams.detuneCents}
                  onChange={(e) => updateSynth({ detuneCents: Number(e.target.value) })}
                />
                <span className="param-value">{track.synthParams.detuneCents} ct</span>
              </div>
            </div>
          )}

          {/* Ableton-style 4x3 Custom Sample Drum Rack Pad Grid */}
          {track.instrumentType === 'drum_rack' && (
            <div className="fx-card">
              <div style={{ fontSize: 10.5, fontWeight: 700, color: '#fb7185' }}>
                DRUM RACK PADS (Klik untuk dengar &amp; ganti sample WAV)
              </div>
              <div className="drum-pad-grid">
                {DRUM_GRID_PITCHES.map((pitch) => {
                  const pad = getPadConfig(pitch);
                  const hasSample = Boolean(pad.samplePath);
                  const isSel = selectedPadPitch === pitch;
                  return (
                    <button
                      key={pitch}
                      className={`drum-pad-btn ${isSel ? 'selected' : ''} ${hasSample ? 'custom' : ''}`}
                      onClick={() => {
                        setSelectedPadPitch(pitch);
                        onAuditionNote(track.id, pitch, 0.95, true);
                      }}
                      title={`MIDI ${pitch}: ${pad.name || DRUM_PAD_NAMES[pitch]} ${hasSample ? '(Custom WAV)' : '(808 Synth)'}`}
                    >
                      <span className="drum-pad-name">
                        {pad.name || DRUM_PAD_NAMES[pitch] || `P${pitch}`}
                      </span>
                      <span className="drum-pad-tag">{hasSample ? 'WAV' : '808'}</span>
                    </button>
                  );
                })}
              </div>

              {(() => {
                const pad = getPadConfig(selectedPadPitch);
                return (
                  <div style={{ display: 'flex', flexDirection: 'column', gap: 6, paddingTop: 6, borderTop: '1px solid var(--border-subtle)' }}>
                    <div style={{ display: 'flex', gap: 5 }}>
                      <button
                        className="studio-btn active"
                        style={{ flex: 1, height: 24, fontSize: 10.5 }}
                        onClick={() => onLoadDrumPadSample(track.id, selectedPadPitch)}
                      >
                        Load WAV/MP3 ({DRUM_PAD_NAMES[selectedPadPitch] || selectedPadPitch})
                      </button>
                      {pad.samplePath && (
                        <button
                          className="studio-btn subtle danger"
                          style={{ height: 24, fontSize: 10 }}
                          onClick={() => onClearDrumPadSample(track.id, selectedPadPitch)}
                          title="Kembalikan pad ke 808 Synth bawaan"
                        >
                          Reset 808
                        </button>
                      )}
                    </div>
                    <div className="param-row">
                      <span className="param-label">Pad Tune</span>
                      <input
                        type="range"
                        className="studio-range"
                        min={-12}
                        max={12}
                        step={1}
                        value={pad.pitchSemitones}
                        onChange={(e) =>
                          updatePadConfig(selectedPadPitch, { pitchSemitones: Number(e.target.value) })
                        }
                      />
                      <span className="param-value">{pad.pitchSemitones} st</span>
                    </div>
                    <div className="param-row">
                      <span className="param-label">Pad Gain</span>
                      <input
                        type="range"
                        className="studio-range"
                        min={-24}
                        max={12}
                        step={0.5}
                        value={pad.gainDb}
                        onChange={(e) =>
                          updatePadConfig(selectedPadPitch, { gainDb: Number(e.target.value) })
                        }
                      />
                      <span className="param-value">{pad.gainDb.toFixed(1)}dB</span>
                    </div>
                  </div>
                );
              })()}
            </div>
          )}

          {/* MIDI FX: Real-Time 1-Key Chord Trigger (Logic Chord Trigger / Ableton Chord) */}
          {track.type === 'midi' && (
            <div className="fx-card">
              <div className="fx-card-head">
                <span style={{ fontWeight: 600, fontSize: 11.5, color: '#93c5fd' }}>
                  1-Key Chord Trigger
                </span>
                <button
                  className={`toggle-chip ${track.chordTrigger?.enabled ? 'on' : ''}`}
                  onClick={() =>
                    updateChordTrigger({ enabled: !(track.chordTrigger?.enabled ?? false) })
                  }
                >
                  {track.chordTrigger?.enabled ? 'ON' : 'OFF'}
                </button>
              </div>
              {track.chordTrigger?.enabled && (
                <>
                  <div className="param-row" title="Tekan 1 tuts keyboard langsung berbunyi chord penuh! Mode Diatonic otomatis memilih Major/Minor sesuai tangga nada lagu.">
                    <span className="param-label">Chord</span>
                    <select
                      className="studio-select"
                      style={{ flex: 1 }}
                      value={track.chordTrigger.preset}
                      onChange={(e) =>
                        updateChordTrigger({
                          preset: e.target.value as ChordTriggerParams['preset'],
                        })
                      }
                    >
                      <option value="diatonic_triad">Diatonic Triad (Anti Fals!)</option>
                      <option value="diatonic_7th">Diatonic 7th (Jazz/Lo-Fi)</option>
                      <option value="major">Major Triad</option>
                      <option value="minor">Minor Triad</option>
                      <option value="maj7">Major 7th</option>
                      <option value="min7">Minor 7th</option>
                      <option value="sus2">Sus2 (Pop/Worship)</option>
                      <option value="sus4">Sus4</option>
                      <option value="power5">Power Chord (5th)</option>
                      <option value="octave">Octave Stack</option>
                    </select>
                  </div>
                  {(track.chordTrigger.preset === 'diatonic_triad' ||
                    track.chordTrigger.preset === 'diatonic_7th') && (
                    <div className="param-row">
                      <span className="param-label">Song Key</span>
                      <select
                        className="studio-select"
                        style={{ width: 58 }}
                        value={track.chordTrigger.scaleRoot}
                        onChange={(e) =>
                          updateChordTrigger({ scaleRoot: Number(e.target.value) })
                        }
                      >
                        {KEY_ROOT_NAMES.map((kn, i) => (
                          <option key={kn} value={i}>
                            {kn}
                          </option>
                        ))}
                      </select>
                      <select
                        className="studio-select"
                        style={{ flex: 1 }}
                        value={track.chordTrigger.scaleMode}
                        onChange={(e) =>
                          updateChordTrigger({
                            scaleMode: e.target.value as 'major' | 'minor',
                          })
                        }
                      >
                        <option value="major">Major</option>
                        <option value="minor">Minor</option>
                      </select>
                    </div>
                  )}
                  <div className="param-row">
                    <span className="param-label">Inversion</span>
                    <input
                      type="range"
                      className="studio-range"
                      min={0}
                      max={2}
                      step={1}
                      value={track.chordTrigger.inversion}
                      onChange={(e) =>
                        updateChordTrigger({ inversion: Number(e.target.value) })
                      }
                    />
                    <span className="param-value">{track.chordTrigger.inversion}</span>
                  </div>
                </>
              )}
            </div>
          )}

          {/* MIDI FX: Real-Time Arpeggiator (Ableton Arp / Logic Arpeggiator) */}
          {track.type === 'midi' && (
            <div className="fx-card">
              <div className="fx-card-head">
                <span style={{ fontWeight: 600, fontSize: 11.5 }}>MIDI Arpeggiator</span>
                <button
                  className={`toggle-chip ${track.arp?.enabled ? 'on' : ''}`}
                  onClick={() => updateArp({ enabled: !(track.arp?.enabled ?? false) })}
                >
                  {track.arp?.enabled ? 'ON' : 'OFF'}
                </button>
              </div>
              {track.arp?.enabled && (
                <>
                  <div className="param-row">
                    <span className="param-label">Pattern</span>
                    <select
                      className="studio-select"
                      style={{ flex: 1 }}
                      value={track.arp.mode}
                      onChange={(e) =>
                        updateArp({ mode: e.target.value as 'up' | 'down' | 'updown' })
                      }
                    >
                      <option value="up">Up (Naik)</option>
                      <option value="down">Down (Turun)</option>
                      <option value="updown">Up-Down (Bolak-Balik)</option>
                    </select>
                  </div>
                  <div className="param-row">
                    <span className="param-label">Rate</span>
                    <select
                      className="studio-select"
                      style={{ flex: 1 }}
                      value={track.arp.rateBeats}
                      onChange={(e) => updateArp({ rateBeats: Number(e.target.value) })}
                    >
                      <option value={0.5}>1/8 Note</option>
                      <option value={0.25}>1/16 Note</option>
                      <option value={0.125}>1/32 Note (Cepat)</option>
                      <option value={1.0}>1/4 Note</option>
                    </select>
                  </div>
                  <div className="param-row">
                    <span className="param-label">Octaves</span>
                    <input
                      type="range"
                      className="studio-range"
                      min={1}
                      max={3}
                      step={1}
                      value={track.arp.octaves}
                      onChange={(e) => updateArp({ octaves: Number(e.target.value) })}
                    />
                    <span className="param-value">{track.arp.octaves} oct</span>
                  </div>
                  <div className="param-row">
                    <span className="param-label">Gate</span>
                    <input
                      type="range"
                      className="studio-range"
                      min={0.2}
                      max={0.95}
                      step={0.05}
                      value={track.arp.gate}
                      onChange={(e) => updateArp({ gate: Number(e.target.value) })}
                    />
                    <span className="param-value">{Math.round(track.arp.gate * 100)}%</span>
                  </div>
                </>
              )}
            </div>
          )}
        </div>
      )}
      </>
      )}

      {/* TAB 3: MODULATION (MACROS / LFO) & LOCAL VST3 PLUGINS */}
      {inspectorTab === 'mod' && (
      <>
      {/* Local VST3 Plugin Host Section */}
      <div className="inspector-section">
        <div className="section-title">
          <span style={{ display: 'flex', alignItems: 'center', gap: 5 }}>
            <Cpu size={12} /> Local VST3 Plugins
          </span>
          <div style={{ display: 'flex', gap: 4 }}>
            <button
              className="studio-btn subtle icon-only"
              style={{ width: 22, height: 22 }}
              onClick={onOpenTutorial}
              title="Cara menggunakan Splice / Melodyne / VST3"
            >
              <HelpCircle size={12} />
            </button>
            <button
              className="studio-btn subtle"
              style={{ height: 22, padding: '0 7px', fontSize: 10.5 }}
              onClick={onScanVst3}
              disabled={scanningPlugins}
            >
              <RefreshCw size={11} className={scanningPlugins ? 'spin' : ''} />
              {scanningPlugins ? 'Scanning...' : 'Scan VST3'}
            </button>
          </div>
        </div>

        <select
          className="studio-select"
          value={pluginChoice}
          onChange={(e) => setSelectedPluginId(e.target.value)}
        >
          {availablePlugins.length === 0 ? (
            <option value="">Klik "Scan VST3" untuk cari plugin di PC</option>
          ) : (
            availablePlugins.map((pl) => (
              <option key={pl.pluginId} value={pl.pluginId}>
                [{pl.isInstrument ? 'INST' : 'FX'}] {pl.name} ({pl.manufacturer})
              </option>
            ))
          )}
        </select>

        <button
          className="studio-btn active"
          style={{ width: '100%', height: 28 }}
          disabled={!pluginChoice || loadingPlugin}
          onClick={() => pluginChoice && onInsertVst3(track.id, pluginChoice)}
        >
          <Plus size={13} />
          {loadingPlugin ? 'Loading Plugin & Opening UI...' : 'Load ke Track & Buka UI'}
        </button>

        {availablePlugins.length > 0 && track.plugins.length === 0 && (
          <div className="helper-hint-box">
            <strong>Tips VST3:</strong> Pilih plugin di atas lalu klik{' '}
            <strong>Load ke Track &amp; Buka UI</strong>. Plugin FX seperti <em>Splice Bridge</em>{' '}
            &amp; <em>Melodyne</em> otomatis tersinkron ke tempo BPM saat Play!
          </div>
        )}

        {track.plugins.length > 0 && (
          <div style={{ display: 'flex', flexDirection: 'column', gap: 6 }}>
            {track.plugins.map((slot) => (
              <div
                key={slot.id}
                className="plugin-slot-item"
                style={{ flexDirection: 'column', alignItems: 'stretch', gap: 6 }}
              >
                <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 6 }}>
                  <div style={{ minWidth: 0, flex: 1 }}>
                    <div className="plugin-slot-name">{slot.name}</div>
                    <div style={{ fontSize: 9.5, color: 'var(--text-muted)' }}>
                      {slot.isInstrument ? 'VST3 Instrument' : 'VST3 Audio FX'} • {slot.manufacturer}
                    </div>
                  </div>
                  <span className={slot.bypassed ? 'status-badge-warn' : 'status-badge-ok'}>
                    {slot.bypassed ? 'BYP' : 'ACTIVE'}
                  </span>
                </div>

                <div style={{ display: 'flex', gap: 5 }}>
                  <button
                    className="studio-btn active"
                    style={{ flex: 1, height: 23, fontSize: 10.5 }}
                    onClick={() => onOpenVst3Editor(slot.id, `${track.name} — ${slot.name}`)}
                  >
                    <ExternalLink size={11} /> Open UI
                  </button>
                  <button
                    className={`toggle-chip ${!slot.bypassed ? 'on' : ''}`}
                    style={{ padding: '0 8px' }}
                    onClick={() => togglePluginBypass(slot.id)}
                  >
                    {slot.bypassed ? 'OFF' : 'ON'}
                  </button>
                  <button
                    className="studio-btn subtle danger icon-only"
                    style={{ width: 23, height: 23 }}
                    onClick={() => onRemoveVst3(track.id, slot.id)}
                    title="Hapus plugin dari track"
                  >
                    <X size={11} />
                  </button>
                </div>
              </div>
            ))}
          </div>
        )}
      </div>

      {/* v0.8 Modulation Engine: Tempo-Synced LFO + 4 Ableton-Style Macro Knobs */}
      <div className="inspector-section">
        <div className="section-title">
          <span style={{ display: 'flex', alignItems: 'center', gap: 5 }}>
            <Sparkles size={12} color="#c084fc" /> Modulation &amp; Rack Macros
          </span>
        </div>

        {/* 4 Macro Knobs */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5, color: '#e9d5ff' }}>
              4 Macro Knobs (Quick Shape)
            </span>
            <button
              className={`toggle-chip ${track.modulation?.macrosEnabled ? 'on' : ''}`}
              onClick={() =>
                updateModulation({ macrosEnabled: !(track.modulation?.macrosEnabled ?? false) })
              }
            >
              {track.modulation?.macrosEnabled ? 'ON' : 'OFF'}
            </button>
          </div>
          {track.modulation?.macrosEnabled && (
            <>
              <div className="param-row" title="Macro 1 Tone (Double-click = reset 50%)">
                <span className="param-label">M1 Tone</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={1}
                  step={0.02}
                  value={track.modulation.macroTone}
                  onDoubleClick={() => updateModulation({ macroTone: 0.5 })}
                  onChange={(e) => updateModulation({ macroTone: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.modulation.macroTone * 100)}%</span>
              </div>
              <div className="param-row" title="Macro 2 Space: Tambah kedalaman Reverb & Delay otomatis dalam 1 putaran">
                <span className="param-label">M2 Space</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={1}
                  step={0.02}
                  value={track.modulation.macroSpace}
                  onChange={(e) => updateModulation({ macroSpace: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.modulation.macroSpace * 100)}%</span>
              </div>
              <div className="param-row" title="Macro 3 Punch: Padatkan dinamika (Compressor) + tambah bobot bass">
                <span className="param-label">M3 Punch</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={1}
                  step={0.02}
                  value={track.modulation.macroPunch}
                  onChange={(e) => updateModulation({ macroPunch: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.modulation.macroPunch * 100)}%</span>
              </div>
              <div className="param-row" title="Macro 4 Motion: Hidupkan gerakan modulasi LFO otomatis mengikuti tempo">
                <span className="param-label">M4 Motion</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={1}
                  step={0.02}
                  value={track.modulation.macroMotion}
                  onChange={(e) => updateModulation({ macroMotion: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.modulation.macroMotion * 100)}%</span>
              </div>
            </>
          )}
        </div>

        {/* Tempo-Synced LFO */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5 }}>Tempo-Synced LFO</span>
            <button
              className={`toggle-chip ${track.modulation?.lfoEnabled ? 'on' : ''}`}
              onClick={() =>
                updateModulation({ lfoEnabled: !(track.modulation?.lfoEnabled ?? false) })
              }
            >
              {track.modulation?.lfoEnabled ? 'ON' : 'OFF'}
            </button>
          </div>
          {track.modulation?.lfoEnabled && (
            <>
              <div className="param-row">
                <span className="param-label">Target</span>
                <select
                  className="studio-select"
                  style={{ flex: 1 }}
                  value={track.modulation.lfoTarget}
                  onChange={(e) =>
                    updateModulation({
                      lfoTarget: e.target.value as ModulationParams['lfoTarget'],
                    })
                  }
                >
                  <option value="cutoff">Synth Filter Cutoff (Wobble)</option>
                  <option value="pan">Auto-Pan (Kiri-Kanan)</option>
                  <option value="volume">Tremolo / Rhythmic Gate</option>
                  <option value="eqMid">Mid EQ Sweep (Wah)</option>
                </select>
              </div>
              <div className="param-row">
                <span className="param-label">Shape</span>
                <select
                  className="studio-select"
                  style={{ flex: 1 }}
                  value={track.modulation.lfoWaveform}
                  onChange={(e) =>
                    updateModulation({
                      lfoWaveform: e.target.value as ModulationParams['lfoWaveform'],
                    })
                  }
                >
                  <option value="sine">Sine (Halus)</option>
                  <option value="triangle">Triangle (Linear)</option>
                  <option value="saw">Saw (Ramp Naik)</option>
                  <option value="square">Square (Trance Gate)</option>
                  <option value="random">Sample &amp; Hold (Acak)</option>
                </select>
              </div>
              <div className="param-row">
                <span className="param-label">Sync Rate</span>
                <select
                  className="studio-select"
                  style={{ flex: 1 }}
                  value={track.modulation.lfoRateBeats}
                  onChange={(e) =>
                    updateModulation({ lfoRateBeats: Number(e.target.value) })
                  }
                >
                  <option value={0.25}>1/16 Note (Cepat)</option>
                  <option value={0.5}>1/8 Note</option>
                  <option value={1.0}>1/4 Note (1 Beat)</option>
                  <option value={2.0}>1/2 Note (2 Beats)</option>
                  <option value={4.0}>1 Bar (4 Beats)</option>
                  <option value={8.0}>2 Bars (Pelan)</option>
                </select>
              </div>
              <div className="param-row">
                <span className="param-label">Depth</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={1}
                  step={0.02}
                  value={track.modulation.lfoDepth}
                  onChange={(e) => updateModulation({ lfoDepth: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.modulation.lfoDepth * 100)}%</span>
              </div>
            </>
          )}
        </div>
      </div>
      </>
      )}

      {/* TAB 2: CHANNEL STRIP FX & MIXING */}
      {inspectorTab === 'fx' && (
      <div className="inspector-section">
        <div className="section-title">
          <span style={{ display: 'flex', alignItems: 'center', gap: 5 }}>
            <Sliders size={12} /> Channel Strip Mixing
          </span>
        </div>

        {/* v0.9 Studio Noise Gate (first in chain: cleans mic bleed & room hum) */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5, color: '#a7f3d0' }}>
              Noise Gate
            </span>
            <button
              className={`toggle-chip ${track.fx.creative?.gateEnabled ? 'on' : ''}`}
              onClick={() =>
                updateCreativeFx({ gateEnabled: !(track.fx.creative?.gateEnabled ?? false) })
              }
            >
              {track.fx.creative?.gateEnabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {track.fx.creative?.gateEnabled && (
            <>
              <div className="param-row" title="Batas suara minimum agar gate terbuka (suara bocor/AC di bawah nilai ini otomatis dibungkam)">
                <span className="param-label">Threshold</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-65}
                  max={-6}
                  step={1}
                  value={track.fx.creative.gateThresholdDb}
                  onChange={(e) => updateCreativeFx({ gateThresholdDb: Number(e.target.value) })}
                />
                <span className="param-value">{track.fx.creative.gateThresholdDb}dB</span>
              </div>
              <div className="param-row" title="Kecepatan gate menutup kembali setelah penyanyi/instrumen berhenti">
                <span className="param-label">Release</span>
                <input
                  type="range"
                  className="studio-range"
                  min={15}
                  max={400}
                  step={5}
                  value={track.fx.creative.gateReleaseMs}
                  onChange={(e) => updateCreativeFx({ gateReleaseMs: Number(e.target.value) })}
                />
                <span className="param-value">{track.fx.creative.gateReleaseMs}ms</span>
              </div>
            </>
          )}
        </div>

        {/* v0.8 Built-in Real-Time Vocal Pitch Correction (Auto-Tune DSP) */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5, color: '#38bdf8' }}>
              Vocal Pitch Correct (Auto-Tune)
            </span>
            <button
              className={`toggle-chip ${track.fx.pitchCorrection?.enabled ? 'on' : ''}`}
              onClick={() =>
                updatePitchCorrection({
                  enabled: !(track.fx.pitchCorrection?.enabled ?? false),
                })
              }
            >
              {track.fx.pitchCorrection?.enabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {track.fx.pitchCorrection?.enabled && (
            <>
              <div className="param-row" title="Pilih kunci lagu (Key & Scale) agar vokal yang sedikit fals otomatis ditarik tepat ke nada yang benar!">
                <span className="param-label">Key / Scale</span>
                <select
                  className="studio-select"
                  style={{ width: 56 }}
                  value={track.fx.pitchCorrection.keyRoot}
                  onChange={(e) =>
                    updatePitchCorrection({ keyRoot: Number(e.target.value) })
                  }
                >
                  {KEY_ROOT_NAMES.map((kn, i) => (
                    <option key={kn} value={i}>
                      {kn}
                    </option>
                  ))}
                </select>
                <select
                  className="studio-select"
                  style={{ flex: 1 }}
                  value={track.fx.pitchCorrection.scale}
                  onChange={(e) =>
                    updatePitchCorrection({
                      scale: e.target.value as PitchCorrectionParams['scale'],
                    })
                  }
                >
                  <option value="major">Major</option>
                  <option value="minor">Minor</option>
                  <option value="pent_major">Pentatonic Maj</option>
                  <option value="pent_minor">Pentatonic Min</option>
                  <option value="chromatic">Chromatic (All)</option>
                </select>
              </div>
              <div className="param-row" title="1–10ms = keras/modern pop (T-Pain); 35–90ms = halus & natural">
                <span className="param-label">Retune</span>
                <input
                  type="range"
                  className="studio-range"
                  min={1}
                  max={120}
                  step={1}
                  value={track.fx.pitchCorrection.retuneSpeedMs}
                  onChange={(e) =>
                    updatePitchCorrection({ retuneSpeedMs: Number(e.target.value) })
                  }
                />
                <span className="param-value">{Math.round(track.fx.pitchCorrection.retuneSpeedMs)}ms</span>
              </div>
              <div className="param-row" title="Kekuatan koreksi nada (100% = ketat ke tangga nada, 60% = lebih santai)">
                <span className="param-label">Strength</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={1}
                  step={0.05}
                  value={track.fx.pitchCorrection.amount}
                  onChange={(e) =>
                    updatePitchCorrection({ amount: Number(e.target.value) })
                  }
                />
                <span className="param-value">{Math.round(track.fx.pitchCorrection.amount * 100)}%</span>
              </div>
              <div className="param-row" title="Dry/Wet Mix (100% = full pitch corrected)">
                <span className="param-label">Mix</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={1}
                  step={0.05}
                  value={track.fx.pitchCorrection.mix}
                  onChange={(e) => updatePitchCorrection({ mix: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.fx.pitchCorrection.mix * 100)}%</span>
              </div>
            </>
          )}
        </div>

        {/* v0.9 Vocal De-Esser (Split-Band Sibilance Tamer) */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5, color: '#bae6fd' }}>
              Vocal De-Esser
            </span>
            <button
              className={`toggle-chip ${track.fx.creative?.deEsserEnabled ? 'on' : ''}`}
              onClick={() =>
                updateCreativeFx({ deEsserEnabled: !(track.fx.creative?.deEsserEnabled ?? false) })
              }
            >
              {track.fx.creative?.deEsserEnabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {track.fx.creative?.deEsserEnabled && (
            <>
              <div className="param-row" title="Frekuensi desis huruf 'S / SH' pada vokal (umumnya 5500–7500 Hz)">
                <span className="param-label">Freq</span>
                <input
                  type="range"
                  className="studio-range"
                  min={4000}
                  max={10000}
                  step={100}
                  value={track.fx.creative.deEsserFreqHz}
                  onChange={(e) => updateCreativeFx({ deEsserFreqHz: Number(e.target.value) })}
                />
                <span className="param-value">{(track.fx.creative.deEsserFreqHz / 1000).toFixed(1)}k</span>
              </div>
              <div className="param-row" title="Ambang batas desis yang mulai dijinakkan">
                <span className="param-label">Threshold</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-36}
                  max={0}
                  step={1}
                  value={track.fx.creative.deEsserThresholdDb}
                  onChange={(e) => updateCreativeFx({ deEsserThresholdDb: Number(e.target.value) })}
                />
                <span className="param-value">{track.fx.creative.deEsserThresholdDb}dB</span>
              </div>
              <div className="param-row" title="Kekuatan pengurangan suara desis tajam">
                <span className="param-label">Amount</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={1}
                  step={0.05}
                  value={track.fx.creative.deEsserAmount}
                  onChange={(e) => updateCreativeFx({ deEsserAmount: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.fx.creative.deEsserAmount * 100)}%</span>
              </div>
            </>
          )}
        </div>

        <select
          className="studio-select"
          defaultValue=""
          onChange={(e) => {
            const preset = MIXING_PRESETS.find((p) => p.id === e.target.value);
            if (preset) onUpdateTrack(track.id, { fx: { ...preset.fx } });
          }}
          title="Preset mixing 1-klik untuk pemula"
        >
          <option value="" disabled>
            Mixing Preset...
          </option>
          {MIXING_PRESETS.map((mp) => (
            <option key={mp.id} value={mp.id}>
              {mp.name}
            </option>
          ))}
        </select>

        {/* 3-Band EQ */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5 }}>3-Band EQ</span>
            <button
              className={`toggle-chip ${track.fx.eqEnabled ? 'on' : ''}`}
              onClick={() => updateFx({ eqEnabled: !track.fx.eqEnabled })}
            >
              {track.fx.eqEnabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {track.fx.eqEnabled && (
            <>
              <div className="param-row" title="Bass / bobot suara (Double-click = reset 0 dB)">
                <span className="param-label">Low 120Hz</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-12}
                  max={12}
                  step={0.5}
                  value={track.fx.eqLowDb}
                  onDoubleClick={() => updateFx({ eqLowDb: 0 })}
                  onChange={(e) => updateFx({ eqLowDb: Number(e.target.value) })}
                />
                <span className="param-value">{track.fx.eqLowDb.toFixed(1)}dB</span>
              </div>
              <div className="param-row" title="Tubuh suara (Double-click = reset 0 dB)">
                <span className="param-label">Mid 1.2k</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-12}
                  max={12}
                  step={0.5}
                  value={track.fx.eqMidDb}
                  onDoubleClick={() => updateFx({ eqMidDb: 0 })}
                  onChange={(e) => updateFx({ eqMidDb: Number(e.target.value) })}
                />
                <span className="param-value">{track.fx.eqMidDb.toFixed(1)}dB</span>
              </div>
              <div className="param-row" title="Kilau & kecerahan suara (Double-click = reset 0 dB)">
                <span className="param-label">High 6k</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-12}
                  max={12}
                  step={0.5}
                  value={track.fx.eqHighDb}
                  onDoubleClick={() => updateFx({ eqHighDb: 0 })}
                  onChange={(e) => updateFx({ eqHighDb: Number(e.target.value) })}
                />
                <span className="param-value">{track.fx.eqHighDb.toFixed(1)}dB</span>
              </div>
            </>
          )}
        </div>

        {/* v0.9 Analog Tape / Tube Saturation */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5, color: '#fdba74' }}>
              Tape Saturation
            </span>
            <button
              className={`toggle-chip ${track.fx.creative?.satEnabled ? 'on' : ''}`}
              onClick={() =>
                updateCreativeFx({ satEnabled: !(track.fx.creative?.satEnabled ?? false) })
              }
            >
              {track.fx.creative?.satEnabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {track.fx.creative?.satEnabled && (
            <>
              <div className="param-row" title="Kehangatan harmonik analog ala pita kaset/tabung (bagus untuk Bass, Drum Bus, Vokal)">
                <span className="param-label">Drive</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={1}
                  step={0.02}
                  value={track.fx.creative.satDrive}
                  onChange={(e) => updateCreativeFx({ satDrive: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.fx.creative.satDrive * 100)}%</span>
              </div>
              <div className="param-row" title="Campuran paralel antara sinyal bersih dan sinyal saturasi hangat">
                <span className="param-label">Mix</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={1}
                  step={0.02}
                  value={track.fx.creative.satMix}
                  onChange={(e) => updateCreativeFx({ satMix: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.fx.creative.satMix * 100)}%</span>
              </div>
            </>
          )}
        </div>

        {/* Compressor */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5 }}>Compressor</span>
            <button
              className={`toggle-chip ${track.fx.compEnabled ? 'on' : ''}`}
              onClick={() => updateFx({ compEnabled: !track.fx.compEnabled })}
            >
              {track.fx.compEnabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {track.fx.compEnabled && (
            <>
              <div className="param-row" title="Ambang batas: suara di atas nilai ini akan mulai diratakan">
                <span className="param-label">Threshold</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-36}
                  max={0}
                  step={1}
                  value={track.fx.compThresholdDb}
                  onChange={(e) => updateFx({ compThresholdDb: Number(e.target.value) })}
                />
                <span className="param-value">{track.fx.compThresholdDb}dB</span>
              </div>
              <div className="param-row" title="Kekuatan penekanan dinamika (3:1 halus, 6:1 padat)">
                <span className="param-label">Ratio</span>
                <input
                  type="range"
                  className="studio-range"
                  min={1}
                  max={12}
                  step={0.5}
                  value={track.fx.compRatio}
                  onChange={(e) => updateFx({ compRatio: Number(e.target.value) })}
                />
                <span className="param-value">{track.fx.compRatio}:1</span>
              </div>
              <div className="param-row" title="Sidechain Compression: Pilih track Kick/Drum agar track ini otomatis memompa (ducking) setiap kali Kick berbunyi!">
                <span className="param-label" style={{ color: track.fx.compSidechainTrackId ? '#c084fc' : undefined }}>
                  Sidechain
                </span>
                <select
                  className="studio-select"
                  style={{ flex: 1 }}
                  value={track.fx.compSidechainTrackId || ''}
                  onChange={(e) => updateFx({ compSidechainTrackId: e.target.value })}
                >
                  <option value="">Off (Self Compress)</option>
                  {allTracks
                    .filter((other) => other.id !== track.id)
                    .map((other) => (
                      <option key={other.id} value={other.id}>
                        Key: {other.name}
                      </option>
                    ))}
                </select>
              </div>
            </>
          )}
        </div>

        {/* v0.9 Stereo Analog Chorus / Flanger */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5, color: '#c4b5fd' }}>
              Stereo Chorus / Flanger
            </span>
            <button
              className={`toggle-chip ${track.fx.creative?.chorusEnabled ? 'on' : ''}`}
              onClick={() =>
                updateCreativeFx({ chorusEnabled: !(track.fx.creative?.chorusEnabled ?? false) })
              }
            >
              {track.fx.creative?.chorusEnabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {track.fx.creative?.chorusEnabled && (
            <>
              <div className="param-row" title="Kecepatan goyangan modulasi stereo (0.4–1.2 Hz untuk Chorus lebar)">
                <span className="param-label">Rate</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0.1}
                  max={5.0}
                  step={0.05}
                  value={track.fx.creative.chorusRateHz}
                  onChange={(e) => updateCreativeFx({ chorusRateHz: Number(e.target.value) })}
                />
                <span className="param-value">{track.fx.creative.chorusRateHz.toFixed(2)}Hz</span>
              </div>
              <div className="param-row" title="1–2 ms = efek Flanger metalik; 4–9 ms = Stereo Chorus tebal ala Roland Juno!">
                <span className="param-label">Depth</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0.5}
                  max={12.0}
                  step={0.2}
                  value={track.fx.creative.chorusDepthMs}
                  onChange={(e) => updateCreativeFx({ chorusDepthMs: Number(e.target.value) })}
                />
                <span className="param-value">{track.fx.creative.chorusDepthMs.toFixed(1)}ms</span>
              </div>
              <div className="param-row" title="Kadar pelebaran stereo chorus">
                <span className="param-label">Mix</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={0.85}
                  step={0.02}
                  value={track.fx.creative.chorusMix}
                  onChange={(e) => updateCreativeFx({ chorusMix: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.fx.creative.chorusMix * 100)}%</span>
              </div>
            </>
          )}
        </div>

        {/* Tempo-Synced Delay */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5 }}>Ping-Pong Delay</span>
            <button
              className={`toggle-chip ${track.fx.delayEnabled ? 'on' : ''}`}
              onClick={() => updateFx({ delayEnabled: !track.fx.delayEnabled })}
            >
              {track.fx.delayEnabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {track.fx.delayEnabled && (
            <>
              <div className="param-row">
                <span className="param-label">Time</span>
                <select
                  className="studio-select"
                  style={{ flex: 1 }}
                  value={track.fx.delayTimeBeats}
                  onChange={(e) => updateFx({ delayTimeBeats: Number(e.target.value) })}
                >
                  <option value={0.25}>1/16 Note</option>
                  <option value={0.5}>1/8 Note</option>
                  <option value={0.75}>Dotted 1/8</option>
                  <option value={1.0}>1/4 Note</option>
                </select>
              </div>
              <div className="param-row" title="Seberapa banyak pantulan gema berulang">
                <span className="param-label">Feedback</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={0.85}
                  step={0.02}
                  value={track.fx.delayFeedback}
                  onChange={(e) => updateFx({ delayFeedback: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.fx.delayFeedback * 100)}%</span>
              </div>
              <div className="param-row" title="Kadar efek gema dicampur dengan suara asli">
                <span className="param-label">Mix</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={0.8}
                  step={0.02}
                  value={track.fx.delayMix}
                  onChange={(e) => updateFx({ delayMix: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.fx.delayMix * 100)}%</span>
              </div>
            </>
          )}
        </div>

        {/* Algorithmic Reverb */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11.5 }}>Studio Reverb</span>
            <button
              className={`toggle-chip ${track.fx.reverbEnabled ? 'on' : ''}`}
              onClick={() => updateFx({ reverbEnabled: !track.fx.reverbEnabled })}
            >
              {track.fx.reverbEnabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {track.fx.reverbEnabled && (
            <>
              <div className="param-row" title="Ukuran ruangan pantulan (kecil = kamar, besar = hall megah)">
                <span className="param-label">Room Size</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0.1}
                  max={0.98}
                  step={0.02}
                  value={track.fx.reverbRoomSize}
                  onChange={(e) => updateFx({ reverbRoomSize: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.fx.reverbRoomSize * 100)}%</span>
              </div>
              <div className="param-row" title="Jumlah reverb (pemula: jaga di kisaran 15–30% agar tetap jernih)">
                <span className="param-label">Mix</span>
                <input
                  type="range"
                  className="studio-range"
                  min={0}
                  max={0.85}
                  step={0.02}
                  value={track.fx.reverbMix}
                  onChange={(e) => updateFx({ reverbMix: Number(e.target.value) })}
                />
                <span className="param-value">{Math.round(track.fx.reverbMix * 100)}%</span>
              </div>
            </>
          )}
        </div>
      </div>
      )}
    </aside>
  );
};
