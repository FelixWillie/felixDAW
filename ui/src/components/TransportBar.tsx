import React, { useRef, useState } from 'react';
import {
  Play,
  Square,
  SkipBack,
  Repeat,
  Circle,
  Volume2,
  FolderOpen,
  Save,
  Download,
  FileAudio,
  Sliders,
  LayoutGrid,
  AlignLeft,
  Undo2,
  Redo2,
  Keyboard,
  BookOpen,
  Radio,
} from 'lucide-react';
import { ProjectState, TelemetryFrame } from '../types/daw';

interface TransportBarProps {
  project: ProjectState;
  telemetry: TelemetryFrame;
  activeView: 'arrangement' | 'session';
  onSetActiveView: (v: 'arrangement' | 'session') => void;
  onPlayToggle: () => void;
  onStop: () => void;
  onRewind: () => void;
  onRecordToggle: () => void;
  onLoopToggle: () => void;
  onMetronomeToggle: () => void;
  onBpmChange: (bpm: number) => void;
  onTimeSignatureChange: (num: number, den: number) => void;
  onImportAudio: () => void;
  onImportMidi: () => void;
  onExportMidi: () => void;
  onSaveProject: () => void;
  onLoadProject: () => void;
  onExportWav: () => void;
  onExportStems: () => void;
  showInspector: boolean;
  onToggleInspector: () => void;
  showKeyboard: boolean;
  onToggleKeyboard: () => void;
  canUndo: boolean;
  canRedo: boolean;
  onUndo: () => void;
  onRedo: () => void;
  onOpenTutorial: () => void;
  onOpenAudioSettings: () => void;
}

function formatMusicalTime(beat: number, timeSigNum: number): string {
  const safeBeat = Math.max(0, beat);
  const bar = Math.floor(safeBeat / timeSigNum) + 1;
  const beatInBar = Math.floor(safeBeat % timeSigNum) + 1;
  const ticks = Math.floor((safeBeat - Math.floor(safeBeat)) * 100);
  return `${String(bar).padStart(3, '0')}:${beatInBar}:${String(ticks).padStart(2, '0')}`;
}

