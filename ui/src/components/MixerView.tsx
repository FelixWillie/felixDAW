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

            {/* Aux Sends A (Reverb) & B (Delay) */}
            <div
              style={{ display: 'flex', flexDirection: 'column', gap: 3 }}
              onClick={(e) => e.stopPropagation()}
            >
              <div
                style={{
                  display: 'flex',
                  justifyContent: 'space-between',
                  fontSize: 9,
                  color: '#c084fc',
                  fontFamily: 'var(--font-mono)',
                }}
                title="Send A: Kirim sebagian sinyal ke Global Studio Reverb Return Bus"
              >
                <span>SND A</span>
                <span>{Math.round((track.sendReverb ?? 0) * 100)}%</span>
              </div>
              <input
                type="range"
                className="studio-range"
                style={{ accentColor: '#c084fc' }}
                min={0}
                max={1}
                step={0.02}
                value={track.sendReverb ?? 0}
                onChange={(e) => onUpdateTrack(track.id, { sendReverb: Number(e.target.value) })}
              />
              <div
                style={{
                  display: 'flex',
                  justifyContent: 'space-between',
                  fontSize: 9,
                  color: '#2dd4bf',
                  fontFamily: 'var(--font-mono)',
                }}
                title="Send B: Kirim sebagian sinyal ke Global Tempo Delay Return Bus"
              >
                <span>SND B</span>
                <span>{Math.round((track.sendDelay ?? 0) * 100)}%</span>
              </div>
              <input
                type="range"
                className="studio-range"
                style={{ accentColor: '#2dd4bf' }}
                min={0}
                max={1}
                step={0.02}
                value={track.sendDelay ?? 0}
                onChange={(e) => onUpdateTrack(track.id, { sendDelay: Number(e.target.value) })}
              />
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
                  fontSize: 9,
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
            <div className="mixer-fader-area" style={{ minHeight: 82 }} onClick={(e) => e.stopPropagation()}>
              <input
                type="range"
                className="vertical-fader"
                style={{ height: 82 }}
                min={-60}
                max={6}
                step={0.5}
                value={track.volumeDb}
                onChange={(e) => onUpdateTrack(track.id, { volumeDb: Number(e.target.value) })}
              />
              <div className="stereo-meter" style={{ height: 82 }}>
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
                fontSize: 10,
                color: 'var(--text-secondary)',
              }}
            >
              {track.volumeDb <= -59 ? '-∞ dB' : `${track.volumeDb.toFixed(1)} dB`}
            </div>

            <div
              style={{ display: 'flex', justifyContent: 'center', gap: 5 }}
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

      {/* Aux Return A: Global Studio Reverb */}
      <div className="mixer-strip" style={{ borderColor: 'rgba(192,132,252,0.45)', background: '#1a1826' }}>
        <div style={{ borderTop: '3px solid #c084fc', paddingTop: 4 }}>
          <div style={{ fontWeight: 700, fontSize: 11, color: '#d8b4fe' }}>RET A: HALL</div>
          <div style={{ fontSize: 9, color: 'var(--text-muted)' }}>Global Reverb Bus</div>
        </div>
        <div style={{ display: 'flex', flexDirection: 'column', gap: 3 }}>
          <span style={{ fontSize: 9, color: 'var(--text-muted)' }}>
            Room: {Math.round(ret.reverbRoomSize * 100)}%
          </span>
          <input
            type="range"
            className="studio-range"
            style={{ accentColor: '#c084fc' }}
            min={0.15}
            max={0.96}
            step={0.02}
            value={ret.reverbRoomSize}
            onChange={(e) => onUpdateReturnBus({ reverbRoomSize: Number(e.target.value) })}
          />
        </div>
        <div className="mixer-fader-area" style={{ minHeight: 92 }}>
          <input
            type="range"
            className="vertical-fader"
            style={{ height: 92, accentColor: '#c084fc' }}
            min={-48}
            max={6}
            step={0.5}
            value={ret.reverbReturnDb}
            onChange={(e) => onUpdateReturnBus({ reverbReturnDb: Number(e.target.value) })}
          />
        </div>
        <div style={{ textAlign: 'center', fontFamily: 'var(--font-mono)', fontSize: 10, color: '#d8b4fe' }}>
          {ret.reverbReturnDb.toFixed(1)} dB
        </div>
      </div>

      {/* Aux Return B: Global Tempo Delay */}
      <div className="mixer-strip" style={{ borderColor: 'rgba(45,212,191,0.45)', background: '#152024' }}>
        <div style={{ borderTop: '3px solid #2dd4bf', paddingTop: 4 }}>
          <div style={{ fontWeight: 700, fontSize: 11, color: '#5eead4' }}>RET B: DELAY</div>
          <div style={{ fontSize: 9, color: 'var(--text-muted)' }}>Tempo Ping-Pong</div>
        </div>
        <div style={{ display: 'flex', flexDirection: 'column', gap: 3 }}>
          <span style={{ fontSize: 9, color: 'var(--text-muted)' }}>
            FB: {Math.round(ret.delayFeedback * 100)}%
          </span>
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
        </div>
        <div className="mixer-fader-area" style={{ minHeight: 92 }}>
          <input
            type="range"
            className="vertical-fader"
            style={{ height: 92, accentColor: '#2dd4bf' }}
            min={-48}
            max={6}
            step={0.5}
            value={ret.delayReturnDb}
            onChange={(e) => onUpdateReturnBus({ delayReturnDb: Number(e.target.value) })}
          />
        </div>
        <div style={{ textAlign: 'center', fontFamily: 'var(--font-mono)', fontSize: 10, color: '#5eead4' }}>
          {ret.delayReturnDb.toFixed(1)} dB
        </div>
      </div>

      {/* Master Channel Strip */}
      <div className="mixer-strip master">
        <div style={{ borderTop: '3px solid var(--accent-amber)', paddingTop: 4 }}>
          <div style={{ fontWeight: 800, fontSize: 12, color: '#fbbf24' }}>MASTER</div>
          <div style={{ fontSize: 9.5, color: 'var(--text-muted)' }}>
            {lufs <= -65 ? '-∞' : `${lufs.toFixed(1)} LUFS`}
          </div>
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
          Lim {project.masterBus?.limiterCeilingDb?.toFixed(1) ?? '-0.8'} dB
        </div>
      </div>
    </div>
  );
};
