import React, { useEffect, useRef } from 'react';
import { MasterBusParams, TelemetryFrame, createDefaultMasterBus } from '../types/daw';
import { useCanvasSize } from '../hooks/useCanvasSize';

interface SpectrumMasterViewProps {
  masterBus: MasterBusParams;
  telemetry: TelemetryFrame;
  onUpdateMasterBus: (patch: Partial<MasterBusParams>) => void;
}

const FREQ_ZONES = [
  { label: 'SUB', sub: '45–80Hz', startRatio: 0.0, endRatio: 0.14 },
  { label: 'BASS', sub: '80–250Hz', startRatio: 0.14, endRatio: 0.32 },
  { label: 'LOW-MID', sub: '250–800Hz', startRatio: 0.32, endRatio: 0.50 },
  { label: 'MID / VOCAL', sub: '800–2.5k', startRatio: 0.50, endRatio: 0.68 },
  { label: 'PRESENCE', sub: '2.5–6k', startRatio: 0.68, endRatio: 0.84 },
  { label: 'AIR', sub: '6–18k', startRatio: 0.84, endRatio: 1.0 },
];

export const SpectrumMasterView: React.FC<SpectrumMasterViewProps> = ({
  masterBus,
  telemetry,
  onUpdateMasterBus,
}) => {
  const wrapRef = useRef<HTMLDivElement | null>(null);
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const canvasSize = useCanvasSize(wrapRef);
  const mb = masterBus || createDefaultMasterBus();

  useEffect(() => {
    const canvas = canvasRef.current;
    const wrap = wrapRef.current;
    if (!canvas || !wrap) return;

    const width = wrap.clientWidth;
    const height = wrap.clientHeight;
    const dpr = window.devicePixelRatio || 1;
    if (canvas.width !== Math.floor(width * dpr) || canvas.height !== Math.floor(height * dpr)) {
      canvas.width = Math.floor(width * dpr);
      canvas.height = Math.floor(height * dpr);
      canvas.style.width = `${width}px`;
      canvas.style.height = `${height}px`;
    }

    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    ctx.save();
    ctx.scale(dpr, dpr);

    // Nocturnal night-sky background
    const bgGrad = ctx.createLinearGradient(0, 0, 0, height);
    bgGrad.addColorStop(0, '#090d16');
    bgGrad.addColorStop(1, '#0b141a');
    ctx.fillStyle = bgGrad;
    ctx.fillRect(0, 0, width, height);

    const padBottom = 24;
    const padTop = 18;
    const plotH = Math.max(40, height - padBottom - padTop);

    // Frequency Zone Guides (Beginner Visual Aid!)
    ctx.font = '600 9.5px JetBrains Mono, Consolas, monospace';
    FREQ_ZONES.forEach((z, idx) => {
      const x0 = z.startRatio * width;
      const x1 = z.endRatio * width;
      if (idx % 2 === 1) {
        ctx.fillStyle = 'rgba(255,255,255,0.018)';
        ctx.fillRect(x0, padTop, x1 - x0, plotH);
      }
      ctx.strokeStyle = '#1f2533';
      ctx.beginPath();
      ctx.moveTo(x0, padTop);
      ctx.lineTo(x0, height - padBottom);
      ctx.stroke();

      ctx.fillStyle = '#64748b';
      ctx.fillText(z.label, x0 + 6, 12);
      ctx.fillStyle = '#475569';
      ctx.fillText(z.sub, x0 + 6, height - 8);
    });

    // Horizontal dB gridlines
    for (let g = 0; g <= 4; g++) {
      const y = padTop + (plotH * g) / 4;
      ctx.strokeStyle = g === 2 ? '#293245' : '#181e2a';
      ctx.beginPath();
      ctx.moveTo(0, y);
      ctx.lineTo(width, y);
      ctx.stroke();
    }

    // 32-Band Real-Time FFT Bars + Smooth Glow Envelope
    const bands = telemetry.spectrumBands && telemetry.spectrumBands.length > 0
      ? telemetry.spectrumBands
      : new Array(32).fill(0);

    const barGap = 3;
    const barW = Math.max(4, width / bands.length - barGap);

    const grad = ctx.createLinearGradient(0, padTop, 0, padTop + plotH);
    grad.addColorStop(0, '#f43f5e');
    grad.addColorStop(0.28, '#f59e0b');
    grad.addColorStop(0.6, '#38bdf8');
    grad.addColorStop(1, '#22c55e');

    ctx.beginPath();
    bands.forEach((val, i) => {
      const clamped = Math.min(1, Math.max(0, val));
      const bh = clamped * plotH;
      const bx = i * (width / bands.length) + barGap / 2;
      const by = padTop + plotH - bh;

      ctx.fillStyle = grad;
      ctx.globalAlpha = 0.72;
      ctx.fillRect(bx, by, barW, bh);
      ctx.globalAlpha = 1;

      const cx = bx + barW / 2;
      if (i === 0) ctx.moveTo(cx, by);
      else ctx.lineTo(cx, by);
    });

    ctx.strokeStyle = '#7dd3fc';
    ctx.lineWidth = 1.6;
    ctx.stroke();

    // Master 3-Band EQ Curve Overlay (when enabled)
    if (mb.eqEnabled) {
      const midY = padTop + plotH * 0.5;
      ctx.strokeStyle = '#f59e0b';
      ctx.lineWidth = 2;
      ctx.beginPath();
      for (let px = 0; px <= width; px += 6) {
        const normX = px / width;
        const lowWeight = Math.max(0, 1 - normX * 2.8);
        const midWeight = Math.exp(-Math.pow((normX - 0.52) / 0.22, 2));
        const highWeight = Math.max(0, (normX - 0.58) * 2.4);
        const db = mb.eqLowDb * lowWeight + mb.eqMidDb * midWeight + mb.eqHighDb * highWeight;
        const ey = midY - (db / 12) * (plotH * 0.36);
        if (px === 0) ctx.moveTo(px, ey);
        else ctx.lineTo(px, ey);
      }
      ctx.stroke();
    }

    ctx.restore();
  }, [telemetry.spectrumBands, mb.eqEnabled, mb.eqLowDb, mb.eqMidDb, mb.eqHighDb, canvasSize.width, canvasSize.height]);

  const lufs = telemetry.momentaryLufs ?? -70;
  const grDb = telemetry.limiterGrDb ?? 0;
  const lufsColor = lufs > -9 ? '#f87171' : lufs > -16 ? '#4ade80' : '#38bdf8';

  const applyMasterPreset = (id: string) => {
    if (id === 'flat') {
      onUpdateMasterBus({
        eqEnabled: false,
        eqLowDb: 0,
        eqMidDb: 0,
        eqHighDb: 0,
        glueCompEnabled: false,
        stereoWidth: 1.0,
        limiterEnabled: true,
        limiterCeilingDb: -0.8,
      });
    } else if (id === 'streaming') {
      onUpdateMasterBus({
        eqEnabled: true,
        eqLowDb: 1.0,
        eqMidDb: 0.0,
        eqHighDb: 1.5,
        glueCompEnabled: true,
        glueThresholdDb: -14,
        glueRatio: 2.5,
        stereoWidth: 1.12,
        limiterEnabled: true,
        limiterCeilingDb: -1.0,
      });
    } else if (id === 'club') {
      onUpdateMasterBus({
        eqEnabled: true,
        eqLowDb: 2.5,
        eqMidDb: -0.5,
        eqHighDb: 2.0,
        glueCompEnabled: true,
        glueThresholdDb: -11,
        glueRatio: 3.5,
        stereoWidth: 1.2,
        limiterEnabled: true,
        limiterCeilingDb: -0.3,
      });
    }
  };

  return (
    <div style={{ flex: 1, display: 'flex', minHeight: 0, background: '#11141c' }}>
      {/* Left: Live 512-pt FFT Frequency Spectrum Analyzer */}
      <div style={{ flex: 1, minWidth: 0, display: 'flex', flexDirection: 'column', borderRight: '1px solid var(--border-subtle)' }}>
        <div
          style={{
            height: 28,
            padding: '0 10px',
            background: '#161a23',
            borderBottom: '1px solid var(--border-subtle)',
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'space-between',
          }}
        >
          <span style={{ fontWeight: 700, fontSize: 11, color: '#7dd3fc' }}>
            LIVE MASTER FFT SPECTRUM ANALYZER (512-pt)
          </span>
          <div style={{ display: 'flex', gap: 14, fontFamily: 'var(--font-mono)', fontSize: 11 }}>
            <span>
              LOUDNESS:{' '}
              <strong style={{ color: lufsColor }}>
                {lufs <= -65 ? '-∞' : lufs.toFixed(1)} LUFS
              </strong>
            </span>
            <span>
              LIMITER GR:{' '}
              <strong style={{ color: grDb < -0.2 ? '#fbbf24' : '#94a3b8' }}>
                {grDb.toFixed(1)} dB
              </strong>
            </span>
          </div>
        </div>
        <div ref={wrapRef} style={{ flex: 1, minHeight: 0, position: 'relative', overflow: 'hidden' }}>
          <canvas ref={canvasRef} style={{ display: 'block' }} />
        </div>
      </div>

      {/* Right: Mastering Bus Chain (Master EQ, Glue Comp, Stereo Width, Limiter) */}
      <div
        style={{
          width: 340,
          minWidth: 320,
          padding: 10,
          overflowY: 'auto',
          display: 'flex',
          flexDirection: 'column',
          gap: 8,
          background: 'var(--bg-panel)',
        }}
      >
        <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 6 }}>
          <span style={{ fontWeight: 700, fontSize: 11.5, color: '#fbbf24' }}>MASTERING BUS</span>
          <select
            className="studio-select"
            style={{ height: 22, padding: '0 6px', fontSize: 10.5 }}
            defaultValue=""
            onChange={(e) => applyMasterPreset(e.target.value)}
          >
            <option value="" disabled>
              Master Preset...
            </option>
            <option value="streaming">Streaming Polish (-1.0 dB)</option>
            <option value="club">Warm Club Punch (-0.3 dB)</option>
            <option value="flat">Flat / Reset Netral</option>
          </select>
        </div>

        {/* Master 3-Band EQ */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11 }}>Master Tone EQ</span>
            <button
              className={`toggle-chip ${mb.eqEnabled ? 'on' : ''}`}
              onClick={() => onUpdateMasterBus({ eqEnabled: !mb.eqEnabled })}
            >
              {mb.eqEnabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {mb.eqEnabled && (
            <>
              <div className="param-row" title="Double-click = reset 0 dB">
                <span className="param-label">Low</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-6}
                  max={6}
                  step={0.5}
                  value={mb.eqLowDb}
                  onDoubleClick={() => onUpdateMasterBus({ eqLowDb: 0 })}
                  onChange={(e) => onUpdateMasterBus({ eqLowDb: Number(e.target.value) })}
                />
                <span className="param-value">{mb.eqLowDb.toFixed(1)}dB</span>
              </div>
              <div className="param-row" title="Double-click = reset 0 dB">
                <span className="param-label">Mid</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-6}
                  max={6}
                  step={0.5}
                  value={mb.eqMidDb}
                  onDoubleClick={() => onUpdateMasterBus({ eqMidDb: 0 })}
                  onChange={(e) => onUpdateMasterBus({ eqMidDb: Number(e.target.value) })}
                />
                <span className="param-value">{mb.eqMidDb.toFixed(1)}dB</span>
              </div>
              <div className="param-row" title="Double-click = reset 0 dB">
                <span className="param-label">High</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-6}
                  max={6}
                  step={0.5}
                  value={mb.eqHighDb}
                  onDoubleClick={() => onUpdateMasterBus({ eqHighDb: 0 })}
                  onChange={(e) => onUpdateMasterBus({ eqHighDb: Number(e.target.value) })}
                />
                <span className="param-value">{mb.eqHighDb.toFixed(1)}dB</span>
              </div>
            </>
          )}
        </div>

        {/* Glue Bus Compressor */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11 }}>Bus Glue Compressor</span>
            <button
              className={`toggle-chip ${mb.glueCompEnabled ? 'on' : ''}`}
              onClick={() => onUpdateMasterBus({ glueCompEnabled: !mb.glueCompEnabled })}
            >
              {mb.glueCompEnabled ? 'ON' : 'BYP'}
            </button>
          </div>
          {mb.glueCompEnabled && (
            <>
              <div className="param-row">
                <span className="param-label">Threshold</span>
                <input
                  type="range"
                  className="studio-range"
                  min={-28}
                  max={-2}
                  step={1}
                  value={mb.glueThresholdDb}
                  onChange={(e) => onUpdateMasterBus({ glueThresholdDb: Number(e.target.value) })}
                />
                <span className="param-value">{mb.glueThresholdDb}dB</span>
              </div>
              <div className="param-row">
                <span className="param-label">Ratio</span>
                <input
                  type="range"
                  className="studio-range"
                  min={1.5}
                  max={6}
                  step={0.5}
                  value={mb.glueRatio}
                  onChange={(e) => onUpdateMasterBus({ glueRatio: Number(e.target.value) })}
                />
                <span className="param-value">{mb.glueRatio}:1</span>
              </div>
            </>
          )}
        </div>

        {/* Stereo Width + Brickwall Limiter */}
        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 600, fontSize: 11 }}>Stereo Width &amp; Limiter</span>
            <button
              className={`toggle-chip ${mb.limiterEnabled ? 'on' : ''}`}
              onClick={() => onUpdateMasterBus({ limiterEnabled: !mb.limiterEnabled })}
            >
              {mb.limiterEnabled ? 'LIM ON' : 'LIM OFF'}
            </button>
          </div>
          <div className="param-row" title="0% = Cek Mono, 100% = Stereo normal (Double-click = reset 100%)">
            <span className="param-label">Width</span>
            <input
              type="range"
              className="studio-range"
              min={0}
              max={1.6}
              step={0.05}
              value={mb.stereoWidth}
              onDoubleClick={() => onUpdateMasterBus({ stereoWidth: 1.0 })}
              onChange={(e) => onUpdateMasterBus({ stereoWidth: Number(e.target.value) })}
            />
            <span className="param-value">{Math.round(mb.stereoWidth * 100)}%</span>
          </div>
          <div className="param-row" title="Batas puncak tertinggi agar hasil WAV tidak pernah distorsi/clip (Spotify/YouTube rekomendasi: -1.0 dB)">
            <span className="param-label">Ceiling</span>
            <input
              type="range"
              className="studio-range"
              min={-4}
              max={-0.1}
              step={0.1}
              value={mb.limiterCeilingDb}
              onChange={(e) => onUpdateMasterBus({ limiterCeilingDb: Number(e.target.value) })}
            />
            <span className="param-value">{mb.limiterCeilingDb.toFixed(1)}dB</span>
          </div>
        </div>
      </div>
    </div>
  );
};

