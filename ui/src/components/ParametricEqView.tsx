import React, { useEffect, useRef, useState } from 'react';
import {
  EqBandParams,
  ParametricEqParams,
  TelemetryFrame,
  Track,
  createDefaultParametricEq,
} from '../types/daw';
import { useCanvasSize } from '../hooks/useCanvasSize';

interface ParametricEqViewProps {
  track: Track | null;
  telemetry: TelemetryFrame;
  onUpdateParamEq: (trackId: string, nextEq: ParametricEqParams) => void;
}

const MIN_FREQ = 25;
const MAX_FREQ = 18000;
const MIN_DB = -15;
const MAX_DB = 15;
const PAD_LEFT = 40;
const PAD_RIGHT = 12;
const PAD_TOP = 16;
const PAD_BOTTOM = 24;

const BAND_COLORS = ['#f87171', '#fbbf24', '#34d399', '#7dd3fc', '#c084fc'];
const BAND_LABELS = ['1 HPF', '2 Low', '3 L-Mid', '4 H-Mid', '5 High'];

function freqToX(freq: number, width: number): number {
  const plotW = Math.max(40, width - PAD_LEFT - PAD_RIGHT);
  const norm = Math.log(Math.max(MIN_FREQ, Math.min(MAX_FREQ, freq)) / MIN_FREQ) / Math.log(MAX_FREQ / MIN_FREQ);
  return PAD_LEFT + norm * plotW;
}

function xToFreq(x: number, width: number): number {
  const plotW = Math.max(40, width - PAD_LEFT - PAD_RIGHT);
  const norm = Math.max(0, Math.min(1, (x - PAD_LEFT) / plotW));
  return MIN_FREQ * Math.pow(MAX_FREQ / MIN_FREQ, norm);
}

function dbToY(db: number, padTop: number, plotH: number): number {
  const norm = (MAX_DB - Math.max(MIN_DB, Math.min(MAX_DB, db))) / (MAX_DB - MIN_DB);
  return padTop + norm * plotH;
}

function yToDb(y: number, padTop: number, plotH: number): number {
  const norm = Math.max(0, Math.min(1, (y - padTop) / Math.max(1, plotH)));
  return MAX_DB - norm * (MAX_DB - MIN_DB);
}

// Evaluate accurate visual magnitude response (dB) of a 2nd-order biquad band at frequency f
function evalBandDb(band: EqBandParams, f: number): number {
  if (!band.enabled) return 0;
  const fc = Math.max(20, band.freqHz);
  const q = Math.max(0.3, band.q);
  const r = f / fc;
  const r2 = r * r;

  if (band.type === 0) {
    // 2nd-order High-Pass magnitude: r^2 / sqrt((1-r^2)^2 + (r/Q)^2)
    const mag = r2 / Math.sqrt(Math.pow(1 - r2, 2) + Math.pow(r / q, 2));
    return Math.max(-24, 20 * Math.log10(Math.max(1e-5, mag)));
  }
  if (band.type === 1) {
    // Low Shelf smooth perceptual curve
    const t = 1 / (1 + Math.pow(r, 2.2 * Math.min(2, q)));
    return band.gainDb * t;
  }
  if (band.type === 3) {
    // High Shelf smooth perceptual curve
    const t = 1 / (1 + Math.pow(1 / Math.max(0.01, r), 2.2 * Math.min(2, q)));
    return band.gainDb * t;
  }
  // Peaking Bell curve
  const logDist = Math.log2(Math.max(0.01, r));
  const bw = 1.0 / Math.max(0.35, q * 0.85);
  return band.gainDb * Math.exp(-0.5 * Math.pow(logDist / (bw * 0.55), 2));
}

