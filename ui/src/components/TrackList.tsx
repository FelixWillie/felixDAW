import React, { useEffect, useRef } from 'react';
import { Plus, Trash2 } from 'lucide-react';
import { TelemetryFrame, Track, TrackType } from '../types/daw';

interface TrackListProps {
  tracks: Track[];
  selectedTrackId: string | null;
  telemetry: TelemetryFrame;
  scrollTop: number;
  showTempoLane?: boolean;
  tempoAutomationEnabled?: boolean;
  baseBpm?: number;
  onToggleTempoAutomation?: () => void;
  onScrollTopChange: (y: number) => void;
  onSelectTrack: (trackId: string) => void;
  onAddTrack: (type: TrackType) => void;
  onUpdateTrack: (trackId: string, patch: Partial<Track>) => void;
  onDeleteTrack: (trackId: string) => void;
}

export const TrackList: React.FC<TrackListProps> = ({
  tracks,
  selectedTrackId,
  telemetry,
  scrollTop,
  showTempoLane = false,
  tempoAutomationEnabled = false,
  baseBpm = 122,
  onToggleTempoAutomation,
  onScrollTopChange,
  onSelectTrack,
  onAddTrack,
  onUpdateTrack,
  onDeleteTrack,
}) => {
  const listRef = useRef<HTMLDivElement | null>(null);

  useEffect(() => {
    if (listRef.current && Math.abs(listRef.current.scrollTop - scrollTop) > 1) {
      listRef.current.scrollTop = scrollTop;
    }
  }, [scrollTop]);
  return (
    <div className="track-headers-col">
      {/* Row 1 (34px): Pixel-aligned with Arrangement Toolbar */}
      <div className="track-headers-toolbar">
        <span style={{ fontSize: 10, fontWeight: 700, color: 'var(--text-secondary)', letterSpacing: 0.6 }}>
          TRACKS ({tracks.length})
        </span>
        <div style={{ display: 'flex', gap: 3 }}>
          <button
            className="studio-btn subtle"
            style={{ height: 22, padding: '0 5px', fontSize: 10 }}
            onClick={() => onAddTrack('midi')}
            title="Add MIDI Synth Track"
          >
            <Plus size={10} /> MIDI
          </button>
          <button
            className="studio-btn subtle"
            style={{ height: 22, padding: '0 5px', fontSize: 10 }}
            onClick={() => onAddTrack('drum')}
            title="Add Drum Rack Track"
          >
            <Plus size={10} /> Drum
          </button>
          <button
            className="studio-btn subtle"
            style={{ height: 22, padding: '0 5px', fontSize: 10 }}
            onClick={() => onAddTrack('audio')}
            title="Add Audio Track"
          >
            +Aud
          </button>
          <button
            className="studio-btn subtle"
            style={{ height: 22, padding: '0 5px', fontSize: 10, color: '#fbbf24', borderColor: 'rgba(245,158,11,0.4)' }}
            onClick={() => onAddTrack('bus')}
            title="Add Group / Subgroup Bus Track"
          >
            +Bus
          </button>
        </div>
      </div>

      {/* Row 2 (28px): Pixel-aligned with Timeline Ruler so Track 1 sits flush! */}
      <div className="track-headers-ruler-spacer">
        <span>Channel</span>
        <span>M / S / R · Level</span>
      </div>

      {showTempoLane && (
        <div
          style={{
            height: 54,
            flexShrink: 0,
            background: '#171412',
            borderBottom: '1px solid rgba(245, 158, 11, 0.45)',
            borderLeft: '3px solid #f59e0b',
            padding: '6px 10px',
            display: 'flex',
            flexDirection: 'column',
            justifyContent: 'space-between',
          }}
        >
          <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
            <span style={{ fontSize: 10.5, fontWeight: 700, color: '#fbbf24' }}>
              GLOBAL TEMPO MAP
            </span>
            <button
              className={`toggle-chip ${tempoAutomationEnabled ? 'on' : ''}`}
              style={{ height: 18, fontSize: 9.5 }}
              onClick={onToggleTempoAutomation}
            >
              {tempoAutomationEnabled ? 'AUTO ON' : 'FIXED'}
            </button>
          </div>
          <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', fontSize: 10, color: 'var(--text-muted)' }}>
            <span>Range: 60–200 BPM</span>
            <span style={{ color: '#fde68a', fontFamily: 'var(--font-mono)', fontWeight: 700 }}>
              {Math.round(tempoAutomationEnabled ? (telemetry.currentBpm ?? baseBpm) : baseBpm)} BPM
            </span>
          </div>
        </div>
      )}

      <div
        ref={listRef}
        className="track-headers-list"
        onScroll={(e) => onScrollTopChange(e.currentTarget.scrollTop)}
      >
        {tracks.map((track) => {
          const isSelected = track.id === selectedTrackId;
          const peakObj = telemetry.trackPeaks?.[track.id];
          const peak = peakObj ? Math.max(peakObj.l, peakObj.r) : 0;
          const meterPct = Math.min(100, Math.round(Math.pow(peak, 0.6) * 100));

          return (
            <div
              key={track.id}
              className={`track-header-row ${isSelected ? 'selected' : ''}`}
              onClick={() => onSelectTrack(track.id)}
            >
              <div className="track-color-bar" style={{ background: track.color }} />

              <div className="track-header-content">
                <div className="track-top-line">
                  <input
                    className="track-name-input"
                    value={track.name}
                    onClick={(e) => e.stopPropagation()}
                    onChange={(e) => onUpdateTrack(track.id, { name: e.target.value })}
                  />
                  <span
                    className="track-type-tag"
                    style={
                      track.type === 'bus'
                        ? { color: '#fbbf24', borderColor: 'rgba(245,158,11,0.5)' }
                        : undefined
                    }
                  >
                    {track.type === 'bus'
                      ? 'BUS'
                      : track.type === 'audio'
                        ? track.inputChannel >= 0
                          ? `IN ${track.inputChannel + 1}${track.inputStereo ? `-${track.inputChannel + 2}` : ''}`
                          : 'AUDIO'
                        : track.instrumentType === 'vst3'
                          ? 'VST3'
                          : track.instrumentType === 'sampler'
                            ? 'SMPL'
                            : track.instrumentType === 'electric_piano'
                              ? 'EP'
                              : track.type}
                  </span>
                </div>

                <div className="track-controls-line" onClick={(e) => e.stopPropagation()}>
                  <button
                    className={`mini-toggle ${track.muted ? 'mute-on' : ''}`}
                    onClick={() => onUpdateTrack(track.id, { muted: !track.muted })}
                    title="Mute Track"
                  >
                    M
                  </button>
                  <button
                    className={`mini-toggle ${track.solo ? 'solo-on' : ''}`}
                    onClick={() => onUpdateTrack(track.id, { solo: !track.solo })}
                    title="Solo Track"
                  >
                    S
                  </button>
                  <button
                    className={`mini-toggle ${track.armed ? 'arm-on' : ''}`}
                    onClick={() => onUpdateTrack(track.id, { armed: !track.armed })}
                    title="Record Arm"
                  >
                    R
                  </button>

                  <input
                    type="range"
                    className="studio-range"
                    min={-48}
                    max={6}
                    step={0.5}
                    value={track.volumeDb}
                    onDoubleClick={() => onUpdateTrack(track.id, { volumeDb: 0 })}
                    onChange={(e) => onUpdateTrack(track.id, { volumeDb: Number(e.target.value) })}
                    title={`Volume: ${track.volumeDb.toFixed(1)} dB (Double-click = reset 0.0 dB)`}
                    style={{ marginLeft: 4 }}
                  />

                  <button
                    className="studio-btn subtle danger icon-only"
                    style={{ width: 20, height: 20 }}
                    onClick={() => onDeleteTrack(track.id)}
                    title="Delete Track"
                  >
                    <Trash2 size={11} />
                  </button>
                </div>
              </div>

              <div className="track-meter-wrap" title="Live Output Level">
                <div className="track-meter-fill" style={{ height: `${meterPct}%` }} />
              </div>
            </div>
          );
        })}
      </div>
    </div>
  );
};
