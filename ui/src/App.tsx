import React, { useCallback, useEffect, useRef, useState } from 'react';
import { Music, Sliders, Activity, AudioWaveform, ChevronDown, ChevronUp } from 'lucide-react';
import {
  ArrangementMarker,
  AudioDeviceInfo,
  AutomationParam,
  AutomationPoint,
  AvailablePlugin,
  Clip,
  MasterBusParams,
  MidiNote,
  ParametricEqParams,
  ProjectState,
  ReturnBusParams,
  TRACK_COLORS,
  TelemetryFrame,
  TempoPoint,
  Track,
  TrackType,
  createDefaultChannelStrip,
  createDefaultElectricPianoParams,
  createDefaultMasterBus,
  createDefaultReturnBus,
  createDefaultSamplerParams,
  createDefaultSynthParams,
} from './types/daw';
import { juceBridge } from './bridge/juceBridge';
import { TransportBar } from './components/TransportBar';
import { TrackList } from './components/TrackList';
import { ArrangementTimeline } from './components/ArrangementTimeline';
import { SessionView } from './components/SessionView';
import { PianoRoll } from './components/PianoRoll';
import { MixerView } from './components/MixerView';
import { SpectrumMasterView } from './components/SpectrumMasterView';
import { ParametricEqView } from './components/ParametricEqView';
import { InspectorPanel } from './components/InspectorPanel';
import { VirtualKeyboard } from './components/VirtualKeyboard';
import { TutorialModal } from './components/TutorialModal';
import { AudioSettingsModal, LiveMixerTemplateId } from './components/AudioSettingsModal';

const INITIAL_TELEMETRY: TelemetryFrame = {
  isPlaying: false,
  isRecording: false,
  playheadBeat: 0,
  recordStartBeat: 0,
  cpuLoad: 0,
  sampleRate: 48000,
  bufferSize: 512,
  deviceName: 'Initializing Audio Engine...',
  numActiveInputs: 0,
  numActiveOutputs: 2,
  activeRecorderCount: 0,
  connectedMidiInputs: 0,
  masterPeakL: 0,
  masterPeakR: 0,
  inputPeaks: [],
  trackPeaks: {},
};

const MAX_UNDO_HISTORY = 40;

function makeLiveAudioTrack(
  index: number,
  name: string,
  inputChannel: number,
  inputStereo = false,
  armed = true,
): Track {
  return {
    id: `trk_live_${Date.now()}_${index}`,
    name,
    type: 'audio',
    color: TRACK_COLORS[index % TRACK_COLORS.length],
    volumeDb: 0,
    pan: 0,
    muted: false,
    solo: false,
    armed,
    inputChannel,
    inputStereo,
    inputMonitor: false,
    outputBus: 0,
    instrumentType: 'none',
    synthParams: createDefaultSynthParams(),
    fx: createDefaultChannelStrip(),
    plugins: [],
    clips: [],
    sessionSlots: [0, 1, 2, 3].map((s) => ({ sceneIndex: s, clip: null, state: 'empty' })),
    automation: [],
    playbackSource: 'arrangement',
    activeSessionScene: -1,
  };
}

function buildLiveMixerTemplateTracks(templateId: LiveMixerTemplateId): Track[] {
  if (templateId === 'stereo_2ch') {
    return [
      makeLiveAudioTrack(0, 'Vocal / Mic 1', 0, false, true),
      makeLiveAudioTrack(1, 'Guitar / Line 2', 1, false, true),
    ];
  }
  if (templateId === 'band_8ch') {
    const names = [
      ['Kick', 0, false],
      ['Snare', 1, false],
      ['Drum OH', 2, false],
      ['Bass DI', 3, false],
      ['Guitar', 4, false],
      ['Keys Stereo', 5, true],
      ['Vocal Lead', 7, false],
    ] as const;
    return names.map(([n, ch, st], i) => makeLiveAudioTrack(i, n, ch, st, true));
  }
  if (templateId === 'band_16ch') {
    const names = [
      ['01 Kick', 0, false],
      ['02 Snare', 1, false],
      ['03 Hi-Hat', 2, false],
      ['04 Tom 1', 3, false],
      ['05 Floor Tom', 4, false],
      ['06 Drum OH L/R', 5, true],
      ['07 Bass DI', 7, false],
      ['08 Electric Gtr', 8, false],
      ['09 Acoustic Gtr', 9, false],
      ['10 Keys L/R', 10, true],
      ['11 Synth/Seq L/R', 12, true],
      ['12 Vocal Lead', 14, false],
      ['13 Vocal BGV', 15, false],
    ] as const;
    return names.map(([n, ch, st], i) => makeLiveAudioTrack(i, n, ch, st, true));
  }
  const labels = [
    '01 Kick In', '02 Kick Out', '03 Snare Top', '04 Snare Btm',
    '05 Hi-Hat', '06 Rack Tom 1', '07 Rack Tom 2', '08 Floor Tom',
    '09 OH Left', '10 OH Right', '11 Bass DI', '12 Bass Amp',
    '13 Electric Gtr 1', '14 Electric Gtr 2', '15 Acoustic Gtr', '16 Keys L',
    '17 Keys R', '18 Synth L', '19 Synth R', '20 Tracks/Click L',
    '21 Tracks/Click R', '22 Percussion 1', '23 Percussion 2', '24 Sax/Brass',
    '25 Vocal Lead 1', '26 Vocal Lead 2', '27 BGV 1', '28 BGV 2',
    '29 BGV 3', '30 Host / MC', '31 Ambience L', '32 Ambience R',
  ];
  return labels.map((n, i) => makeLiveAudioTrack(i, n, i, false, true));
}