export const ParametricEqView: React.FC<ParametricEqViewProps> = ({
  track,
  telemetry,
  onUpdateParamEq,
}) => {
  const wrapRef = useRef<HTMLDivElement | null>(null);
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const canvasSize = useCanvasSize(wrapRef);
  const [selectedBand, setSelectedBand] = useState<number>(2);
  const dragBandRef = useRef<number | null>(null);

  const peq: ParametricEqParams = track?.fx?.paramEq || createDefaultParametricEq();

  useEffect(() => {
    const canvas = canvasRef.current;
    const wrap = wrapRef.current;
    if (!canvas || !wrap || !track) return;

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

    const padTop = PAD_TOP;
    const padBottom = PAD_BOTTOM;
    const plotH = Math.max(60, height - padTop - padBottom);
    const plotRight = width - PAD_RIGHT;

    ctx.save();
    ctx.scale(dpr, dpr);

    // Nocturnal night-sky canvas background
    const bgGrad = ctx.createLinearGradient(0, 0, 0, height);
    bgGrad.addColorStop(0, '#090d16');
    bgGrad.addColorStop(1, '#0b141a');
    ctx.fillStyle = bgGrad;
    ctx.fillRect(0, 0, width, height);

    // Dedicated left dB gutter rail (prevents dB labels from EVER colliding with handles or 40Hz!)
    ctx.fillStyle = '#080b12';
    ctx.fillRect(0, 0, PAD_LEFT, height);
    ctx.strokeStyle = 'rgba(148, 163, 184, 0.14)';
    ctx.beginPath();
    ctx.moveTo(PAD_LEFT + 0.5, 0);
    ctx.lineTo(PAD_LEFT + 0.5, height);
    ctx.stroke();

    // Frequency Gridlines
    const gridFreqs = [40, 80, 125, 250, 500, 1000, 2000, 4000, 8000, 16000];
    ctx.font = '600 9.5px JetBrains Mono, Consolas, monospace';
    gridFreqs.forEach((f) => {
      const x = Math.round(freqToX(f, width)) + 0.5;
      ctx.strokeStyle = f === 1000 || f === 125 ? 'rgba(148,163,184,0.18)' : 'rgba(148,163,184,0.08)';
      ctx.beginPath();
      ctx.moveTo(x, padTop);
      ctx.lineTo(x, padTop + plotH);
      ctx.stroke();

      ctx.fillStyle = '#65738b';
      ctx.textAlign = 'center';
      ctx.fillText(f >= 1000 ? `${f / 1000}k` : `${f}`, x, height - 7);
    });
    ctx.textAlign = 'left';

    // Horizontal dB Gridlines (right-aligned neatly inside dedicated gutter!)
    [-12, -6, 0, 6, 12].forEach((db) => {
      const y = Math.round(dbToY(db, padTop, plotH)) + 0.5;
      ctx.strokeStyle = db === 0 ? 'rgba(148,163,184,0.28)' : 'rgba(148,163,184,0.08)';
      ctx.beginPath();
      ctx.moveTo(PAD_LEFT, y);
      ctx.lineTo(plotRight, y);
      ctx.stroke();
      ctx.fillStyle = db === 0 ? '#9aa8be' : '#58657d';
      ctx.textAlign = 'right';
      ctx.fillText(`${db > 0 ? '+' : ''}${db}`, PAD_LEFT - 5, y + 3);
    });
    ctx.textAlign = 'left';

    // Clip FFT & EQ Curve strictly inside plot rectangle
    ctx.save();
    ctx.beginPath();
    ctx.rect(PAD_LEFT, padTop, Math.max(10, plotRight - PAD_LEFT), plotH);
    ctx.clip();

    // Live Selected-Track 32-Band FFT Spectrum Behind EQ Curve!
    const bands = telemetry.trackSpectrumBands?.length
      ? telemetry.trackSpectrumBands
      : telemetry.spectrumBands || [];
    if (bands.length > 0) {
      ctx.beginPath();
      ctx.moveTo(PAD_LEFT, padTop + plotH);
      bands.forEach((val, idx) => {
        const f = 45 * Math.pow(18000 / 45, (idx + 0.5) / bands.length);
        const x = freqToX(f, width);
        const y = padTop + plotH - Math.min(1, Math.max(0, val)) * plotH * 0.92;
        ctx.lineTo(x, y);
      });
      ctx.lineTo(plotRight, padTop + plotH);
      ctx.closePath();
      ctx.fillStyle = 'rgba(110, 231, 183, 0.12)';
      ctx.fill();
      ctx.strokeStyle = 'rgba(125, 211, 252, 0.38)';
      ctx.lineWidth = 1.2;
      ctx.stroke();
    }

    // Combined 5-Band EQ Response Curve
    const zeroY = dbToY(0, padTop, plotH);
    ctx.beginPath();
    for (let px = PAD_LEFT; px <= plotRight; px += 3) {
      const f = xToFreq(px, width);
      let totalDb = 0;
      if (peq.enabled) {
        for (const bd of peq.bands) totalDb += evalBandDb(bd, f);
      }
      const y = dbToY(totalDb, padTop, plotH);
      if (px === PAD_LEFT) ctx.moveTo(px, y);
      else ctx.lineTo(px, y);
    }

    ctx.strokeStyle = peq.enabled ? '#fbbf24' : '#475569';
    ctx.lineWidth = 2.1;
    ctx.stroke();

    // Subtle shaded fill between curve and 0dB line
    ctx.lineTo(plotRight, zeroY);
    ctx.lineTo(PAD_LEFT, zeroY);
    ctx.closePath();
    ctx.fillStyle = peq.enabled ? 'rgba(251, 191, 36, 0.10)' : 'rgba(100, 116, 139, 0.05)';
    ctx.fill();
    ctx.restore();

    // Draggable 5-Band Nodes
    peq.bands.forEach((bd, idx) => {
      const x = freqToX(bd.freqHz, width);
      const y = bd.type === 0 ? zeroY : dbToY(bd.gainDb, padTop, plotH);
      const col = BAND_COLORS[idx];
      const isSel = idx === selectedBand;

      ctx.globalAlpha = bd.enabled ? 1 : 0.35;
      ctx.fillStyle = isSel ? col : '#0f131c';
      ctx.beginPath();
      ctx.arc(x, y, isSel ? 9 : 7, 0, Math.PI * 2);
      ctx.fill();

      ctx.strokeStyle = col;
      ctx.lineWidth = 2;
      ctx.stroke();

      ctx.fillStyle = isSel ? '#0b0e14' : col;
      ctx.font = '700 9.5px JetBrains Mono, Consolas, monospace';
      ctx.textAlign = 'center';
      ctx.fillText(String(idx + 1), x, y + 3.5);
      ctx.textAlign = 'left';
      ctx.globalAlpha = 1;
    });

    ctx.restore();
  }, [track, peq, telemetry.trackSpectrumBands, telemetry.spectrumBands, selectedBand, canvasSize.width, canvasSize.height]);

  if (!track) {
    return (
      <div style={{ flex: 1, display: 'flex', alignItems: 'center', justifyContent: 'center', color: 'var(--text-muted)' }}>
        Pilih track di Timeline untuk mengedit Visual 5-Band Parametric EQ.
      </div>
    );
  }

  const updateBand = (index: number, patch: Partial<EqBandParams>) => {
    const nextBands = peq.bands.map((b, i) => (i === index ? { ...b, ...patch } : b));
    onUpdateParamEq(track.id, { ...peq, bands: nextBands });
  };

  const applyEqPreset = (presetId: string) => {
    const base = createDefaultParametricEq();
    if (presetId === 'vocal') {
      base.bands[0] = { type: 0, enabled: true, freqHz: 95, gainDb: 0, q: 0.707 };
      base.bands[1] = { type: 1, enabled: true, freqHz: 150, gainDb: -2.0, q: 0.8 };
      base.bands[2] = { type: 2, enabled: true, freqHz: 380, gainDb: -2.5, q: 1.6 };
      base.bands[3] = { type: 2, enabled: true, freqHz: 3200, gainDb: 2.5, q: 1.2 };
      base.bands[4] = { type: 3, enabled: true, freqHz: 9500, gainDb: 3.0, q: 0.7 };
    } else if (presetId === 'pad_clean') {
      base.bands[0] = { type: 0, enabled: true, freqHz: 150, gainDb: 0, q: 0.707 };
      base.bands[2] = { type: 2, enabled: true, freqHz: 450, gainDb: -3.0, q: 1.2 };
      base.bands[4] = { type: 3, enabled: true, freqHz: 7500, gainDb: 2.0, q: 0.7 };
    } else if (presetId === 'kick') {
      base.bands[0] = { type: 0, enabled: true, freqHz: 32, gainDb: 0, q: 0.707 };
      base.bands[1] = { type: 1, enabled: true, freqHz: 65, gainDb: 3.5, q: 0.9 };
      base.bands[2] = { type: 2, enabled: true, freqHz: 340, gainDb: -4.5, q: 1.8 };
      base.bands[3] = { type: 2, enabled: true, freqHz: 3500, gainDb: 2.5, q: 1.4 };
    } else if (presetId === 'bass') {
      base.bands[0] = { type: 0, enabled: true, freqHz: 35, gainDb: 0, q: 0.707 };
      base.bands[1] = { type: 1, enabled: true, freqHz: 85, gainDb: 3.0, q: 0.8 };
      base.bands[3] = { type: 2, enabled: true, freqHz: 950, gainDb: 2.0, q: 1.3 };
      base.bands[4] = { type: 3, enabled: true, freqHz: 4500, gainDb: -4.0, q: 0.7 };
    }
    onUpdateParamEq(track.id, base);
  };

  const getPointer = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const rect = canvasRef.current!.getBoundingClientRect();
    const x = e.clientX - rect.left;
    const y = e.clientY - rect.top;
    const padTop = PAD_TOP;
    const plotH = Math.max(60, rect.height - PAD_TOP - PAD_BOTTOM);
    return { x, y, width: rect.width, padTop, plotH };
  };

  const handleMouseDown = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const { x, y, width, padTop, plotH } = getPointer(e);
    const zeroY = dbToY(0, padTop, plotH);

    // Find closest band handle within 18px
    let bestIdx = -1;
    let bestDist = 20;
    peq.bands.forEach((bd, idx) => {
      const bx = freqToX(bd.freqHz, width);
      const by = bd.type === 0 ? zeroY : dbToY(bd.gainDb, padTop, plotH);
      const d = Math.hypot(x - bx, y - by);
      if (d < bestDist) {
        bestDist = d;
        bestIdx = idx;
      }
    });

    if (bestIdx >= 0) {
      setSelectedBand(bestIdx);
      dragBandRef.current = bestIdx;
      if (!peq.bands[bestIdx].enabled) {
        updateBand(bestIdx, { enabled: true });
      }
    }
  };

  const handleMouseMove = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const idx = dragBandRef.current;
    if (idx === null) return;
    const { x, y, width, padTop, plotH } = getPointer(e);
    const bd = peq.bands[idx];
    const nextFreq = Math.round(xToFreq(x, width));
    if (bd.type === 0) {
      updateBand(idx, { freqHz: Math.min(500, Math.max(25, nextFreq)), enabled: true });
    } else {
      const nextDb = Math.round(yToDb(y, padTop, plotH) * 2) / 2;
      updateBand(idx, { freqHz: nextFreq, gainDb: nextDb, enabled: true });
    }
  };

  const handleMouseUp = () => {
    dragBandRef.current = null;
  };

  const handleDoubleClick = () => {
    const bd = peq.bands[selectedBand];
    if (bd.type === 0) {
      updateBand(selectedBand, { enabled: !bd.enabled });
    } else {
      updateBand(selectedBand, { gainDb: 0 });
    }
  };

  const handleWheel = (e: React.WheelEvent<HTMLCanvasElement>) => {
    e.preventDefault();
    const bd = peq.bands[selectedBand];
    const nextQ = Math.min(8, Math.max(0.4, bd.q * (e.deltaY < 0 ? 1.15 : 0.87)));
    updateBand(selectedBand, { q: Math.round(nextQ * 100) / 100 });
  };

  const curBand = peq.bands[selectedBand];

  return (
    <div style={{ flex: 1, display: 'flex', minHeight: 0, background: '#11141c' }}>
      {/* Left Interactive Canvas */}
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
            gap: 8,
          }}
        >
          <div style={{ display: 'flex', alignItems: 'center', gap: 8 }}>
            <span style={{ width: 8, height: 8, borderRadius: 2, background: track.color }} />
            <span style={{ fontWeight: 700, fontSize: 11 }}>
              VISUAL 5-BAND PARAMETRIC EQ — {track.name}
            </span>
            <button
              className={`toggle-chip ${peq.enabled ? 'on' : ''}`}
              onClick={() => onUpdateParamEq(track.id, { ...peq, enabled: !peq.enabled })}
            >
              {peq.enabled ? 'EQ ON' : 'BYPASSED'}
            </button>
          </div>
          <span style={{ fontSize: 10, color: 'var(--text-muted)' }}>
            Seret bulatan 1–5 (Freq/Gain) • Scroll = ubah Q • Double-click = Reset
          </span>
        </div>

        <div ref={wrapRef} style={{ flex: 1, minHeight: 0, position: 'relative', overflow: 'hidden' }}>
          <canvas
            ref={canvasRef}
            onMouseDown={handleMouseDown}
            onMouseMove={handleMouseMove}
            onMouseUp={handleMouseUp}
            onMouseLeave={handleMouseUp}
            onDoubleClick={handleDoubleClick}
            onWheel={handleWheel}
            style={{ display: 'block', cursor: 'grab' }}
          />
        </div>
      </div>

      {/* Right Band Parameter & Preset Controls */}
      <div
        style={{
          width: 280,
          minWidth: 265,
          padding: 10,
          overflowY: 'auto',
          display: 'flex',
          flexDirection: 'column',
          gap: 8,
          background: 'var(--bg-panel)',
        }}
      >
        <select
          className="studio-select"
          defaultValue=""
          onChange={(e) => applyEqPreset(e.target.value)}
        >
          <option value="" disabled>
            EQ Preset...
          </option>
          <option value="vocal">Vocal Clean (HPF 95Hz + Air)</option>
          <option value="pad_clean">Pad / Piano (Potong Low 150Hz)</option>
          <option value="kick">Kick Punch &amp; Scoop 340Hz</option>
          <option value="bass">Tight Warm Bass (HPF 35Hz)</option>
          <option value="flat">Reset Flat Netral</option>
        </select>

        <div style={{ display: 'flex', gap: 4 }}>
          {peq.bands.map((bd, idx) => (
            <button
              key={idx}
              className={`studio-btn ${idx === selectedBand ? 'active' : 'subtle'}`}
              style={{
                flex: 1,
                height: 24,
                padding: 0,
                fontSize: 9.5,
                borderColor: idx === selectedBand ? BAND_COLORS[idx] : undefined,
                color: bd.enabled ? BAND_COLORS[idx] : 'var(--text-muted)',
              }}
              onClick={() => setSelectedBand(idx)}
            >
              {BAND_LABELS[idx]}
            </button>
          ))}
        </div>

        <div className="fx-card">
          <div className="fx-card-head">
            <span style={{ fontWeight: 700, fontSize: 11.5, color: BAND_COLORS[selectedBand] }}>
              Band {BAND_LABELS[selectedBand]}
            </span>
            <button
              className={`toggle-chip ${curBand.enabled ? 'on' : ''}`}
              onClick={() => updateBand(selectedBand, { enabled: !curBand.enabled })}
            >
              {curBand.enabled ? 'ACTIVE' : 'OFF'}
            </button>
          </div>

          <div className="param-row">
            <span className="param-label">Freq</span>
            <input
              type="range"
              className="studio-range"
              min={curBand.type === 0 ? 25 : 30}
              max={curBand.type === 0 ? 500 : 16000}
              step={5}
              value={curBand.freqHz}
              onChange={(e) => updateBand(selectedBand, { freqHz: Number(e.target.value) })}
            />
            <span className="param-value">
              {curBand.freqHz >= 1000
                ? `${(curBand.freqHz / 1000).toFixed(1)}k`
                : `${Math.round(curBand.freqHz)}Hz`}
            </span>
          </div>

          {curBand.type !== 0 && (
            <div className="param-row" title="Gain dB (Double-click = reset 0 dB)">
              <span className="param-label">Gain</span>
              <input
                type="range"
                className="studio-range"
                min={-15}
                max={15}
                step={0.5}
                value={curBand.gainDb}
                onDoubleClick={() => updateBand(selectedBand, { gainDb: 0 })}
                onChange={(e) => updateBand(selectedBand, { gainDb: Number(e.target.value) })}
              />
              <span className="param-value">{curBand.gainDb.toFixed(1)}dB</span>
            </div>
          )}

          <div className="param-row" title="Lebar kurva EQ (kecil = lebar halus, besar = sempit tajam)">
            <span className="param-label">Q Width</span>
            <input
              type="range"
              className="studio-range"
              min={0.4}
              max={8}
              step={0.1}
              value={curBand.q}
              onChange={(e) => updateBand(selectedBand, { q: Number(e.target.value) })}
            />
            <span className="param-value">{curBand.q.toFixed(2)}</span>
          </div>
        </div>
      </div>
    </div>
  );
};
