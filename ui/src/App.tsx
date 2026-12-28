import React, { useCallback, useEffect, useRef, useState } from 'react';
import { Music, Sliders, LayoutGrid } from 'lucide-react';
import {
  AudioDeviceInfo,
  AvailablePlugin,
  Clip,
  MidiNote,
  ProjectState,
  TRACK_COLORS,
  TelemetryFrame,
  Track,
  TrackType,
  createDefaultChannelStrip,
  createDefaultSynthParams,
} from './types/daw';
import { juceBridge } from './bridge/juceBridge';
import { TransportBar } from './components/TransportBar';
import { TrackList } from './components/TrackList';
import { ArrangementTimeline } from './components/ArrangementTimeline';
import { PianoRoll } from './components/PianoRoll';
import { MixerView } from './components/MixerView';
import { InspectorPanel } from './components/InspectorPanel';
import { VirtualKeyboard } from './components/VirtualKeyboard';
import { TutorialModal } from './components/TutorialModal';

const INITIAL_TELEMETRY: TelemetryFrame = {
  isPlaying: false,
  isRecording: false,
  playheadBeat: 0,
  cpuLoad: 0,
  sampleRate: 48000,
  bufferSize: 512,
  deviceName: 'Initializing Audio Engine...',
  masterPeakL: 0,
  masterPeakR: 0,
  trackPeaks: {},
};