export const TransportBar: React.FC<TransportBarProps> = ({
  project,
  telemetry,
  activeView,
  onSetActiveView,
  onPlayToggle,
  onStop,
  onRewind,
  onRecordToggle,
  onLoopToggle,
  onMetronomeToggle,
  onBpmChange,
  onTimeSignatureChange,
  onImportAudio,
  onImportMidi,
  onExportMidi,
  onSaveProject,
  onLoadProject,
  onExportWav,
  onExportStems,
  showInspector,
  onToggleInspector,
  showKeyboard,
  onToggleKeyboard,
  canUndo,
  canRedo,
  onUndo,
  onRedo,
  onOpenTutorial,
  onOpenAudioSettings,
}) => {
  const tapTimesRef = useRef<number[]>([]);
  const [tapFlash, setTapFlash] = useState(false);

  const handleTapTempo = () => {
    const now = performance.now();
    const prev = tapTimesRef.current;
    const recent = prev.length > 0 && now - prev[prev.length - 1] > 2200 ? [] : prev;
    const next = [...recent, now].slice(-5);
    tapTimesRef.current = next;
    setTapFlash(true);
    setTimeout(() => setTapFlash(false), 120);

    if (next.length >= 2) {
      let sum = 0;
      for (let i = 1; i < next.length; i++) sum += next[i] - next[i - 1];
      const avgMs = sum / (next.length - 1);
      if (avgMs > 180 && avgMs < 2100) {
        const computedBpm = Math.round(60000 / avgMs);
        onBpmChange(Math.min(300, Math.max(30, computedBpm)));
      }
    }
  };

  const liveBpm = project.tempoAutomationEnabled
    ? Math.round(telemetry.currentBpm ?? project.bpm)
    : Math.round(project.bpm);

  return (
    <header className="transport-bar">
      {/* Left: Brand, Inspector, Undo/Redo, View Toggle */}
      <div className="transport-group">
        <div className="brand-pill">
          <span className="brand-dot" />
          <span>FELIX DAW</span>
        </div>

        <button
          className={`studio-btn ${showInspector ? 'active' : ''}`}
          onClick={onToggleInspector}
          title="Toggle Track Inspector"
        >
          <Sliders size={13} />
          Inspector
        </button>

        <button
          className="studio-btn subtle icon-only"
          disabled={!canUndo}
          onClick={onUndo}
          title="Undo (Ctrl+Z)"
        >
          <Undo2 size={13} />
        </button>
        <button
          className="studio-btn subtle icon-only"
          disabled={!canRedo}
          onClick={onRedo}
          title="Redo (Ctrl+Y)"
        >
          <Redo2 size={13} />
        </button>

        <div className="view-switcher">
          <button
            className={`view-tab ${activeView === 'arrangement' ? 'active' : ''}`}
            onClick={() => onSetActiveView('arrangement')}
          >
            <AlignLeft size={12} />
            Arrangement
          </button>
          <button
            className={`view-tab ${activeView === 'session' ? 'active' : ''}`}
            onClick={() => onSetActiveView('session')}
            title="Ableton-style Hybrid Session Clip Launcher"
          >
            <LayoutGrid size={12} />
            Session
            {project.tracks.some((t) => t.playbackSource === 'session') && (
              <span className="status-dot" style={{ width: 6, height: 6 }} />
            )}
          </button>
        </div>
      </div>

      {/* Center: Transport Controls + LCD */}
      <div className="transport-group" style={{ gap: 6 }}>
        <button className="studio-btn icon-only" onClick={onRewind} title="Return to Bar 1">
          <SkipBack size={14} />
        </button>
        <button
          className={`studio-btn icon-only ${telemetry.isPlaying ? 'play-active' : ''}`}
          onClick={onPlayToggle}
          title="Play / Pause (Space)"
        >
          <Play size={14} fill={telemetry.isPlaying ? 'currentColor' : 'none'} />
        </button>
        <button className="studio-btn icon-only" onClick={onStop} title="Stop">
          <Square size={13} fill="currentColor" />
        </button>
        <button
          className={`studio-btn ${telemetry.isRecording ? 'record-active rec-pulse' : 'icon-only'}`}
          onClick={onRecordToggle}
          title="Rekam Multitrack Audio dari semua track yang di-Arm (R)"
        >
          <Circle size={13} fill={telemetry.isRecording ? 'currentColor' : 'none'} />
          {telemetry.isRecording && (
            <span style={{ fontSize: 10.5, fontWeight: 700 }}>
              REC ({telemetry.activeRecorderCount ?? 0})
            </span>
          )}
        </button>

        {/* Logic-style LCD Display */}
        <div className="lcd-display">
          <div className="lcd-block">
            <span className="lcd-label">Bar : Beat : Tick</span>
            <span className="lcd-value">
              {formatMusicalTime(telemetry.playheadBeat, project.timeSigNum)}
            </span>
          </div>

          <div className="lcd-divider" />

          <div className="lcd-block">
            <span className="lcd-label">
              BPM {project.tempoAutomationEnabled ? '• AUTO' : ''}
            </span>
            <div style={{ display: 'flex', alignItems: 'center', gap: 4 }}>
              <input
                type="number"
                className="lcd-input"
                min={30}
                max={300}
                step={1}
                value={liveBpm}
                onChange={(e) => {
                  const v = Number(e.target.value);
                  if (!Number.isNaN(v)) onBpmChange(Math.min(300, Math.max(30, v)));
                }}
              />
              <button
                className={`studio-btn subtle ${tapFlash ? 'active' : ''}`}
                style={{ height: 19, padding: '0 5px', fontSize: 9.5 }}
                onClick={handleTapTempo}
                title="Klik berulang mengikuti ketukan lagu untuk mendeteksi BPM secara otomatis (Tap Tempo)!"
              >
                TAP
              </button>
            </div>
          </div>

          <div className="lcd-divider" />

          <div className="lcd-block">
            <span className="lcd-label">Sig</span>
            <select
              className="studio-select"
              style={{
                height: 20,
                padding: '0 4px',
                fontSize: 11,
                fontFamily: 'var(--font-mono)',
                fontWeight: 700,
                color: '#93c5fd',
                background: 'transparent',
                border: 'none',
              }}
              value={`${project.timeSigNum}/${project.timeSigDen}`}
              onChange={(e) => {
                const [n, d] = e.target.value.split('/').map(Number);
                if (n && d) onTimeSignatureChange(n, d);
              }}
              title="Ubah Birama Lagu (4/4 Pop/Rock, 3/4 Waltz, 6/8 Ballad/Worship, 5/4 & 7/8 Prog)"
            >
              <option value="4/4" style={{ background: '#161921' }}>4/4</option>
              <option value="3/4" style={{ background: '#161921' }}>3/4</option>
              <option value="6/8" style={{ background: '#161921' }}>6/8</option>
              <option value="2/4" style={{ background: '#161921' }}>2/4</option>
              <option value="5/4" style={{ background: '#161921' }}>5/4</option>
              <option value="7/8" style={{ background: '#161921' }}>7/8</option>
            </select>
          </div>
        </div>

        <button
          className={`studio-btn ${project.loopEnabled ? 'loop-active' : ''}`}
          onClick={onLoopToggle}
          title="Toggle Cycle Loop (L)"
        >
          <Repeat size={13} />
          Loop
        </button>

        <button
          className={`studio-btn ${project.metronomeEnabled ? 'active' : ''}`}
          onClick={onMetronomeToggle}
          title="Toggle Metronome Click (M)"
        >
          <Volume2 size={13} />
          Click
        </button>

        <button
          className={`studio-btn ${showKeyboard ? 'active' : ''}`}
          onClick={onToggleKeyboard}
          title="Toggle Virtual MIDI Keyboard (Mainkan nada pakai keyboard PC A-K!)"
        >
          <Keyboard size={13} />
          Keys
        </button>
      </div>

      {/* Right: Mixer I/O, Guide & File Actions */}
      <div className="transport-group">
        <button
          className="studio-btn"
          style={{ borderColor: 'rgba(52,211,153,0.55)', color: '#6ee7b7' }}
          onClick={onOpenAudioSettings}
          title="Pengaturan ASIO / WASAPI Digital Mixer (SQ-5, X32, M32, TF, Focusrite, dll.) & Template Live"
        >
          <Radio size={13} />
          Mixer I/O
        </button>
        <button
          className="studio-btn"
          style={{ borderColor: 'rgba(129,140,248,0.55)', color: '#c7d2fe' }}
          onClick={onOpenTutorial}
          title="Buka Panduan Pemula DAW, Mixing & VST3"
        >
          <BookOpen size={13} />
          Panduan
        </button>
        <button className="studio-btn" onClick={onImportAudio} title="Import WAV/MP3/FLAC">
          <FileAudio size={13} />
          Audio
        </button>
        <button className="studio-btn subtle" onClick={onImportMidi} title="Import File MIDI Standar (.mid)">
          +MID
        </button>
        <button className="studio-btn subtle" onClick={onExportMidi} title="Export Proyek ke File MIDI (.mid)">
          .MID
        </button>
        <button className="studio-btn subtle icon-only" onClick={onLoadProject} title="Open .fdaw Project">
          <FolderOpen size={13} />
        </button>
        <button className="studio-btn subtle icon-only" onClick={onSaveProject} title="Save .fdaw Project">
          <Save size={13} />
        </button>
        <button className="studio-btn active" onClick={onExportWav} title="Render 24-bit WAV Mixdown">
          <Download size={13} />
          WAV
        </button>
        <button
          className="studio-btn subtle"
          style={{ borderColor: 'rgba(56,189,248,0.45)', color: '#7dd3fc' }}
          onClick={onExportStems}
          title="Export Multi-Track Stems: Render semua track/bus ke file WAV 24-bit terpisah dalam 1 folder!"
        >
          Stems
        </button>
      </div>
    </header>
  );
};
