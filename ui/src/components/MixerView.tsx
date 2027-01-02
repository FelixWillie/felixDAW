import React from 'react';
import {
  ProjectState,
  ReturnBusParams,
  TelemetryFrame,
  Track,
  createDefaultReturnBus,
} from '../types/daw';

interface MixerViewProps {
  project: ProjectState;
  telemetry: TelemetryFrame;
  selectedTrackId: string | null;
  onSelectTrack: (trackId: string) => void;
  onUpdateTrack: (trackId: string, patch: Partial<Track>) => void;
  onUpdateMasterVolume: (db: number) => void;
  onUpdateReturnBus: (patch: Partial<ReturnBusParams>) => void;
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
  onUpdateReturnBus,
}) => {
  const ret = project.returnBus || createDefaultReturnBus();
  const lufs = telemetry.momentaryLufs ?? -70;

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
          (track.fx.pitchCorrection?.enabled ? 1 : 0) +
          (track.fx.creative?.gateEnabled ? 1 : 0) +
          (track.fx.creative?.deEsserEnabled ? 1 : 0) +
          (track.fx.creative?.satEnabled ? 1 : 0) +
          (track.fx.creative?.chorusEnabled ? 1 : 0) +
          track.plugins.filter((p) => !p.bypassed).length;

        const panLabel =
          Math.abs(track.pan) < 0.04
            ? 'C'
            : track.pan < 0
              ? `L${Math.round(-track.pan * 100)}`
              : `R${Math.round(track.pan * 100)}`;

        const targetBus = track.routeToBusId
          ? project.tracks.find((b) => b.id === track.routeToBusId && b.type === 'bus')
          : null;

        return (
          <div
            key={track.id}
            className={`mixer-strip ${isSel ? 'selected' : ''}`}
            onClick={() => onSelectTrack(track.id)}
          >
            <div style={{ borderTop: `3px solid ${track.color}`, paddingTop: 4, flexShrink: 0 }}>
              <div
                style={{
                  fontWeight: 700,
                  fontSize: 11,
                  whiteSpace: 'nowrap',
                  overflow: 'hidden',
                  textOverflow: 'ellipsis',
                }}
              >
                {track.name}
              </div>
              <div style={{ fontSize: 9, color: 'var(--text-muted)', whiteSpace: 'nowrap' }}>
                {activeFxCount} FX · {track.plugins.length} VST3
              </div>
            </div>

            {/* Compact Aux Sends A/B + Pan (Double-click any slider to reset!) */}
            <div className="mixer-sends-box" onClick={(e) => e.stopPropagation()}>
              <div className="mixer-mini-row" title="Send A: Global Reverb (Double-click = 0%)">
                <span style={{ color: '#c4b5fd' }}>REV</span>
                <input
                  type="range"
                  className="studio-range"
                  style={{ accentColor: '#a78bfa' }}
                  min={0}
                  max={1}
                  step={0.02}
                  value={track.sendReverb ?? 0}
                  onDoubleClick={() => onUpdateTrack(track.id, { sendReverb: 0 })}
                  onChange={(e) => onUpdateTrack(track.id, { sendReverb: Number(e.target.value) })}
                />
                <span style={{ color: '#c4b5fd' }}>{Math.round((track.sendReverb ?? 0) * 100)}%</span>
              </div>

              <div className="mixer-mini-row" title="Send B: Global Delay (Double-click = 0%)">
                <span style={{ color: '#5eead4' }}>DLY</span>
                <input
                  type="range"
                  className="studio-range"
                  style={{ accentColor: '#2dd4bf' }}
                  min={0}
                  max={1}
                  step={0.02}
                  value={track.sendDelay ?? 0}
                  onDoubleClick={() => onUpdateTrack(track.id, { sendDelay: 0 })}
                  onChange={(e) => onUpdateTrack(track.id, { sendDelay: Number(e.target.value) })}
                />
                <span style={{ color: '#5eead4' }}>{Math.round((track.sendDelay ?? 0) * 100)}%</span>
              </div>

              <div className="mixer-mini-row" title="Stereo Pan (Double-click = Center C)">
                <span style={{ color: 'var(--text-muted)' }}>PAN</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-1}
                  max={1}
                  step={0.05}
                  value={track.pan}
                  onDoubleClick={() => onUpdateTrack(track.id, { pan: 0 })}
                  onChange={(e) => onUpdateTrack(track.id, { pan: Number(e.target.value) })}
                />
                <span style={{ color: 'var(--text-secondary)' }}>{panLabel}</span>
              </div>
            </div>

            {targetBus && (
              <div className="mixer-bus-tag" title={`Routed to Group Bus: ${targetBus.name}`}>
                → {targetBus.name}
              </div>
            )}

            {/* Fader + Dual Stereo Meter (Double-click fader = 0.0 dB!) */}
            <div className="mixer-fader-area" onClick={(e) => e.stopPropagation()}>
              <input
                type="range"
                className="vertical-fader"
                min={-60}
                max={6}
                step={0.5}
                value={track.volumeDb}
                title="Volume Fader (Double-click = reset 0.0 dB)"
                onDoubleClick={() => onUpdateTrack(track.id, { volumeDb: 0 })}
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

            <div className="mixer-db-readout">
              {track.volumeDb <= -59 ? '-∞ dB' : `${track.volumeDb.toFixed(1)} dB`}
            </div>

            <div
              style={{ display: 'flex', justifyContent: 'center', gap: 4, flexShrink: 0 }}
              onClick={(e) => e.stopPropagation()}
            >
              <button
                className={`mini-toggle ${track.muted ? 'mute-on' : ''}`}
                style={{ flex: 1 }}
                onClick={() => onUpdateTrack(track.id, { muted: !track.muted })}
                title="Mute Track"
              >
                M
              </button>
              <button
                className={`mini-toggle ${track.solo ? 'solo-on' : ''}`}
                style={{ flex: 1 }}
                onClick={() => onUpdateTrack(track.id, { solo: !track.solo })}
                title="Solo Track"
              >
                S
              </button>
              {track.type !== 'bus' && (
                <button
                  className={`mini-toggle ${track.armed ? 'arm-on' : ''}`}
                  style={{ flex: 1 }}
                  onClick={() => onUpdateTrack(track.id, { armed: !track.armed })}
                  title="Record Arm"
                >
                  R
                </button>
              )}
            </div>
          </div>
        );
      })}

      {/* Aux Return A: Global Studio Reverb */}
      <div className="mixer-strip" style={{ borderColor: 'rgba(167,139,250,0.35)', background: '#121320' }}>
        <div style={{ borderTop: '3px solid #a78bfa', paddingTop: 4, flexShrink: 0 }}>
          <div style={{ fontWeight: 700, fontSize: 10.5, color: '#ddd6fe' }}>RET A · HALL</div>
          <div style={{ fontSize: 9, color: 'var(--text-muted)' }}>Global Reverb</div>
        </div>
        <div className="mixer-sends-box">
          <div className="mixer-mini-row">
            <span style={{ color: '#c4b5fd' }}>RM</span>
            <input
              type="range"
              className="studio-range"
              style={{ accentColor: '#a78bfa' }}
              min={0.15}
              max={0.96}
              step={0.02}
              value={ret.reverbRoomSize}
              onChange={(e) => onUpdateReturnBus({ reverbRoomSize: Number(e.target.value) })}
            />
            <span style={{ color: '#c4b5fd' }}>{Math.round(ret.reverbRoomSize * 100)}%</span>
          </div>
        </div>
        <div className="mixer-fader-area">
          <input
            type="range"
            className="vertical-fader"
            style={{ accentColor: '#a78bfa' }}
            min={-48}
            max={6}
            step={0.5}
            value={ret.reverbReturnDb}
            title="Return A Level (Double-click = -3.0 dB)"
            onDoubleClick={() => onUpdateReturnBus({ reverbReturnDb: -3.0 })}
            onChange={(e) => onUpdateReturnBus({ reverbReturnDb: Number(e.target.value) })}
          />
        </div>
        <div className="mixer-db-readout" style={{ color: '#ddd6fe' }}>
          {ret.reverbReturnDb.toFixed(1)} dB
        </div>
        <div style={{ height: 20, fontSize: 9, textAlign: 'center', lineHeight: '20px', color: 'var(--text-muted)' }}>
          Aux A
        </div>
      </div>

      {/* Aux Return B: Global Tempo Delay */}
      <div className="mixer-strip" style={{ borderColor: 'rgba(45,212,191,0.35)', background: '#0e181d' }}>
        <div style={{ borderTop: '3px solid #2dd4bf', paddingTop: 4, flexShrink: 0 }}>
          <div style={{ fontWeight: 700, fontSize: 10.5, color: '#99f6e4' }}>RET B · DELAY</div>
          <div style={{ fontSize: 9, color: 'var(--text-muted)' }}>Ping-Pong Sync</div>
        </div>
        <div className="mixer-sends-box">
          <div className="mixer-mini-row">
            <span style={{ color: '#5eead4' }}>FB</span>
            <input
              type="range"
              className="studio-range"
              style={{ accentColor: '#2dd4bf' }}
              min={0}
              max={0.82}
              step={0.02}
              value={ret.delayFeedback}
              onChange={(e) => onUpdateReturnBus({ delayFeedback: Number(e.target.value) })}
            />
            <span style={{ color: '#5eead4' }}>{Math.round(ret.delayFeedback * 100)}%</span>
          </div>
        </div>
        <div className="mixer-fader-area">
          <input
            type="range"
            className="vertical-fader"
            style={{ accentColor: '#2dd4bf' }}
            min={-48}
            max={6}
            step={0.5}
            value={ret.delayReturnDb}
            title="Return B Level (Double-click = -4.0 dB)"
            onDoubleClick={() => onUpdateReturnBus({ delayReturnDb: -4.0 })}
            onChange={(e) => onUpdateReturnBus({ delayReturnDb: Number(e.target.value) })}
          />
        </div>
        <div className="mixer-db-readout" style={{ color: '#99f6e4' }}>
          {ret.delayReturnDb.toFixed(1)} dB
        </div>
        <div style={{ height: 20, fontSize: 9, textAlign: 'center', lineHeight: '20px', color: 'var(--text-muted)' }}>
          Aux B
        </div>
      </div>

      {/* Master Channel Strip */}
      <div className="mixer-strip master">
        <div style={{ borderTop: '3px solid var(--accent-amber)', paddingTop: 4, flexShrink: 0 }}>
          <div style={{ fontWeight: 800, fontSize: 11.5, color: '#fde68a', letterSpacing: 0.6 }}>
            MASTER
          </div>
          <div style={{ fontSize: 9, color: 'var(--text-muted)', fontFamily: 'var(--font-mono)' }}>
            {lufs <= -65 ? '-∞' : `${lufs.toFixed(1)} LUFS`}
          </div>
        </div>

        <div className="mixer-fader-area">
          <input
            type="range"
            className="vertical-fader"
            style={{ accentColor: '#f59e0b' }}
            min={-60}
            max={6}
            step={0.5}
            value={project.masterVolumeDb}
            title="Master Fader (Double-click = -1.5 dB)"
            onDoubleClick={() => onUpdateMasterVolume(-1.5)}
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

        <div className="mixer-db-readout" style={{ color: '#fde68a', borderColor: 'rgba(245,158,11,0.3)' }}>
          {project.masterVolumeDb.toFixed(1)} dB
        </div>

        <div
          style={{
            height: 20,
            lineHeight: '20px',
            fontSize: 9,
            textAlign: 'center',
            color: 'var(--text-muted)',
            fontFamily: 'var(--font-mono)',
            whiteSpace: 'nowrap',
          }}
        >
          Lim {project.masterBus?.limiterCeilingDb?.toFixed(1) ?? '-0.8'} dB
        </div>
      </div>
    </div>
  );
};