const MAX_UNDO_HISTORY = 40;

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
  const [activeView, setActiveView] = useState<'arrangement' | 'session'>('arrangement');
  const [dockTab, setDockTab] = useState<'pianoroll' | 'mixer'>('pianoroll');
  const [showInspector, setShowInspector] = useState(true);
  const [showKeyboard, setShowKeyboard] = useState(false);
  const [showTutorial, setShowTutorial] = useState(false);
  const [toast, setToast] = useState<string | null>(null);

  const isPlayingRef = useRef(false);
  isPlayingRef.current = telemetry.isPlaying;

  const notify = useCallback((msg: string) => {
    setToast(msg);
    setTimeout(() => {
      setToast((curr) => (curr === msg ? null : curr));
    }, 3600);
  }, []);

  useEffect(() => {
    juceBridge.getInitialState().then((res) => {
      setProject(res.project);
      setAvailablePlugins(res.plugins || []);
      setAudioDevice(res.audioDevice || null);
      if (res.project.tracks.length > 0) {
        setSelectedTrackId(res.project.tracks[0].id);
        if (res.project.tracks[0].clips.length > 0) {
          setSelectedClipId(res.project.tracks[0].clips[0].id);
        }
      }
    });

    const unsub = juceBridge.onTelemetry((frame) => {
      setTelemetry(frame);
    });
    return unsub;
  }, []);

  const commitProject = useCallback(
    (updater: (prev: ProjectState) => ProjectState, recordUndo = true) => {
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

  // Global keyboard shortcuts (Space, L, M, Ctrl+Z, Ctrl+Y)
  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      const target = e.target as HTMLElement | null;
      if (target && (target.tagName === 'INPUT' || target.tagName === 'SELECT' || target.tagName === 'TEXTAREA')) {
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

      if (e.code === 'Space') {
        e.preventDefault();
        if (isPlayingRef.current) {
          juceBridge.transportCommand({ action: 'stop' });
        } else {
          juceBridge.transportCommand({ action: 'play' });
        }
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
        Booting Felix DAW Real-Time Audio Engine...
      </div>
    );
  }

  const selectedTrack = project.tracks.find((t) => t.id === selectedTrackId) || null;
  const selectedClip =
    selectedTrack?.clips.find((c) => c.id === selectedClipId) ||
    selectedTrack?.clips[0] ||
    null;

  const handleAddTrack = (type: TrackType) => {
    const idx = project.tracks.length;
    const id = `trk_${Date.now()}`;
    const newTrack: Track = {
      id,
      name:
        type === 'drum'
          ? `Drum Rack ${idx + 1}`
          : type === 'audio'
            ? `Audio Track ${idx + 1}`
            : `Poly Synth ${idx + 1}`,
      type,
      color: TRACK_COLORS[idx % TRACK_COLORS.length],
      volumeDb: -2,
      pan: 0,
      muted: false,
      solo: false,
      armed: false,
      instrumentType: type === 'drum' ? 'drum_rack' : type === 'audio' ? 'none' : 'poly_synth',
      synthParams: createDefaultSynthParams(),
      fx: createDefaultChannelStrip(),
      plugins: [],
      clips: [],
      sessionSlots: [0, 1, 2, 3].map((s) => ({ sceneIndex: s, clip: null, state: 'empty' })),
      playbackSource: 'arrangement',
    };
    commitProject((p) => ({ ...p, tracks: [...p.tracks, newTrack] }));
    setSelectedTrackId(id);
    setSelectedClipId(null);
  };

  const handleUpdateTrack = (trackId: string, patch: Partial<Track>) => {
    commitProject((p) => ({
      ...p,
      tracks: p.tracks.map((t) => (t.id === trackId ? { ...t, ...patch } : t)),
    }));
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
    }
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
      notify(`Ditemukan ${res.plugins?.length ?? 0} plugin VST3 lokal. Pilih lalu klik "Load ke Track"!`);
    } else {
      notify('Scan VST3 berjalan saat membuka Felix DAW.exe.');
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
          : `VST3 "${res.pluginName}" aktif di track! Klik "Open UI" untuk membuka jendelanya.`,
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
    if (res.ok) notify(`Proyek tersimpan: ${res.path}`);
  };

  const handleLoadProject = async () => {
    const res = await juceBridge.loadProjectDialog();
    if (res.ok && res.project) {
      setProject(res.project);
      setUndoStack([]);
      setRedoStack([]);
      setSelectedTrackId(res.project.tracks[0]?.id || null);
      setSelectedClipId(res.project.tracks[0]?.clips[0]?.id || null);
      notify('Proyek berhasil dibuka!');
    }
  };

  const handleExportWav = async () => {
    notify('Merender mixdown WAV 24-bit...');
    const res = await juceBridge.exportWavDialog();
    if (res.ok) notify(`Export WAV selesai: ${res.path}`);
    else if (res.error && res.error !== 'Cancelled') notify(res.error);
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
        onRecordToggle={() =>
          juceBridge.transportCommand({ action: 'record', enabled: !telemetry.isRecording })
        }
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
        onImportAudio={() => handleImportAudio()}
        onSaveProject={handleSaveProject}
        onLoadProject={handleLoadProject}
        onExportWav={handleExportWav}
        showInspector={showInspector}
        onToggleInspector={() => setShowInspector((s) => !s)}
        showKeyboard={showKeyboard}
        onToggleKeyboard={() => setShowKeyboard((k) => !k)}
        canUndo={undoStack.length > 0}
        canRedo={redoStack.length > 0}
        onUndo={handleUndo}
        onRedo={handleRedo}
        onOpenTutorial={() => setShowTutorial(true)}
      />

      <div className="daw-body">
        {showInspector && (
          <InspectorPanel
            track={selectedTrack}
            availablePlugins={availablePlugins}
            scanningPlugins={scanningPlugins}
            loadingPlugin={loadingPlugin}
            onUpdateTrack={handleUpdateTrack}
            onScanVst3={handleScanVst3}
            onInsertVst3={handleInsertVst3}
            onRemoveVst3={handleRemoveVst3}
            onOpenVst3Editor={handleOpenVst3Editor}
            onOpenTutorial={() => setShowTutorial(true)}
          />
        )}

        <main className="center-workspace">
          {activeView === 'arrangement' ? (
            <section className="arrangement-pane">
              <div className="arrangement-split">
                <TrackList
                  tracks={project.tracks}
                  selectedTrackId={selectedTrackId}
                  telemetry={telemetry}
                  scrollTop={0}
                  onScrollTopChange={() => {}}
                  onSelectTrack={(id) => {
                    setSelectedTrackId(id);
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
                  onSelectTrack={setSelectedTrackId}
                  onSelectClip={(tid, cid) => {
                    setSelectedTrackId(tid);
                    setSelectedClipId(cid);
                  }}
                  onDoubleClickClip={(tid, cid) => {
                    setSelectedTrackId(tid);
                    setSelectedClipId(cid);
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
                  onUpdateClip={handleUpdateClip}
                  onCreateMidiClip={handleCreateMidiClip}
                  onImportAudioAt={(tid, beat) => handleImportAudio(tid, beat)}
                  onSplitSelectedClip={handleSplitSelectedClip}
                  onDuplicateSelectedClip={handleDuplicateSelectedClip}
                  onDeleteSelectedClip={handleDeleteSelectedClip}
                />
              </div>
            </section>
          ) : (
            <section
              className="arrangement-pane"
              style={{
                alignItems: 'center',
                justifyContent: 'center',
                gap: 12,
                padding: 24,
                background: '#12151c',
              }}
            >
              <LayoutGrid size={34} color="#818cf8" />
              <div style={{ fontSize: 16, fontWeight: 700 }}>
                Ableton-Style Session View — Siap Diaktifkan di Fase 2
              </div>
              <div
                style={{
                  maxWidth: 520,
                  textAlign: 'center',
                  color: 'var(--text-secondary)',
                  lineHeight: 1.5,
                }}
              >
                Audio Engine C++ dan data model Track sudah siap untuk mode hybrid{' '}
                <code>sessionSlots</code> &amp; <code>playbackSource</code>. Di Fase 2 kita akan
                mengaktifkan clip launching, scene, dan rekam Session ke Arrangement di atas{' '}
                {project.tracks.length} track ini.
              </div>
              <button className="studio-btn active" onClick={() => setActiveView('arrangement')}>
                Kembali ke Arrangement View
              </button>
            </section>
          )}

          {/* Bottom Dock: Piano Roll & Console Mixer */}
          <section className="bottom-dock">
            <div className="dock-tabs-bar">
              <div className="dock-tabs">
                <button
                  className={`dock-tab ${dockTab === 'pianoroll' ? 'active' : ''}`}
                  onClick={() => setDockTab('pianoroll')}
                >
                  <Music size={12} />
                  Piano Roll
                </button>
                <button
                  className={`dock-tab ${dockTab === 'mixer' ? 'active' : ''}`}
                  onClick={() => setDockTab('mixer')}
                >
                  <Sliders size={12} />
                  Mixer Console
                </button>
              </div>
              {toast && (
                <div
                  style={{
                    fontSize: 11,
                    color: '#5eead4',
                    fontFamily: 'var(--font-mono)',
                  }}
                >
                  ● {toast}
                </div>
              )}
            </div>

            <div className="dock-content">
              {dockTab === 'pianoroll' ? (
                <PianoRoll
                  track={selectedTrack}
                  clip={selectedClip}
                  playheadBeat={telemetry.playheadBeat}
                  onUpdateClipNotes={handleUpdateClipNotes}
                  onAuditionNote={(tid, pitch, vel, on) =>
                    juceBridge.auditionNote(tid, pitch, vel, on)
                  }
                />
              ) : (
                <MixerView
                  project={project}
                  telemetry={telemetry}
                  selectedTrackId={selectedTrackId}
                  onSelectTrack={setSelectedTrackId}
                  onUpdateTrack={handleUpdateTrack}
                  onUpdateMasterVolume={(masterVolumeDb) =>
                    commitProject((p) => ({ ...p, masterVolumeDb }), false)
                  }
                />
              )}
            </div>
          </section>

          {showKeyboard && (
            <VirtualKeyboard
              track={selectedTrack}
              onAuditionNote={(tid, pitch, vel, on) =>
                juceBridge.auditionNote(tid, pitch, vel, on)
              }
              onClose={() => setShowKeyboard(false)}
            />
          )}
        </main>
      </div>

      {/* Bottom Engine Status Footer */}
      <footer className="status-footer">
        <div className="status-pill">
          <span className={`status-dot ${juceBridge.isNative() ? '' : 'offline'}`} />
          <span>
            Audio: {telemetry.deviceName || audioDevice?.currentDevice || 'Default Output'}
          </span>
        </div>
        <div style={{ display: 'flex', gap: 16 }}>
          <span>{(telemetry.sampleRate / 1000).toFixed(1)} kHz</span>
          <span>{telemetry.bufferSize} spls</span>
          <span>CPU: {(telemetry.cpuLoad * 100).toFixed(1)}%</span>
          <span>VST3 Host: {availablePlugins.length} scanned</span>
        </div>
      </footer>

      {showTutorial && <TutorialModal onClose={() => setShowTutorial(false)} />}
    </div>
  );
};