export const App: React.FC = () => {
  const [project, setProject] = useState<ProjectState | null>(null);
  const [undoStack, setUndoStack] = useState<ProjectState[]>([]);
  const [redoStack, setRedoStack] = useState<ProjectState[]>([]);

  const [telemetry, setTelemetry] = useState<TelemetryFrame>(INITIAL_TELEMETRY);
  const [availablePlugins, setAvailablePlugins] = useState<AvailablePlugin[]>([]);
  const [audioDevice, setAudioDevice] = useState<AudioDeviceInfo | null>(null);
  const [scanningPlugins, setScanningPlugins] = useState(false);
  const [loadingPlugin, setLoadingPlugin] = useState(false);

  const [selectedTrackId, setSelectedTrackId] = useState<string | null>(null);
  const [selectedClipId, setSelectedClipId] = useState<string | null>(null);
  const [selectedSessionSlot, setSelectedSessionSlot] = useState<{ trackId: string; sceneIndex: number } | null>(null);
  const [timelineScrollTop, setTimelineScrollTop] = useState(0);
  const [activeView, setActiveView] = useState<'arrangement' | 'session'>('arrangement');
  const [dockTab, setDockTab] = useState<'pianoroll' | 'mixer' | 'eq' | 'master'>('pianoroll');
  const [showInspector, setShowInspector] = useState(true);
  const [inspectorWidth, setInspectorWidth] = useState(292);
  const [dockHeight, setDockHeight] = useState(312);
  const [dockCollapsed, setDockCollapsed] = useState(false);
  const [draggingSplit, setDraggingSplit] = useState<'none' | 'inspector' | 'dock'>('none');
  const [showTempoLane, setShowTempoLane] = useState(false);
  const [showKeyboard, setShowKeyboard] = useState(false);
  const [showTutorial, setShowTutorial] = useState(false);
  const [showAudioSettings, setShowAudioSettings] = useState(false);
  const [hasAutoBackup, setHasAutoBackup] = useState(false);
  const [isDirty, setIsDirty] = useState(false);
  const [toast, setToast] = useState<string | null>(null);

  const isPlayingRef = useRef(false);
  isPlayingRef.current = telemetry.isPlaying;
  const lastTrackUndoAtRef = useRef<number>(0);
  const shortcutActionsRef = useRef<{
    save: () => void;
    duplicateClip: () => void;
    deleteClip: () => void;
    recordToggle: () => void;
  }>({
    save: () => {},
    duplicateClip: () => {},
    deleteClip: () => {},
    recordToggle: () => {},
  });

  const notify = useCallback((msg: string) => {
    setToast(msg);
    setTimeout(() => {
      setToast((curr) => (curr === msg ? null : curr));
    }, 3800);
  }, []);

  useEffect(() => {
    juceBridge.getInitialState().then((res) => {
      setProject(res.project);
      setAvailablePlugins(res.plugins || []);
      setAudioDevice(res.audioDevice || null);
      setHasAutoBackup(Boolean(res.hasAutoBackup));
      if (res.project.tracks.length > 0) {
        setSelectedTrackId(res.project.tracks[0].id);
        if (res.project.tracks[0].clips.length > 0) {
          setSelectedClipId(res.project.tracks[0].clips[0].id);
        }
      }
    });

    const unsubTelemetry = juceBridge.onTelemetry((frame) => {
      setTelemetry(frame);
    });
    const unsubProj = juceBridge.onProjectUpdated((updatedProj) => {
      setProject(updatedProj);
      notify('Rekaman selesai & otomatis masuk ke Arrangement Timeline!');
    });

    return () => {
      unsubTelemetry();
      unsubProj();
    };
  }, [notify]);

  // Keep C++ per-track FFT spectrum analyzer locked onto currently selected track!
  useEffect(() => {
    if (selectedTrackId) {
      juceBridge.setInspectedTrack(selectedTrackId);
    }
  }, [selectedTrackId]);

  const pushUndoSnapshot = useCallback(() => {
    setProject((curr) => {
      if (curr) {
        setUndoStack((hist) => [...hist.slice(-(MAX_UNDO_HISTORY - 1)), curr]);
        setRedoStack([]);
      }
      return curr;
    });
  }, []);

  const commitProject = useCallback(
    (updater: (prev: ProjectState) => ProjectState, recordUndo = true) => {
      setIsDirty(true);
      setProject((prev) => {
        if (!prev) return prev;
        const next = updater(prev);
        if (recordUndo) {
          setUndoStack((hist) => [...hist.slice(-(MAX_UNDO_HISTORY - 1)), prev]);
          setRedoStack([]);
        }
        juceBridge.syncProjectState(next);
        return next;
      });
    },
    [],
  );

  const handleUndo = useCallback(() => {
    setUndoStack((hist) => {
      if (hist.length === 0) return hist;
      const previous = hist[hist.length - 1];
      setProject((curr) => {
        if (curr) setRedoStack((r) => [...r, curr]);
        juceBridge.syncProjectState(previous);
        return previous;
      });
      notify('Undo');
      return hist.slice(0, -1);
    });
  }, [notify]);

  const handleRedo = useCallback(() => {
    setRedoStack((r) => {
      if (r.length === 0) return r;
      const next = r[r.length - 1];
      setProject((curr) => {
        if (curr) setUndoStack((hist) => [...hist, curr]);
        juceBridge.syncProjectState(next);
        return next;
      });
      notify('Redo');
      return r.slice(0, -1);
    });
  }, [notify]);

  // Global keyboard shortcuts (Space, Home/Enter, Tab, L, M, R, Delete, Ctrl+S/D/Z/Y)
  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      const target = e.target as HTMLElement | null;
      if (target && (target.tagName === 'INPUT' || target.tagName === 'SELECT' || target.tagName === 'TEXTAREA')) {
        return;
      }

      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 's') {
        e.preventDefault();
        shortcutActionsRef.current.save();
        return;
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'd') {
        e.preventDefault();
        shortcutActionsRef.current.duplicateClip();
        return;
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'z') {
        e.preventDefault();
        if (e.shiftKey) handleRedo();
        else handleUndo();
        return;
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'y') {
        e.preventDefault();
        handleRedo();
        return;
      }

      if (e.code === 'Delete' || e.code === 'Backspace') {
        e.preventDefault();
        shortcutActionsRef.current.deleteClip();
        return;
      }

      if (e.code === 'Home' || e.code === 'Enter') {
        e.preventDefault();
        juceBridge.transportCommand({ action: 'seek', beat: 0 });
        return;
      }

      if (e.code === 'Tab') {
        e.preventDefault();
        setActiveView((v) => (v === 'arrangement' ? 'session' : 'arrangement'));
        return;
      }

      if (e.code === 'Space') {
        e.preventDefault();
        if (isPlayingRef.current) {
          juceBridge.transportCommand({ action: 'stop' });
        } else {
          juceBridge.transportCommand({ action: 'play' });
        }
      } else if (!showKeyboard && e.key.toLowerCase() === 'r') {
        e.preventDefault();
        shortcutActionsRef.current.recordToggle();
      } else if (!showKeyboard && e.key.toLowerCase() === 'l') {
        commitProject((p) => {
          const nextLoop = !p.loopEnabled;
          juceBridge.transportCommand({
            action: 'loop',
            enabled: nextLoop,
            startBeat: p.loopStartBeat,
            endBeat: p.loopEndBeat,
          });
          return { ...p, loopEnabled: nextLoop };
        }, false);
      } else if (!showKeyboard && e.key.toLowerCase() === 'm') {
        commitProject((p) => {
          const nextMetro = !p.metronomeEnabled;
          juceBridge.transportCommand({ action: 'metronome', enabled: nextMetro });
          return { ...p, metronomeEnabled: nextMetro };
        }, false);
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [commitProject, handleUndo, handleRedo, showKeyboard]);

  if (!project) {
    return (
      <div
        className="daw-shell"
        style={{ alignItems: 'center', justifyContent: 'center', color: 'var(--text-secondary)' }}
      >
        Booting Sonar Audio Engine...
      </div>
    );
  }

  const selectedTrack = project.tracks.find((t) => t.id === selectedTrackId) || null;
  const activePianoRollClip: Clip | null = selectedSessionSlot
    ? project.tracks
        .find((t) => t.id === selectedSessionSlot.trackId)
        ?.sessionSlots.find((s) => s.sceneIndex === selectedSessionSlot.sceneIndex)?.clip || null
    : selectedTrack?.clips.find((c) => c.id === selectedClipId) ||
      selectedTrack?.clips[0] ||
      null;

  const selectedClip =
    selectedTrack?.clips.find((c) => c.id === selectedClipId) ||
    selectedTrack?.clips[0] ||
    null;

  const handleAddTrack = (type: TrackType) => {
    const idx = project.tracks.length;
    const id = `trk_${Date.now()}`;
    const audioCount = project.tracks.filter((t) => t.type === 'audio').length;
    const busCount = project.tracks.filter((t) => t.type === 'bus').length;
    const sceneCount = project.sceneNames?.length || 4;
    const newTrack: Track = {
      id,
      name:
        type === 'bus'
          ? `Group Bus ${busCount + 1}`
          : type === 'drum'
            ? `Drum Rack ${idx + 1}`
            : type === 'audio'
              ? `Audio In ${audioCount + 1}`
              : `Poly Synth ${idx + 1}`,
      type,
      color: type === 'bus' ? '#f59e0b' : TRACK_COLORS[idx % TRACK_COLORS.length],
      volumeDb: type === 'bus' ? 0 : -2,
      pan: 0,
      muted: false,
      solo: false,
      armed: type === 'audio',
      inputChannel: audioCount % 32,
      inputStereo: false,
      inputMonitor: false,
      outputBus: 0,
      instrumentType:
        type === 'drum' ? 'drum_rack' : type === 'audio' || type === 'bus' ? 'none' : 'poly_synth',
      synthParams: createDefaultSynthParams(),
      epianoParams: createDefaultElectricPianoParams(),
      samplerParams: createDefaultSamplerParams(),
      fx: createDefaultChannelStrip(),
      plugins: [],
      clips: [],
      sessionSlots: Array.from({ length: sceneCount }, (_, s) => ({
        sceneIndex: s,
        clip: null,
        state: 'empty',
      })),
      automation: [],
      playbackSource: 'arrangement',
      activeSessionScene: -1,
    };
    commitProject((p) => ({ ...p, tracks: [...p.tracks, newTrack] }));
    setSelectedTrackId(id);
    setSelectedClipId(null);
    setSelectedSessionSlot(null);
  };

  // Debounced continuous undo: dragging a fader/slider records 1 clean pre-drag undo snapshot instead of flooding all 40 slots!
  const handleUpdateTrack = (trackId: string, patch: Partial<Track>) => {
    const now = performance.now();
    const shouldPushUndo = now - lastTrackUndoAtRef.current > 550;
    lastTrackUndoAtRef.current = now;
    commitProject(
      (p) => ({
        ...p,
        tracks: p.tracks.map((t) => (t.id === trackId ? { ...t, ...patch } : t)),
      }),
      shouldPushUndo,
    );
  };

  const handleDeleteTrack = (trackId: string) => {
    if (project.tracks.length <= 1) {
      notify('Project harus memiliki minimal 1 track.');
      return;
    }
    commitProject((p) => ({
      ...p,
      tracks: p.tracks.filter((t) => t.id !== trackId),
    }));
    if (selectedTrackId === trackId) {
      const remaining = project.tracks.find((t) => t.id !== trackId);
      setSelectedTrackId(remaining?.id || null);
      setSelectedClipId(null);
      setSelectedSessionSlot(null);
    }
  };

  const handleRecordToggle = async () => {
    const nextRec = !telemetry.isRecording;
    const res = await juceBridge.transportCommand({ action: 'record', enabled: nextRec });
    if (!res.ok) {
      notify(res.error || 'Gagal memulai rekaman.');
      return;
    }
    if (nextRec) {
      notify(`● Merekam ${res.armedCount ?? 1} Track (Audio/MIDI) secara real-time!`);
    } else if (res.project) {
      setProject(res.project);
      notify('Rekaman selesai & tersimpan!');
    }
  };

  // Phase 2 Session View handlers
  const handleLaunchSessionClip = async (trackId: string, sceneIndex: number) => {
    const res = await juceBridge.sessionCommand({ action: 'launchClip', trackId, sceneIndex });
    if (res.ok && res.project) setProject(res.project);
  };

  const handleStopSessionTrack = async (trackId: string) => {
    const res = await juceBridge.sessionCommand({ action: 'stopTrack', trackId });
    if (res.ok && res.project) setProject(res.project);
  };

  const handleLaunchSessionScene = async (sceneIndex: number) => {
    const res = await juceBridge.sessionCommand({ action: 'launchScene', sceneIndex });
    if (res.ok && res.project) {
      setProject(res.project);
      notify(`Scene ${sceneIndex + 1} berjalan!`);
    }
  };

  const handleStopAllSession = async () => {
    await juceBridge.transportCommand({ action: 'stop' });
  };

  const handleBackToArrangement = async () => {
    const res = await juceBridge.sessionCommand({ action: 'backToArrangement' });
    if (res.ok && res.project) {
      setProject(res.project);
      setActiveView('arrangement');
      notify('Semua track kembali ke Arrangement Timeline!');
    }
  };

  const handleCreateSessionClip = (trackId: string, sceneIndex: number) => {
    const newClip: Clip = {
      id: `sclip_${Date.now()}`,
      kind: 'midi',
      name: `Loop S${sceneIndex + 1}`,
      startBeat: 0,
      lengthBeats: 4,
      notes: [],
    };
    commitProject((p) => ({
      ...p,
      tracks: p.tracks.map((t) => {
        if (t.id !== trackId) return t;
        const exists = t.sessionSlots.some((s) => s.sceneIndex === sceneIndex);
        const nextSlots = exists
          ? t.sessionSlots.map((s) =>
              s.sceneIndex === sceneIndex ? { ...s, clip: newClip, state: 'stopped' as const } : s,
            )
          : [...t.sessionSlots, { sceneIndex, clip: newClip, state: 'stopped' as const }];
        return { ...t, sessionSlots: nextSlots };
      }),
    }));
    setSelectedTrackId(trackId);
    setSelectedSessionSlot({ trackId, sceneIndex });
    setDockTab('pianoroll');
  };

  const handleEditSessionClip = (trackId: string, sceneIndex: number) => {
    setSelectedTrackId(trackId);
    setSelectedSessionSlot({ trackId, sceneIndex });
    setDockTab('pianoroll');
  };

  const handleStampClipToArrangement = (trackId: string, clip: Clip) => {
    const startBeat = Math.max(0, Math.round(telemetry.playheadBeat));
    const stamped: Clip = {
      ...clip,
      id: `clip_${Date.now()}`,
      startBeat,
      notes: clip.notes?.map((n, i) => ({ ...n, id: `st_${Date.now()}_${i}` })),
    };
    commitProject((p) => ({
      ...p,
      tracks: p.tracks.map((t) =>
        t.id === trackId ? { ...t, clips: [...t.clips, stamped] } : t,
      ),
    }));
    notify(`"${clip.name}" di-stamp ke Arrangement Bar ${Math.floor(startBeat / 4) + 1}!`);
  };

  const handleAddScene = () => {
    commitProject((p) => {
      const nextIdx = p.sceneNames?.length || 4;
      const nextNames = [...(p.sceneNames || ['1. Intro', '2. Full Groove', '3. Breakdown', '4. Outro']), `${nextIdx + 1}. Scene ${nextIdx + 1}`];
      return {
        ...p,
        sceneNames: nextNames,
        tracks: p.tracks.map((t) => ({
          ...t,
          sessionSlots: [...t.sessionSlots, { sceneIndex: nextIdx, clip: null, state: 'empty' }],
        })),
      };
    });
  };

  // Phase 3 Automation Lane update
  const handleUpdateAutomation = (
    trackId: string,
    param: AutomationParam,
    points: AutomationPoint[],
  ) => {
    commitProject(
      (p) => ({
        ...p,
        tracks: p.tracks.map((t) => {
          if (t.id !== trackId) return t;
          const existing = t.automation || [];
          const hasLane = existing.some((l) => l.param === param);
          const nextAuto = hasLane
            ? existing.map((l) => (l.param === param ? { ...l, enabled: true, points } : l))
            : [...existing, { param, enabled: true, points }];
          return { ...t, automation: nextAuto };
        }),
      }),
      false,
    );
  };

  const handleOpenAudioSettings = async () => {
    const res = await juceBridge.getAudioDeviceInfo();
    if (res.ok && res.audioDevice) setAudioDevice(res.audioDevice);
    setShowAudioSettings(true);
  };

  const handleRescanAudio = async () => {
    const res = await juceBridge.rescanAudioDevices();
    if (res.ok && res.audioDevice) {
      setAudioDevice(res.audioDevice);
      notify('Scan perangkat audio/mixer & USB MIDI selesai!');
    }
  };

  const handleConfigureAudio = async (cfg: {
    deviceType: string;
    inputDevice: string;
    outputDevice: string;
    sampleRate: number;
    bufferSize: number;
  }) => {
    const res = await juceBridge.configureAudioDevice(cfg);
    if (res.audioDevice) setAudioDevice(res.audioDevice);
    if (res.ok) {
      notify(
        `Audio aktif: ${res.audioDevice?.currentDevice} (${res.audioDevice?.numActiveInputs ?? 0} IN / ${res.audioDevice?.numActiveOutputs ?? 0} OUT)`,
      );
    } else {
      notify(res.error || 'Gagal mengubah perangkat audio.');
    }
  };

  const handleOpenAsioPanel = async () => {
    const res = await juceBridge.openAsioControlPanel();
    if (!res.ok && res.error) notify(res.error);
  };

  const handleApplyLiveTemplate = (templateId: LiveMixerTemplateId) => {
    const liveTracks = buildLiveMixerTemplateTracks(templateId);
    commitProject((p) => ({
      ...p,
      name: `Live Session (${liveTracks.length} Tracks)`,
      loopEnabled: false,
      tracks: liveTracks,
    }));
    setSelectedTrackId(liveTracks[0]?.id || null);
    setSelectedClipId(null);
    setSelectedSessionSlot(null);
    setTimelineScrollTop(0);
    setShowAudioSettings(false);
    notify(`Template ${liveTracks.length} track live aktif & siap rekam (klik Record ●)!`);
  };

  const handleArmAllAudio = (arm: boolean) => {
    commitProject((p) => ({
      ...p,
      tracks: p.tracks.map((t) => (t.type === 'audio' ? { ...t, armed: arm } : t)),
    }));
    notify(arm ? 'Semua Audio Track di-Arm (R)!' : 'Semua Audio Track di-Disarm.');
  };

  const handleUpdateClip = (trackId: string, clipId: string, patch: Partial<Clip>) => {
    commitProject(
      (p) => ({
        ...p,
        tracks: p.tracks.map((t) =>
          t.id === trackId
            ? { ...t, clips: t.clips.map((c) => (c.id === clipId ? { ...c, ...patch } : c)) }
            : t,
        ),
      }),
      false,
    );
  };

  const handleUpdateClipNotes = (trackId: string, clipId: string, notes: MidiNote[]) => {
    if (selectedSessionSlot && selectedSessionSlot.trackId === trackId) {
      commitProject((p) => ({
        ...p,
        tracks: p.tracks.map((t) =>
          t.id === trackId
            ? {
                ...t,
                sessionSlots: t.sessionSlots.map((s) =>
                  s.sceneIndex === selectedSessionSlot.sceneIndex && s.clip
                    ? { ...s, clip: { ...s.clip, notes } }
                    : s,
                ),
              }
            : t,
        ),
      }));
      return;
    }

    commitProject((p) => ({
      ...p,
      tracks: p.tracks.map((t) =>
        t.id === trackId
          ? { ...t, clips: t.clips.map((c) => (c.id === clipId ? { ...c, notes } : c)) }
          : t,
      ),
    }));
  };

  const handleCreateMidiClip = (trackId: string, startBeat: number) => {
    const newId = `clip_${Date.now()}`;
    const newClip: Clip = {
      id: newId,
      kind: 'midi',
      name: 'MIDI Clip',
      startBeat,
      lengthBeats: 4,
      notes: [],
    };
    commitProject((p) => ({
      ...p,
      tracks: p.tracks.map((t) => (t.id === trackId ? { ...t, clips: [...t.clips, newClip] } : t)),
    }));
    setSelectedTrackId(trackId);
    setSelectedClipId(newId);
    setSelectedSessionSlot(null);
    setDockTab('pianoroll');
  };

  const handleSplitSelectedClip = () => {
    if (!selectedTrack || !selectedClip) return;
    const cutBeat = telemetry.playheadBeat;
    if (cutBeat <= selectedClip.startBeat + 0.1 || cutBeat >= selectedClip.startBeat + selectedClip.lengthBeats - 0.1) {
      notify('Pindahkan garis biru Playhead ke dalam clip untuk memotong (Split).');
      return;
    }
    const leftLen = cutBeat - selectedClip.startBeat;
    const rightLen = selectedClip.lengthBeats - leftLen;
    const leftClip: Clip = {
      ...selectedClip,
      lengthBeats: leftLen,
      notes: selectedClip.notes?.filter((n) => n.startBeat < leftLen),
    };
    const rightClip: Clip = {
      ...selectedClip,
      id: `clip_${Date.now()}`,
      name: `${selectedClip.name} (2)`,
      startBeat: cutBeat,
      lengthBeats: rightLen,
      offsetBeats: (selectedClip.offsetBeats || 0) + leftLen,
      notes: selectedClip.notes
        ?.filter((n) => n.startBeat >= leftLen)
        .map((n) => ({ ...n, id: `${n.id}_r`, startBeat: n.startBeat - leftLen })),
    };

    commitProject((p) => ({
      ...p,
      tracks: p.tracks.map((t) =>
        t.id === selectedTrack.id
          ? {
              ...t,
              clips: t.clips.flatMap((c) => (c.id === selectedClip.id ? [leftClip, rightClip] : [c])),
            }
          : t,
      ),
    }));
    setSelectedClipId(rightClip.id);
  };

  const handleDuplicateSelectedClip = () => {
    if (!selectedTrack || !selectedClip) return;
    const dup: Clip = {
      ...selectedClip,
      id: `clip_${Date.now()}`,
      startBeat: selectedClip.startBeat + selectedClip.lengthBeats,
      notes: selectedClip.notes?.map((n, i) => ({ ...n, id: `nd_${Date.now()}_${i}` })),
    };
    commitProject((p) => ({
      ...p,
      tracks: p.tracks.map((t) =>
        t.id === selectedTrack.id ? { ...t, clips: [...t.clips, dup] } : t,
      ),
    }));
    setSelectedClipId(dup.id);
  };

  const handleDeleteSelectedClip = () => {
    if (!selectedTrack || !selectedClip) return;
    commitProject((p) => ({
      ...p,
      tracks: p.tracks.map((t) =>
        t.id === selectedTrack.id
          ? { ...t, clips: t.clips.filter((c) => c.id !== selectedClip.id) }
          : t,
      ),
    }));
    setSelectedClipId(null);
  };

  const handleScanVst3 = async () => {
    setScanningPlugins(true);
    notify('Memindai folder VST3 lokal (C:\\Program Files\\Common Files\\VST3)...');
    const res = await juceBridge.scanVst3Plugins();
    setScanningPlugins(false);
    if (res.ok) {
      setAvailablePlugins(res.plugins || []);
      notify(`Ditemukan ${res.plugins?.length ?? 0} plugin VST3 lokal.`);
    } else {
      notify('Scan VST3 berjalan saat membuka Sonar.exe.');
    }
  };

  const handleInsertVst3 = async (trackId: string, pluginId: string) => {
    setLoadingPlugin(true);
    notify('Memuat plugin VST3 lokal...');
    const res = await juceBridge.loadVst3Plugin(trackId, pluginId, true);
    setLoadingPlugin(false);
    if (res.ok && res.project) {
      setProject(res.project);
      notify(
        res.uiOpened
          ? `VST3 "${res.pluginName}" aktif & jendela plugin terbuka!`
          : `VST3 "${res.pluginName}" aktif di track!`,
      );
    } else {
      notify(res.error || 'Gagal memuat plugin VST3.');
    }
  };

  const handleRemoveVst3 = async (trackId: string, slotId: string) => {
    const res = await juceBridge.removeVst3Plugin(trackId, slotId);
    if (res.ok && res.project) {
      setProject(res.project);
      notify('Plugin VST3 dihapus dari track.');
    }
  };

  const handleOpenVst3Editor = async (slotId: string, title: string) => {
    const res = await juceBridge.openVst3Editor(slotId, title);
    if (!res.ok) notify(res.error || 'Jendela plugin tidak bisa dibuka.');
  };

  const handleLoadDrumPadSample = async (trackId: string, pitch: number) => {
    const res = await juceBridge.loadDrumPadSampleDialog(trackId, pitch);
    if (res.ok && res.project) {
      setProject(res.project);
      notify(`Custom WAV sample dimuat ke Drum Pad MIDI ${pitch}!`);
    } else if (res.error && res.error !== 'Cancelled') {
      notify(res.error);
    }
  };

  const handleClearDrumPadSample = async (trackId: string, pitch: number) => {
    const res = await juceBridge.clearDrumPadSample(trackId, pitch);
    if (res.ok && res.project) {
      setProject(res.project);
      notify(`Drum Pad MIDI ${pitch} dikembalikan ke 808 Synth.`);
    }
  };

  const handleLoadSamplerFile = async (trackId: string) => {
    const res = await juceBridge.loadSamplerFileDialog(trackId);
    if (res.ok && res.project) {
      setProject(res.project);
      notify('Sample audio dimuat ke Melodic Sampler — siap dimainkan di Keyboard/Piano Roll!');
    } else if (res.error && res.error !== 'Cancelled') {
      notify(res.error);
    }
  };

  const handleImportMidi = async () => {
    const res = await juceBridge.importMidiDialog();
    if (res.ok && res.project) {
      setProject(res.project);
      notify(`Berhasil import ${res.tracksImported ?? 1} track dari file .mid!`);
    } else if (res.error && res.error !== 'Cancelled') {
      notify(res.error);
    }
  };

  const handleExportMidi = async () => {
    const res = await juceBridge.exportMidiDialog();
    if (res.ok) notify(`Export MIDI selesai: ${res.path}`);
    else if (res.error && res.error !== 'Cancelled') notify(res.error);
  };

  const handleBounceTrack = async (trackId: string) => {
    notify('Merender Bounce Track ke 24-bit WAV...');
    const res = await juceBridge.bounceTrackToAudio(trackId);
    if (res.ok && res.project) {
      setProject(res.project);
      notify('Bounce selesai! Track audio baru ditambahkan ke Timeline.');
    } else if (res.error) {
      notify(res.error);
    }
  };

  const handleUpdateParamEq = (trackId: string, nextEq: ParametricEqParams) => {
    commitProject(
      (p) => ({
        ...p,
        tracks: p.tracks.map((t) =>
          t.id === trackId ? { ...t, fx: { ...t.fx, paramEq: nextEq } } : t,
        ),
      }),
      false,
    );
  };

  const handleImportAudio = async (trackId?: string, startBeat = 0) => {
    const targetTrack =
      trackId ||
      (selectedTrack?.type === 'audio' ? selectedTrack.id : project.tracks.find((t) => t.type === 'audio')?.id) ||
      '';
    const res = await juceBridge.importAudioDialog(targetTrack, startBeat);
    if (res.ok && res.project) {
      setProject(res.project);
      notify('Audio berhasil di-import ke Arrangement Timeline!');
    } else if (res.error && res.error !== 'Cancelled') {
      notify(res.error);
    }
  };

  const handleSaveProject = async () => {
    const res = await juceBridge.saveProjectDialog();
    if (res.ok) {
      setIsDirty(false);
      notify(`Proyek tersimpan: ${res.path}`);
    }
  };

  const handleLoadProject = async () => {
    const res = await juceBridge.loadProjectDialog();
    if (res.ok && res.project) {
      setProject(res.project);
      setUndoStack([]);
      setRedoStack([]);
      setIsDirty(false);
      setSelectedTrackId(res.project.tracks[0]?.id || null);
      setSelectedClipId(res.project.tracks[0]?.clips[0]?.id || null);
      setSelectedSessionSlot(null);
      notify('Proyek berhasil dibuka!');
    }
  };

  const handleRecoverAutoBackup = async () => {
    const res = await juceBridge.recoverAutoBackup();
    if (res.ok && res.project) {
      setProject(res.project);
      setUndoStack([]);
      setRedoStack([]);
      setIsDirty(false);
      setSelectedTrackId(res.project.tracks[0]?.id || null);
      setSelectedClipId(res.project.tracks[0]?.clips[0]?.id || null);
      setSelectedSessionSlot(null);
      notify('Sesi Auto-Backup terakhir berhasil dipulihkan!');
    } else {
      notify(res.error || 'Belum ada file Auto-Backup tersimpan.');
    }
  };

  const handleExportWav = async () => {
    notify('Merender mixdown WAV 24-bit...');
    const res = await juceBridge.exportWavDialog();
    if (res.ok) notify(`Export WAV selesai: ${res.path}`);
    else if (res.error && res.error !== 'Cancelled') notify(res.error);
  };

  const handleExportStems = async () => {
    notify('Pilih folder untuk render Multi-Track Stems (WAV 24-bit)...');
    const res = await juceBridge.exportStemsDialog();
    if (res.ok) {
      notify(`Export Stems selesai! ${res.filesWritten ?? 0} file WAV tersimpan di ${res.path}`);
    } else if (res.error && res.error !== 'Cancelled') {
      notify(res.error);
    }
  };

  const handleSliceClipToDrumRack = async (trackId: string, clipId: string) => {
    notify('Mendeteksi transient audio & mencacah ke Drum Rack...');
    const res = await juceBridge.sliceAudioClipToDrumRack(trackId, clipId);
    if (res.ok && res.project) {
      setProject(res.project);
      const lastTrack = res.project.tracks[res.project.tracks.length - 1];
      if (lastTrack) {
        setSelectedTrackId(lastTrack.id);
        setSelectedClipId(lastTrack.clips[0]?.id || null);
      }
      notify(`Berhasil Slice Audio menjadi ${res.sliceCount ?? 0} Drum Rack Pads!`);
    } else if (res.error) {
      notify(res.error);
    }
  };

  const handleAddMarker = (beat: number) => {
    const presets = ['Intro', 'Verse 1', 'Pre-Chorus', 'Chorus', 'Verse 2', 'Bridge', 'Solo', 'Outro'];
    const colors = ['#38bdf8', '#34d399', '#fbbf24', '#fb7185', '#a78bfa', '#f97316', '#2dd4bf', '#e879f9'];
    commitProject((p) => {
      const cur = p.markers || [];
      const idx = cur.length;
      const newMk: ArrangementMarker = {
        id: `mk_${Date.now()}`,
        name: presets[idx % presets.length],
        beat,
        color: colors[idx % colors.length],
      };
      const next = [...cur, newMk].sort((a, b) => a.beat - b.beat);
      return { ...p, markers: next };
    });
  };

  const handleDeleteMarker = (markerId: string) => {
    commitProject((p) => ({
      ...p,
      markers: (p.markers || []).filter((m) => m.id !== markerId),
    }));
  };

  const handleJumpToMarker = (marker: ArrangementMarker, loopSection = false) => {
    juceBridge.transportCommand({ action: 'seek', beat: marker.beat });
    if (loopSection && project.markers) {
      const sorted = [...project.markers].sort((a, b) => a.beat - b.beat);
      const idx = sorted.findIndex((m) => m.id === marker.id);
      const endBeat =
        idx >= 0 && idx + 1 < sorted.length
          ? Math.max(marker.beat + 1, sorted[idx + 1].beat)
          : marker.beat + (project.timeSigNum || 4) * 2;
      commitProject((p) => {
        juceBridge.transportCommand({
          action: 'loop',
          enabled: true,
          startBeat: marker.beat,
          endBeat,
        });
        return { ...p, loopEnabled: true, loopStartBeat: marker.beat, loopEndBeat: endBeat };
      }, false);
      notify(`Loop bagian "${marker.name}" aktif!`);
    }
  };

  // Keep keyboard shortcut refs pointing to latest closures
  shortcutActionsRef.current = {
    save: handleSaveProject,
    duplicateClip: handleDuplicateSelectedClip,
    deleteClip: handleDeleteSelectedClip,
    recordToggle: handleRecordToggle,
  };

  const startInspectorResize = (e: React.MouseEvent) => {
    e.preventDefault();
    setDraggingSplit('inspector');
    const startX = e.clientX;
    const origW = inspectorWidth;
    const onMove = (ev: MouseEvent) => {
      setInspectorWidth(Math.min(440, Math.max(240, origW + (ev.clientX - startX))));
    };
    const onUp = () => {
      setDraggingSplit('none');
      window.removeEventListener('mousemove', onMove);
      window.removeEventListener('mouseup', onUp);
    };
    window.addEventListener('mousemove', onMove);
    window.addEventListener('mouseup', onUp);
  };

  const startDockResize = (e: React.MouseEvent) => {
    e.preventDefault();
    setDockCollapsed(false);
    setDraggingSplit('dock');
    const startY = e.clientY;
    const origH = dockHeight;
    const onMove = (ev: MouseEvent) => {
      setDockHeight(Math.min(560, Math.max(190, origH - (ev.clientY - startY))));
    };
    const onUp = () => {
      setDraggingSplit('none');
      window.removeEventListener('mousemove', onMove);
      window.removeEventListener('mouseup', onUp);
    };
    window.addEventListener('mousemove', onMove);
    window.addEventListener('mouseup', onUp);
  };

  return (
    <div className="daw-shell">
      <TransportBar
        project={project}
        telemetry={telemetry}
        activeView={activeView}
        onSetActiveView={setActiveView}
        onPlayToggle={() =>
          juceBridge.transportCommand({ action: telemetry.isPlaying ? 'stop' : 'play' })
        }
        onStop={() => juceBridge.transportCommand({ action: 'stop' })}
        onRewind={() => juceBridge.transportCommand({ action: 'seek', beat: 0 })}
        onRecordToggle={handleRecordToggle}
        onLoopToggle={() =>
          commitProject((p) => {
            const next = !p.loopEnabled;
            juceBridge.transportCommand({
              action: 'loop',
              enabled: next,
              startBeat: p.loopStartBeat,
              endBeat: p.loopEndBeat,
            });
            return { ...p, loopEnabled: next };
          }, false)
        }
        onMetronomeToggle={() =>
          commitProject((p) => {
            const next = !p.metronomeEnabled;
            juceBridge.transportCommand({ action: 'metronome', enabled: next });
            return { ...p, metronomeEnabled: next };
          }, false)
        }
        onBpmChange={(bpm) =>
          commitProject((p) => {
            juceBridge.transportCommand({ action: 'bpm', bpm });
            return { ...p, bpm };
          }, false)
        }
        onTimeSignatureChange={(num, den) =>
          commitProject((p) => {
            juceBridge.transportCommand({ action: 'timeSignature', num, den });
            return { ...p, timeSigNum: num, timeSigDen: den };
          })
        }
        onImportAudio={() => handleImportAudio()}
        onImportMidi={handleImportMidi}
        onExportMidi={handleExportMidi}
        onSaveProject={handleSaveProject}
        onLoadProject={handleLoadProject}
        hasAutoBackup={hasAutoBackup}
        onRecoverAutoBackup={handleRecoverAutoBackup}
        onExportWav={handleExportWav}
        onExportStems={handleExportStems}
        showInspector={showInspector}
        onToggleInspector={() => setShowInspector((s) => !s)}
        showKeyboard={showKeyboard}
        onToggleKeyboard={() => setShowKeyboard((k) => !k)}
        canUndo={undoStack.length > 0}
        canRedo={redoStack.length > 0}
        onUndo={handleUndo}
        onRedo={handleRedo}
        onOpenTutorial={() => setShowTutorial(true)}
        onOpenAudioSettings={handleOpenAudioSettings}
      />

      <div className="daw-body">
        {showInspector && (
          <>
            <InspectorPanel
              width={inspectorWidth}
              track={selectedTrack}
              allTracks={project.tracks}
              selectedClip={selectedClip}
              audioDevice={audioDevice}
              availablePlugins={availablePlugins}
              scanningPlugins={scanningPlugins}
              loadingPlugin={loadingPlugin}
              onUpdateTrack={handleUpdateTrack}
              onUpdateClip={handleUpdateClip}
              onAuditionNote={(tid, pitch, vel, on) =>
                juceBridge.auditionNote(tid, pitch, vel, on)
              }
              onLoadDrumPadSample={handleLoadDrumPadSample}
              onClearDrumPadSample={handleClearDrumPadSample}
              onLoadSamplerFile={handleLoadSamplerFile}
              onBounceTrack={handleBounceTrack}
              onSliceClipToDrumRack={handleSliceClipToDrumRack}
              onScanVst3={handleScanVst3}
              onInsertVst3={handleInsertVst3}
              onRemoveVst3={handleRemoveVst3}
              onOpenVst3Editor={handleOpenVst3Editor}
              onOpenTutorial={() => setShowTutorial(true)}
              onOpenAudioSettings={handleOpenAudioSettings}
            />
            <div
              className={`v-splitter ${draggingSplit === 'inspector' ? 'dragging' : ''}`}
              onMouseDown={startInspectorResize}
              title="Seret untuk mengubah lebar Track Inspector"
            />
          </>
        )}

        <main className="center-workspace">
          {activeView === 'arrangement' ? (
            <section className="arrangement-pane">
              <div className="arrangement-split">
                <TrackList
                  tracks={project.tracks}
                  selectedTrackId={selectedTrackId}
                  telemetry={telemetry}
                  scrollTop={timelineScrollTop}
                  showTempoLane={showTempoLane}
                  tempoAutomationEnabled={Boolean(project.tempoAutomationEnabled)}
                  baseBpm={project.bpm}
                  onToggleTempoAutomation={() =>
                    commitProject((p) => ({
                      ...p,
                      tempoAutomationEnabled: !p.tempoAutomationEnabled,
                    }))
                  }
                  onScrollTopChange={setTimelineScrollTop}
                  onSelectTrack={(id) => {
                    setSelectedTrackId(id);
                    setSelectedSessionSlot(null);
                    const trk = project.tracks.find((t) => t.id === id);
                    setSelectedClipId(trk?.clips[0]?.id || null);
                  }}
                  onAddTrack={handleAddTrack}
                  onUpdateTrack={handleUpdateTrack}
                  onDeleteTrack={handleDeleteTrack}
                />
                <ArrangementTimeline
                  project={project}
                  telemetry={telemetry}
                  selectedTrackId={selectedTrackId}
                  selectedClipId={selectedClipId}
                  scrollTop={timelineScrollTop}
                  showTempoLane={showTempoLane}
                  onToggleTempoLane={() => setShowTempoLane((v) => !v)}
                  onUpdateTempoPoints={(points: TempoPoint[], enableAuto?: boolean) =>
                    commitProject(
                      (p) => ({
                        ...p,
                        tempoPoints: points,
                        tempoAutomationEnabled:
                          enableAuto !== undefined ? enableAuto : p.tempoAutomationEnabled,
                      }),
                      false,
                    )
                  }
                  onAddMarker={handleAddMarker}
                  onDeleteMarker={handleDeleteMarker}
                  onJumpToMarker={handleJumpToMarker}
                  onScrollTopChange={setTimelineScrollTop}
                  onSelectTrack={setSelectedTrackId}
                  onSelectClip={(tid, cid) => {
                    setSelectedTrackId(tid);
                    setSelectedClipId(cid);
                    setSelectedSessionSlot(null);
                  }}
                  onDoubleClickClip={(tid, cid) => {
                    setSelectedTrackId(tid);
                    setSelectedClipId(cid);
                    setSelectedSessionSlot(null);
                    setDockCollapsed(false);
                    setDockTab('pianoroll');
                  }}
                  onSeek={(beat) => juceBridge.transportCommand({ action: 'seek', beat })}
                  onLoopRangeChange={(s, e) =>
                    commitProject((p) => {
                      juceBridge.transportCommand({
                        action: 'loop',
                        enabled: p.loopEnabled,
                        startBeat: s,
                        endBeat: e,
                      });
                      return { ...p, loopStartBeat: s, loopEndBeat: e };
                    }, false)
                  }
                  onBeginUndoSnapshot={pushUndoSnapshot}
                  onUpdateClip={handleUpdateClip}
                  onUpdateAutomation={handleUpdateAutomation}
                  onCreateMidiClip={handleCreateMidiClip}
                  onImportAudioAt={(tid, beat) => handleImportAudio(tid, beat)}
                  onSplitSelectedClip={handleSplitSelectedClip}
                  onDuplicateSelectedClip={handleDuplicateSelectedClip}
                  onDeleteSelectedClip={handleDeleteSelectedClip}
                />
              </div>
            </section>
          ) : (
            <section className="arrangement-pane">
              <SessionView
                project={project}
                telemetry={telemetry}
                selectedTrackId={selectedTrackId}
                onSelectTrack={setSelectedTrackId}
                onLaunchClip={handleLaunchSessionClip}
                onStopTrack={handleStopSessionTrack}
                onLaunchScene={handleLaunchSessionScene}
                onStopAll={handleStopAllSession}
                onBackToArrangement={handleBackToArrangement}
                onCreateSessionClip={handleCreateSessionClip}
                onEditSessionClip={handleEditSessionClip}
                onStampClipToArrangement={handleStampClipToArrangement}
                onUpdateTrack={handleUpdateTrack}
                onAddScene={handleAddScene}
              />
            </section>
          )}

          {/* Resizable Drag Splitter + Collapsible Bottom Dock */}
          {!dockCollapsed && (
            <div
              className={`h-splitter ${draggingSplit === 'dock' ? 'dragging' : ''}`}
              onMouseDown={startDockResize}
              title="Seret naik/turun untuk mengubah tinggi Piano Roll / Mixer / Visual EQ"
            />
          )}

          <section
            className="bottom-dock"
            style={{ height: dockCollapsed ? 32 : dockHeight }}
          >
            <div className="dock-tabs-bar">
              <div className="dock-tabs">
                <button
                  className="studio-btn subtle icon-only"
                  style={{ width: 22, height: 22 }}
                  onClick={() => setDockCollapsed((c) => !c)}
                  title={dockCollapsed ? 'Buka Panel Bawah (Expand Dock)' : 'Ciutkan Panel Bawah (Fokus ke Timeline)'}
                >
                  {dockCollapsed ? <ChevronUp size={13} /> : <ChevronDown size={13} />}
                </button>
                <button
                  className={`dock-tab ${!dockCollapsed && dockTab === 'pianoroll' ? 'active' : ''}`}
                  onClick={() => {
                    setDockTab('pianoroll');
                    setDockCollapsed(false);
                  }}
                >
                  <Music size={12} />
                  Piano Roll {selectedSessionSlot ? `(Session S${selectedSessionSlot.sceneIndex + 1})` : ''}
                </button>
                <button
                  className={`dock-tab ${!dockCollapsed && dockTab === 'mixer' ? 'active' : ''}`}
                  onClick={() => {
                    setDockTab('mixer');
                    setDockCollapsed(false);
                  }}
                >
                  <Sliders size={12} />
                  Mixer Console
                </button>
                <button
                  className={`dock-tab ${!dockCollapsed && dockTab === 'eq' ? 'active' : ''}`}
                  onClick={() => {
                    setDockTab('eq');
                    setDockCollapsed(false);
                  }}
                >
                  <AudioWaveform size={12} />
                  Visual EQ
                </button>
                <button
                  className={`dock-tab ${!dockCollapsed && dockTab === 'master' ? 'active' : ''}`}
                  onClick={() => {
                    setDockTab('master');
                    setDockCollapsed(false);
                  }}
                >
                  <Activity size={12} />
                  Spectrum &amp; Master
                </button>
              </div>

              <div style={{ display: 'flex', alignItems: 'center', gap: 10 }}>
                {toast && (
                  <div
                    style={{
                      fontSize: 10.5,
                      color: '#6ee7b7',
                      fontFamily: 'var(--font-mono)',
                      whiteSpace: 'nowrap',
                    }}
                  >
                    ● {toast}
                  </div>
                )}

                <div
                  className="project-title-pill"
                  title={isDirty ? 'Nama proyek (ada perubahan belum di-Save — tekan Ctrl+S)' : 'Nama proyek (tersimpan)'}
                >
                  {isDirty && <span className="unsaved-dot" />}
                  <input
                    className="project-title-input"
                    value={project.name}
                    onChange={(e) =>
                      commitProject((p) => ({ ...p, name: e.target.value }), false)
                    }
                    placeholder="Untitled Song"
                  />
                </div>
              </div>
            </div>

            {!dockCollapsed && (
            <div className="dock-content">
              {dockTab === 'pianoroll' ? (
                <PianoRoll
                  track={selectedTrack}
                  clip={activePianoRollClip}
                  playheadBeat={telemetry.playheadBeat}
                  timeSigNum={project.timeSigNum}
                  onUpdateClipNotes={handleUpdateClipNotes}
                  onAuditionNote={(tid, pitch, vel, on) =>
                    juceBridge.auditionNote(tid, pitch, vel, on)
                  }
                />
              ) : dockTab === 'mixer' ? (
                <MixerView
                  project={project}
                  telemetry={telemetry}
                  selectedTrackId={selectedTrackId}
                  onSelectTrack={setSelectedTrackId}
                  onUpdateTrack={handleUpdateTrack}
                  onUpdateMasterVolume={(masterVolumeDb) =>
                    commitProject(
                      (p) => ({
                        ...p,
                        masterVolumeDb,
                        masterBus: { ...(p.masterBus || createDefaultMasterBus()), volumeDb: masterVolumeDb },
                      }),
                      false,
                    )
                  }
                  onUpdateReturnBus={(patch: Partial<ReturnBusParams>) =>
                    commitProject(
                      (p) => ({
                        ...p,
                        returnBus: { ...(p.returnBus || createDefaultReturnBus()), ...patch },
                      }),
                      false,
                    )
                  }
                />
              ) : dockTab === 'eq' ? (
                <ParametricEqView
                  track={selectedTrack}
                  telemetry={telemetry}
                  onUpdateParamEq={handleUpdateParamEq}
                />
              ) : (
                <SpectrumMasterView
                  masterBus={project.masterBus || createDefaultMasterBus()}
                  telemetry={telemetry}
                  onUpdateMasterBus={(patch: Partial<MasterBusParams>) =>
                    commitProject(
                      (p) => {
                        const nextBus = { ...(p.masterBus || createDefaultMasterBus()), ...patch };
                        return { ...p, masterVolumeDb: nextBus.volumeDb, masterBus: nextBus };
                      },
                      false,
                    )
                  }
                />
              )}
            </div>
            )}
          </section>

          {showKeyboard && (
            <VirtualKeyboard
              track={selectedTrack}
              onAuditionNote={(tid, pitch, vel, on) =>
                juceBridge.auditionNote(tid, pitch, vel, on)
              }
              onAuditionCC={(tid, cc, val) =>
                juceBridge.auditionCC(tid, cc, val)
              }
              onClose={() => setShowKeyboard(false)}
            />
          )}
        </main>
      </div>

      {/* Bottom Engine Status Footer */}
      <footer className="status-footer">
        <button
          className="status-pill"
          style={{ background: 'none', border: 'none', color: 'inherit', cursor: 'pointer', fontFamily: 'inherit' }}
          onClick={handleOpenAudioSettings}
          title="Klik untuk membuka Pengaturan ASIO / Digital Mixer I/O"
        >
          <span className={`status-dot ${juceBridge.isNative() ? '' : 'offline'}`} />
          <span>
            [{telemetry.deviceType || audioDevice?.currentType || 'Audio'}]{' '}
            {telemetry.deviceName || audioDevice?.currentDevice || 'Default Output'} •{' '}
            {telemetry.numActiveInputs ?? audioDevice?.numActiveInputs ?? 0} IN /{' '}
            {telemetry.numActiveOutputs ?? audioDevice?.numActiveOutputs ?? 2} OUT
          </span>
        </button>
        <div style={{ display: 'flex', gap: 14 }}>
          <span>{(telemetry.sampleRate / 1000).toFixed(1)} kHz</span>
          <span>{telemetry.bufferSize} spls</span>
          <span>MIDI In: {telemetry.connectedMidiInputs ?? 0}</span>
          <span>CPU: {(telemetry.cpuLoad * 100).toFixed(1)}%</span>
          <span>VST3: {availablePlugins.length}</span>
        </div>
      </footer>

      {showTutorial && <TutorialModal onClose={() => setShowTutorial(false)} />}
      {showAudioSettings && (
        <AudioSettingsModal
          audioDevice={audioDevice}
          telemetry={telemetry}
          onClose={() => setShowAudioSettings(false)}
          onRescan={handleRescanAudio}
          onConfigure={handleConfigureAudio}
          onOpenAsioPanel={handleOpenAsioPanel}
          onApplyTemplate={handleApplyLiveTemplate}
          onArmAllAudio={handleArmAllAudio}
        />
      )}
    </div>
  );
};
