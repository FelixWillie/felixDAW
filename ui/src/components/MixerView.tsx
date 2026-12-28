import React from 'react';
import { ProjectState, TelemetryFrame, Track } from '../types/daw';

interface MixerViewProps {
  project: ProjectState;
  telemetry: TelemetryFrame;
  selectedTrackId: string | null;
  onSelectTrack: (trackId: string) => void;
  onUpdateTrack: (trackId: string, patch: Partial<Track>) => void;
  onUpdateMasterVolume: (db: number) => void;
}

function toMeterPercent(peak: number): number {
  return Math.min(100, Math.round(Math.pow(Math.max(0, peak), 0.58) * 100));
}

export const MixerView: React.FC<MixerViewProps> = ({
  project,
  telemetry,
  selectedTrackId,
  onSelectTrack,
  onUpdateTrack,
  onUpdateMasterVolume,
}) => {
  return (
    <div className="mixer-console">
      {project.tracks.map((track) => {
        const isSel = track.id === selectedTrackId;
        const pk = telemetry.trackPeaks?.[track.id] || { l: 0, r: 0 };
        const activeFxCount =
          (track.fx.eqEnabled ? 1 : 0) +
          (track.fx.compEnabled ? 1 : 0) +
          (track.fx.delayEnabled ? 1 : 0) +
          (track.fx.reverbEnabled ? 1 : 0) +
          track.plugins.filter((p) => !p.bypassed).length;

        return (
          <div
            key={track.id}
            className={`mixer-strip ${isSel ? 'selected' : ''}`}
            onClick={() => onSelectTrack(track.id)}
          >
            <div style={{ borderTop: `3px solid ${track.color}`, paddingTop: 4 }}>
              <div
                style={{
                  fontWeight: 700,
                  fontSize: 11.5,
                  whiteSpace: 'nowrap',
                  overflow: 'hidden',
                  textOverflow: 'ellipsis',
                }}
              >
                {track.name}
              </div>
              <div style={{ fontSize: 9.5, color: 'var(--text-muted)' }}>
                {activeFxCount} FX • {track.plugins.length} VST3
              </div>
            </div>

            {/* Pan Control */}
            <div
              style={{ display: 'flex', flexDirection: 'column', gap: 2 }}
              onClick={(e) => e.stopPropagation()}
            >
              <div
                style={{
                  display: 'flex',
                  justifyContent: 'space-between',
                  fontSize: 9.5,
                  color: 'var(--text-muted)',
                  fontFamily: 'var(--font-mono)',
                }}
              >
                <span>PAN</span>
                <span>
                  {Math.abs(track.pan) < 0.04
                    ? 'C'
                    : track.pan < 0
                      ? `L${Math.round(-track.pan * 100)}`
                      : `R${Math.round(track.pan * 100)}`}
                </span>
              </div>
              <input
                type="range"
                className="studio-range"
                min={-1}
                max={1}
                step={0.05}
                value={track.pan}
                onChange={(e) => onUpdateTrack(track.id, { pan: Number(e.target.value) })}
              />
            </div>

            {/* Fader + Dual Stereo Meter */}
            <div className="mixer-fader-area" onClick={(e) => e.stopPropagation()}>
              <input
                type="range"
                className="vertical-fader"
                min={-60}
                max={6}
                step={0.5}
                value={track.volumeDb}
                onChange={(e) => onUpdateTrack(track.id, { volumeDb: Number(e.target.value) })}
              />
              <div className="stereo-meter">
                <div className="stereo-meter-bar">
                  <div
                    className="stereo-meter-fill"
                    style={{ height: `${toMeterPercent(pk.l)}%` }}
                  />
                </div>
                <div className="stereo-meter-bar">
                  <div
                    className="stereo-meter-fill"
                    style={{ height: `${toMeterPercent(pk.r)}%` }}
                  />
                </div>
              </div>
            </div>

            <div
              style={{
                textAlign: 'center',
                fontFamily: 'var(--font-mono)',
                fontSize: 10.5,
                color: 'var(--text-secondary)',
              }}
            >
              {track.volumeDb <= -59 ? '-∞ dB' : `${track.volumeDb.toFixed(1)} dB`}
            </div>

            <div
              style={{ display: 'flex', justifyContent: 'center', gap: 6 }}
              onClick={(e) => e.stopPropagation()}
            >
              <button
                className={`mini-toggle ${track.muted ? 'mute-on' : ''}`}
                style={{ width: 32 }}
                onClick={() => onUpdateTrack(track.id, { muted: !track.muted })}
              >
                M
              </button>
              <button
                className={`mini-toggle ${track.solo ? 'solo-on' : ''}`}
                style={{ width: 32 }}
                onClick={() => onUpdateTrack(track.id, { solo: !track.solo })}
              >
                S
              </button>
            </div>
          </div>
        );
      })}

      {/* Master Channel Strip */}
      <div className="mixer-strip master">
        <div style={{ borderTop: '3px solid var(--accent-amber)', paddingTop: 4 }}>
          <div style={{ fontWeight: 800, fontSize: 12, color: '#fbbf24' }}>MASTER</div>
          <div style={{ fontSize: 9.5, color: 'var(--text-muted)' }}>Stereo Out 1-2</div>
        </div>

        <div className="mixer-fader-area">
          <input
            type="range"
            className="vertical-fader"
            min={-60}
            max={6}
            step={0.5}
            value={project.masterVolumeDb}
            onChange={(e) => onUpdateMasterVolume(Number(e.target.value))}
          />
          <div className="stereo-meter">
            <div className="stereo-meter-bar">
              <div
                className="stereo-meter-fill"
                style={{ height: `${toMeterPercent(telemetry.masterPeakL)}%` }}
              />
            </div>
            <div className="stereo-meter-bar">
              <div
                className="stereo-meter-fill"
                style={{ height: `${toMeterPercent(telemetry.masterPeakR)}%` }}
              />
            </div>
          </div>
        </div>

        <div
          style={{
            textAlign: 'center',
            fontFamily: 'var(--font-mono)',
            fontSize: 10.5,
            color: '#fde68a',
          }}
        >
          {project.masterVolumeDb.toFixed(1)} dB
        </div>

        <div style={{ fontSize: 9.5, textAlign: 'center', color: 'var(--text-muted)' }}>
          Limiter Active
        </div>
      </div>
    </div>
  );
};
