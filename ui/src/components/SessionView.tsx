import React from 'react';
import { Play, Square, Plus, ArrowRightCircle, RotateCcw, Edit3 } from 'lucide-react';
import { Clip, ProjectState, TelemetryFrame, Track } from '../types/daw';

interface SessionViewProps {
  project: ProjectState;
  telemetry: TelemetryFrame;
  selectedTrackId: string | null;
  onSelectTrack: (trackId: string) => void;
  onLaunchClip: (trackId: string, sceneIndex: number) => void;
  onStopTrack: (trackId: string) => void;
  onLaunchScene: (sceneIndex: number) => void;
  onStopAll: () => void;
  onBackToArrangement: () => void;
  onCreateSessionClip: (trackId: string, sceneIndex: number) => void;
  onEditSessionClip: (trackId: string, sceneIndex: number) => void;
  onStampClipToArrangement: (trackId: string, clip: Clip) => void;
  onUpdateTrack: (trackId: string, patch: Partial<Track>) => void;
  onAddScene: () => void;
}

export const SessionView: React.FC<SessionViewProps> = ({
  project,
  telemetry,
  selectedTrackId,
  onSelectTrack,
  onLaunchClip,
  onStopTrack,
  onLaunchScene,
  onStopAll,
  onBackToArrangement,
  onCreateSessionClip,
  onEditSessionClip,
  onStampClipToArrangement,
  onUpdateTrack,
  onAddScene,
}) => {
  const sceneNames = project.sceneNames?.length
    ? project.sceneNames
    : ['1. Intro', '2. Full Groove', '3. Breakdown', '4. Outro'];

  const anyInSession = project.tracks.some((t) => t.playbackSource === 'session');

  return (
    <div className="session-view-wrap">
      {/* Session Top Header Bar */}
      <div className="arrangement-toolbar">
        <div style={{ display: 'flex', alignItems: 'center', gap: 8 }}>
          <span style={{ fontWeight: 700, fontSize: 11.5, color: '#a5b4fc' }}>
            SESSION CLIP LAUNCHER (ABLETON HYBRID MODE)
          </span>
          <span style={{ fontSize: 10.5, color: 'var(--text-muted)' }}>
            Klik ▶ pada clip untuk jamming loop, atau klik ▶ Scene di kanan untuk jalankan 1 baris sekaligus!
          </span>
        </div>
        <div style={{ display: 'flex', alignItems: 'center', gap: 6 }}>
          <button className="studio-btn subtle" style={{ height: 24 }} onClick={onAddScene}>
            <Plus size={12} /> Scene
          </button>
          <button className="studio-btn subtle" style={{ height: 24 }} onClick={onStopAll}>
            <Square size={11} /> Stop All
          </button>
          <button
            className={`studio-btn ${anyInSession ? 'loop-active' : 'subtle'}`}
            style={{ height: 24 }}
            onClick={onBackToArrangement}
            title="Kembalikan semua track ke pemutaran Arrangement Timeline"
          >
            <RotateCcw size={12} /> Back to Arrangement
          </button>
        </div>
      </div>

      {/* Session Matrix: Track Columns + Master Scenes Column */}
      <div className="session-matrix-scroll">
        {project.tracks.map((track) => {
          const isSel = track.id === selectedTrackId;
          const pk = telemetry.trackPeaks?.[track.id] || { l: 0, r: 0 };
          const meterPct = Math.min(100, Math.round(Math.pow(Math.max(pk.l, pk.r), 0.58) * 100));

          return (
            <div
              key={track.id}
              className={`session-col ${isSel ? 'selected' : ''}`}
              onClick={() => onSelectTrack(track.id)}
            >
              {/* Track Column Header */}
              <div className="session-col-head" style={{ borderTop: `3px solid ${track.color}` }}>
                <div className="session-col-title">{track.name}</div>
                <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
                  <span className="track-type-tag">{track.type}</span>
                  {track.playbackSource === 'session' && (
                    <span className="status-badge-ok" style={{ fontSize: 8.5 }}>
                      LIVE
                    </span>
                  )}
                </div>
              </div>

              {/* Scene Clip Slots */}
              <div className="session-slots-list">
                {sceneNames.map((_, sceneIdx) => {
                  const slot = track.sessionSlots.find((s) => s.sceneIndex === sceneIdx);
                  const clip = slot?.clip || null;
                  const isPlayingSlot =
                    telemetry.isPlaying &&
                    track.playbackSource === 'session' &&
                    track.activeSessionScene === sceneIdx &&
                    Boolean(clip);

                  return (
                    <div
                      key={sceneIdx}
                      className={`session-slot ${clip ? 'has-clip' : 'empty'} ${isPlayingSlot ? 'playing' : ''}`}
                      style={
                        clip
                          ? {
                              borderColor: isPlayingSlot ? '#4ade80' : `${track.color}88`,
                              background: isPlayingSlot ? `${track.color}42` : `${track.color}1e`,
                            }
                          : undefined
                      }
                    >
                      {clip ? (
                        <>
                          <button
                            className={`slot-play-btn ${isPlayingSlot ? 'active' : ''}`}
                            onClick={(e) => {
                              e.stopPropagation();
                              if (isPlayingSlot) onStopTrack(track.id);
                              else onLaunchClip(track.id, sceneIdx);
                            }}
                            title={isPlayingSlot ? 'Stop Clip' : 'Launch Clip Loop'}
                          >
                            {isPlayingSlot ? <Square size={10} fill="currentColor" /> : <Play size={11} fill="currentColor" />}
                          </button>

                          <div
                            className="slot-clip-name"
                            onDoubleClick={(e) => {
                              e.stopPropagation();
                              onEditSessionClip(track.id, sceneIdx);
                            }}
                            title={`${clip.name} (${clip.lengthBeats} beats) — Double-click untuk edit di Piano Roll`}
                          >
                            <div>{clip.name}</div>
                            <span style={{ fontSize: 9, opacity: 0.7 }}>{clip.lengthBeats}b</span>
                          </div>

                          <div className="slot-mini-actions" onClick={(e) => e.stopPropagation()}>
                            {clip.kind === 'midi' && (
                              <button
                                className="slot-icon-btn"
                                onClick={() => onEditSessionClip(track.id, sceneIdx)}
                                title="Edit di Piano Roll"
                              >
                                <Edit3 size={10} />
                              </button>
                            )}
                            <button
                              className="slot-icon-btn"
                              onClick={() => onStampClipToArrangement(track.id, clip)}
                              title="Kirim / Stamp Clip ke Arrangement Timeline"
                            >
                              <ArrowRightCircle size={10} />
                            </button>
                          </div>
                        </>
                      ) : (
                        <div className="slot-empty-row">
                          <button
                            className="slot-stop-empty"
                            onClick={(e) => {
                              e.stopPropagation();
                              onStopTrack(track.id);
                            }}
                            title="Stop Track"
                          >
                            <Square size={9} />
                          </button>
                          {track.type !== 'audio' && (
                            <button
                              className="slot-create-btn"
                              onClick={(e) => {
                                e.stopPropagation();
                                onCreateSessionClip(track.id, sceneIdx);
                              }}
                              title="Buat Session MIDI Loop baru di slot ini"
                            >
                              <Plus size={10} /> New Loop
                            </button>
                          )}
                        </div>
                      )}
                    </div>
                  );
                })}
              </div>

              {/* Track Session Footer (Stop + Mini Mixer + Meter) */}
              <div className="session-col-foot" onClick={(e) => e.stopPropagation()}>
                <div style={{ display: 'flex', alignItems: 'center', gap: 4 }}>
                  <button
                    className="mini-toggle"
                    onClick={() => onStopTrack(track.id)}
                    title="Stop Clip Track Ini"
                  >
                    ■
                  </button>
                  <button
                    className={`mini-toggle ${track.muted ? 'mute-on' : ''}`}
                    onClick={() => onUpdateTrack(track.id, { muted: !track.muted })}
                  >
                    M
                  </button>
                  <button
                    className={`mini-toggle ${track.solo ? 'solo-on' : ''}`}
                    onClick={() => onUpdateTrack(track.id, { solo: !track.solo })}
                  >
                    S
                  </button>
                  <div className="session-h-meter">
                    <div className="session-h-meter-fill" style={{ width: `${meterPct}%` }} />
                  </div>
                </div>
                <input
                  type="range"
                  className="studio-range"
                  min={-48}
                  max={6}
                  step={0.5}
                  value={track.volumeDb}
                  onChange={(e) => onUpdateTrack(track.id, { volumeDb: Number(e.target.value) })}
                />
              </div>
            </div>
          );
        })}

        {/* Master Scenes Launcher Column (Right Side, Ableton-style) */}
        <div className="session-col master-scenes-col">
          <div className="session-col-head" style={{ borderTop: '3px solid var(--accent-amber)' }}>
            <div className="session-col-title" style={{ color: '#fbbf24' }}>
              SCENES
            </div>
            <span style={{ fontSize: 9.5, color: 'var(--text-muted)' }}>Master Launch</span>
          </div>

          <div className="session-slots-list">
            {sceneNames.map((name, idx) => (
              <button
                key={idx}
                className="scene-launch-btn"
                onClick={() => onLaunchScene(idx)}
                title={`Launch semua clip di baris "${name}" bersamaan`}
              >
                <Play size={11} fill="currentColor" />
                <span>{name}</span>
              </button>
            ))}
          </div>

          <div className="session-col-foot">
            <button className="studio-btn subtle" style={{ width: '100%', height: 26 }} onClick={onStopAll}>
              <Square size={11} /> Stop All Clips
            </button>
          </div>
        </div>
      </div>
    </div>
  );
};
