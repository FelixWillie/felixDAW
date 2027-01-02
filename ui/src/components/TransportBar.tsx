import React, { useEffect, useRef, useState } from 'react';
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
  FileMusic,
  Layers,
  Sliders,
  LayoutGrid,
  AlignLeft,
  Undo2,
  Redo2,
  Keyboard,
  BookOpen,
  Radio,
  ChevronDown,
  FolderDown,
  History,
} from 'lucide-react';
import { ProjectState, TelemetryFrame } from '../types/daw';
import sonarLogo from '../assets/sonar-logo.png';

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
  hasAutoBackup: boolean;
  onRecoverAutoBackup: () => void;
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
  const sig = Math.max(1, timeSigNum);
  const bar = Math.floor(safeBeat / sig) + 1;
  const beatInBar = Math.floor(safeBeat % sig) + 1;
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
  hasAutoBackup,
  onRecoverAutoBackup,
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
  const menuWrapRef = useRef<HTMLDivElement | null>(null);
  const [tapFlash, setTapFlash] = useState(false);
  const [openMenu, setOpenMenu] = useState<'none' | 'file' | 'export'>('none');

  useEffect(() => {
    if (openMenu === 'none') return;
    const onDocClick = (e: MouseEvent) => {
      if (menuWrapRef.current && !menuWrapRef.current.contains(e.target as Node)) {
        setOpenMenu('none');
      }
    };
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setOpenMenu('none');
    };
    window.addEventListener('mousedown', onDocClick);
    window.addEventListener('keydown', onKey);
    return () => {
      window.removeEventListener('mousedown', onDocClick);
      window.removeEventListener('keydown', onKey);
    };
  }, [openMenu]);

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

  const runMenuAction = (fn: () => void) => {
    setOpenMenu('none');
    fn();
  };

  return (
    <header className="transport-bar">
      {/* Left: Sonar Brand Mark, Inspector, History, View Mode */}
      <div className="transport-group">
        <div className="brand-pill" title="Sonar — Digital Audio Workstation">
          <img
            src={sonarLogo}
            alt="Sonar"
            width={18}
            height={18}
            style={{ width: 18, height: 18, borderRadius: 4, flexShrink: 0, display: 'block' }}
          />
          <span className="brand-wordmark">SONAR</span>
        </div>

        <button
          className={`studio-btn icon-only ${showInspector ? 'active' : 'subtle'}`}
          onClick={onToggleInspector}
          title="Toggle Track Inspector"
        >
          <Sliders size={13} />
        </button>

        <div className="transport-btn-pair">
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
        </div>

        <div className="view-switcher">
          <button
            className={`view-tab ${activeView === 'arrangement' ? 'active' : ''}`}
            onClick={() => onSetActiveView('arrangement')}
            title="Arrangement Timeline (Tab)"
          >
            <AlignLeft size={12} />
            <span>Arrange</span>
          </button>
          <button
            className={`view-tab ${activeView === 'session' ? 'active' : ''}`}
            onClick={() => onSetActiveView('session')}
            title="Session Clip Launcher (Tab)"
          >
            <LayoutGrid size={12} />
            <span>Session</span>
            {project.tracks.some((t) => t.playbackSource === 'session') && (
              <span className="status-dot" style={{ width: 5, height: 5 }} />
            )}
          </button>
        </div>
      </div>

      {/* Center: Playback Transport + Celestial LCD */}
      <div className="transport-group transport-center-group">
        <div className="transport-btn-pair">
          <button className="studio-btn icon-only" onClick={onRewind} title="Return to Bar 1">
            <SkipBack size={13} />
          </button>
          <button
            className={`studio-btn icon-only ${telemetry.isPlaying ? 'play-active' : ''}`}
            onClick={onPlayToggle}
            title="Play / Pause (Space)"
          >
            <Play size={13} fill={telemetry.isPlaying ? 'currentColor' : 'none'} />
          </button>
          <button className="studio-btn icon-only" onClick={onStop} title="Stop">
            <Square size={12} fill="currentColor" />
          </button>
          <button
            className={`studio-btn ${telemetry.isRecording ? 'record-active rec-pulse' : 'icon-only'}`}
            onClick={onRecordToggle}
            title="Record Armed Tracks (Audio/MIDI)"
          >
            <Circle size={12} fill={telemetry.isRecording ? 'currentColor' : 'none'} />
            {telemetry.isRecording && (
              <span style={{ fontSize: 10, fontWeight: 700 }}>
                {telemetry.activeRecorderCount ?? 0}
              </span>
            )}
          </button>
        </div>

        {/* Refined Studio LCD */}
        <div className="lcd-display">
          <div className="lcd-block">
            <span className="lcd-label">Position</span>
            <span className="lcd-value">
              {formatMusicalTime(telemetry.playheadBeat, project.timeSigNum)}
            </span>
          </div>

          <div className="lcd-divider" />

          <div className="lcd-block">
            <span className="lcd-label">
              BPM {project.tempoAutomationEnabled ? 'AUTO' : ''}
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
                className={`tap-chip ${tapFlash ? 'flash' : ''}`}
                onClick={handleTapTempo}
                title="Tap Tempo: Klik berulang mengikuti ketukan lagu"
              >
                TAP
              </button>
            </div>
          </div>

          <div className="lcd-divider" />

          <div className="lcd-block">
            <span className="lcd-label">Meter</span>
            <select
              className="lcd-meter-select"
              value={`${project.timeSigNum}/${project.timeSigDen}`}
              onChange={(e) => {
                const [n, d] = e.target.value.split('/').map(Number);
                if (n && d) onTimeSignatureChange(n, d);
              }}
              title="Birama Lagu (4/4, 3/4, 6/8, 2/4, 5/4, 7/8)"
            >
              <option value="4/4">4/4</option>
              <option value="3/4">3/4</option>
              <option value="6/8">6/8</option>
              <option value="2/4">2/4</option>
              <option value="5/4">5/4</option>
              <option value="7/8">7/8</option>
            </select>
          </div>
        </div>

        <div className="transport-btn-pair">
          <button
            className={`studio-btn ${project.loopEnabled ? 'loop-active' : 'subtle'}`}
            onClick={onLoopToggle}
            title="Toggle Cycle Loop (L)"
          >
            <Repeat size={13} />
            <span className="btn-label-hide-sm">Loop</span>
          </button>

          <button
            className={`studio-btn ${project.metronomeEnabled ? 'active' : 'subtle'}`}
            onClick={onMetronomeToggle}
            title="Toggle Metronome Click (M)"
          >
            <Volume2 size={13} />
            <span className="btn-label-hide-sm">Click</span>
          </button>

          <button
            className={`studio-btn ${showKeyboard ? 'active' : 'subtle'}`}
            onClick={onToggleKeyboard}
            title="Virtual MIDI Keyboard (Mainkan nada pakai keyboard PC A–K)"
          >
            <Keyboard size={13} />
            <span className="btn-label-hide-sm">Keys</span>
          </button>
        </div>
      </div>

      {/* Right: Unified Studio Menus (I/O, Guide, File ▾, Export ▾) */}
      <div className="transport-group transport-right-group" ref={menuWrapRef}>
        <button
          className="studio-btn subtle"
          style={{ borderColor: 'rgba(110, 231, 183, 0.35)', color: '#a7f3d0' }}
          onClick={onOpenAudioSettings}
          title="Audio Engine & Digital Mixer I/O (ASIO / WASAPI)"
        >
          <Radio size={13} />
          <span>I/O</span>
        </button>

        <button
          className="studio-btn subtle"
          onClick={onOpenTutorial}
          title="Panduan Penggunaan Sonar DAW"
        >
          <BookOpen size={13} />
          <span className="btn-label-hide-sm">Guide</span>
        </button>

        {/* Unified File & Import Menu */}
        <div className="menu-anchor">
          <button
            className={`studio-btn ${openMenu === 'file' ? 'active' : 'subtle'}`}
            onClick={() => setOpenMenu((m) => (m === 'file' ? 'none' : 'file'))}
            title="Project Files & Media Import"
          >
            <FolderOpen size={13} />
            <span>File</span>
            <ChevronDown size={11} />
          </button>

          {openMenu === 'file' && (
            <div className="studio-dropdown">
              <div className="dropdown-section-label">Project</div>
              <button className="dropdown-item" onClick={() => runMenuAction(onLoadProject)}>
                <FolderOpen size={13} />
                <div className="dropdown-item-text">
                  <span>Open Project</span>
                  <small>.fdaw session</small>
                </div>
              </button>
              <button className="dropdown-item" onClick={() => runMenuAction(onSaveProject)}>
                <Save size={13} />
                <div className="dropdown-item-text">
                  <span>Save Project</span>
                  <small>Save as .fdaw</small>
                </div>
              </button>
              {hasAutoBackup && (
                <button className="dropdown-item" onClick={() => runMenuAction(onRecoverAutoBackup)}>
                  <History size={13} color="#fde68a" />
                  <div className="dropdown-item-text">
                    <span>Recover Auto-Backup</span>
                    <small>Pulihkan sesi terakhir</small>
                  </div>
                </button>
              )}
              <div className="dropdown-divider" />
              <div className="dropdown-section-label">Import</div>
              <button className="dropdown-item" onClick={() => runMenuAction(onImportAudio)}>
                <FileAudio size={13} />
                <div className="dropdown-item-text">
                  <span>Import Audio</span>
                  <small>WAV, MP3, FLAC, AIFF</small>
                </div>
              </button>
              <button className="dropdown-item" onClick={() => runMenuAction(onImportMidi)}>
                <FileMusic size={13} />
                <div className="dropdown-item-text">
                  <span>Import MIDI File</span>
                  <small>Standard .mid tracks</small>
                </div>
              </button>
            </div>
          )}
        </div>

        {/* Unified Export Menu */}
        <div className="menu-anchor">
          <button
            className={`studio-btn ${openMenu === 'export' ? 'active' : 'export-primary'}`}
            onClick={() => setOpenMenu((m) => (m === 'export' ? 'none' : 'export'))}
            title="Export Mixdown WAV, Multi-Track Stems, atau MIDI (.mid)"
          >
            <Download size={13} />
            <span>Export</span>
            <ChevronDown size={11} />
          </button>

          {openMenu === 'export' && (
            <div className="studio-dropdown">
              <div className="dropdown-section-label">Render &amp; Export</div>
              <button className="dropdown-item" onClick={() => runMenuAction(onExportWav)}>
                <FolderDown size={13} color="#7dd3fc" />
                <div className="dropdown-item-text">
                  <span>Stereo Mixdown (WAV)</span>
                  <small>24-bit full master render</small>
                </div>
              </button>
              <button className="dropdown-item" onClick={() => runMenuAction(onExportStems)}>
                <Layers size={13} color="#6ee7b7" />
                <div className="dropdown-item-text">
                  <span>Multi-Track Stems</span>
                  <small>Aligned 24-bit WAV per track</small>
                </div>
              </button>
              <div className="dropdown-divider" />
              <button className="dropdown-item" onClick={() => runMenuAction(onExportMidi)}>
                <FileMusic size={13} color="#fde68a" />
                <div className="dropdown-item-text">
                  <span>Export Standard MIDI</span>
                  <small>Type-1 .mid multi-track</small>
                </div>
              </button>
            </div>
          )}
        </div>
      </div>
    </header>
  );
};
