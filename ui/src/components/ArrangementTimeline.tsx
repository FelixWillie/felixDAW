import React, { useEffect, useRef, useState } from 'react';
import { ZoomIn, ZoomOut, Scissors, Copy, Trash2, Activity, Gauge, Flag, Navigation } from 'lucide-react';
import {
  ArrangementMarker,
  AutomationLane,
  AutomationParam,
  AutomationPoint,
  Clip,
  ProjectState,
  TelemetryFrame,
  TempoPoint,
} from '../types/daw';
import { useCanvasSize } from '../hooks/useCanvasSize';

interface ArrangementTimelineProps {
  project: ProjectState;
  telemetry: TelemetryFrame;
  selectedTrackId: string | null;
  selectedClipId: string | null;
  scrollTop: number;
  showTempoLane: boolean;
  onToggleTempoLane: () => void;
  onUpdateTempoPoints: (points: TempoPoint[], enableAuto?: boolean) => void;
  onAddMarker: (beat: number) => void;
  onDeleteMarker: (markerId: string) => void;
  onJumpToMarker: (marker: ArrangementMarker, loopSection?: boolean) => void;
  onScrollTopChange: (y: number) => void;
  onSelectTrack: (trackId: string) => void;
  onSelectClip: (trackId: string, clipId: string | null) => void;
  onDoubleClickClip: (trackId: string, clipId: string) => void;
  onSeek: (beat: number) => void;
  onLoopRangeChange: (startBeat: number, endBeat: number) => void;
  onBeginUndoSnapshot: () => void;
  onUpdateClip: (trackId: string, clipId: string, patch: Partial<Clip>) => void;
  onUpdateAutomation: (trackId: string, param: AutomationParam, points: AutomationPoint[]) => void;
  onCreateMidiClip: (trackId: string, startBeat: number) => void;
  onImportAudioAt: (trackId: string, startBeat: number) => void;
  onSplitSelectedClip: () => void;
  onDuplicateSelectedClip: () => void;
  onDeleteSelectedClip: () => void;
}

const RULER_H = 28;
const TEMPO_H = 54;
const TRACK_H = 76;
const TEMPO_MIN = 60;
const TEMPO_MAX = 200;

// Deterministic serene night-sky starfield (normalized x, y, radius, alpha) — whisper-quiet & non-flickering
const NIGHT_STARS: Array<[number, number, number, number]> = Array.from({ length: 48 }, (_, i) => {
  const s1 = Math.sin(i * 12.9898 + 4.1414) * 43758.5453;
  const s2 = Math.sin(i * 78.233 + 1.618) * 43758.5453;
  const s3 = Math.sin(i * 39.425 + 9.21) * 43758.5453;
  const nx = s1 - Math.floor(s1);
  const ny = (s2 - Math.floor(s2)) * 0.78; // concentrated in upper night sky above meadow horizon
  const r = (s3 - Math.floor(s3)) > 0.84 ? 1.25 : 0.8;
  const alpha = 0.08 + (s3 - Math.floor(s3)) * 0.17;
  return [nx, ny, r, alpha];
});

const AUTO_PARAM_META: Record<
  AutomationParam,
  { label: string; min: number; max: number; color: string; format: (v: number) => string }
> = {
  cutoffHz: {
    label: 'Synth Cutoff Hz',
    min: 150,
    max: 10000,
    color: '#c084fc',
    format: (v) => (v >= 1000 ? `${(v / 1000).toFixed(1)}k` : `${Math.round(v)}Hz`),
  },
  volumeDb: {
    label: 'Volume dB',
    min: -48,
    max: 6,
    color: '#38bdf8',
    format: (v) => `${v.toFixed(1)}dB`,
  },
  pan: {
    label: 'Pan L/R',
    min: -1,
    max: 1,
    color: '#fbbf24',
    format: (v) => (Math.abs(v) < 0.05 ? 'C' : v < 0 ? `L${Math.round(-v * 100)}` : `R${Math.round(v * 100)}`),
  },
  reverbMix: {
    label: 'Reverb Mix',
    min: 0,
    max: 0.85,
    color: '#34d399',
    format: (v) => `${Math.round(v * 100)}%`,
  },
};

type DragMode =
  | { kind: 'none' }
  | { kind: 'seek' }
  | { kind: 'loopStart' }
  | { kind: 'loopEnd' }
  | { kind: 'moveClip'; trackId: string; clipId: string; origStart: number; anchorBeat: number }
  | { kind: 'resizeClip'; trackId: string; clipId: string; origLen: number; anchorBeat: number }
  | { kind: 'moveAutoPoint'; trackId: string; pointId: string; laneY: number }
  | { kind: 'moveTempoPoint'; pointId: string };

export const ArrangementTimeline: React.FC<ArrangementTimelineProps> = ({
  project,
  telemetry,
  selectedTrackId,
  selectedClipId,
  scrollTop,
  showTempoLane,
  onToggleTempoLane,
  onUpdateTempoPoints,
  onAddMarker,
  onDeleteMarker,
  onJumpToMarker,
  onScrollTopChange,
  onSelectTrack,
  onSelectClip,
  onDoubleClickClip,
  onSeek,
  onLoopRangeChange,
  onBeginUndoSnapshot,
  onUpdateClip,
  onUpdateAutomation,
  onCreateMidiClip,
  onImportAudioAt,
  onSplitSelectedClip,
  onDuplicateSelectedClip,
  onDeleteSelectedClip,
}) => {
  const wrapRef = useRef<HTMLDivElement | null>(null);
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const canvasSize = useCanvasSize(wrapRef);
  const [pixelsPerBeat, setPixelsPerBeat] = useState(46);
  const [snapBeats, setSnapBeats] = useState(1.0);
  const [scrollX, setScrollX] = useState(0);
  const [autoFollow, setAutoFollow] = useState(true);
  const [hoverCursor, setHoverCursor] = useState<string>('default');
  const [automationMode, setAutomationMode] = useState(false);
  const [autoParam, setAutoParam] = useState<AutomationParam>('cutoffHz');
  const dragRef = useRef<DragMode>({ kind: 'none' });
  const hScrollDragRef = useRef<{ active: boolean; startClientX: number; origScrollX: number }>({
    active: false,
    startClientX: 0,
    origScrollX: 0,
  });

  // Compute total scrollable song width in pixels
  const maxSongBeats = Math.max(
    64,
    project.loopEndBeat + 16,
    ...project.tracks.flatMap((t) => t.clips.map((c) => c.startBeat + c.lengthBeats + 16)),
  );
  const totalContentW = maxSongBeats * pixelsPerBeat;
  const maxScrollX = Math.max(0, totalContentW - Math.max(300, canvasSize.width));

  // Auto-follow playhead smoothly during playback
  useEffect(() => {
    if (!autoFollow || !telemetry.isPlaying || canvasSize.width < 120) return;
    const playX = telemetry.playheadBeat * pixelsPerBeat;
    if (playX > scrollX + canvasSize.width * 0.85) {
      setScrollX(Math.min(maxScrollX, Math.max(0, playX - canvasSize.width * 0.2)));
    } else if (playX < scrollX) {
      setScrollX(Math.max(0, playX - canvasSize.width * 0.15));
    }
  }, [autoFollow, telemetry.isPlaying, telemetry.playheadBeat, pixelsPerBeat, canvasSize.width, maxScrollX, scrollX]);

  const snapValue = (beat: number, free: boolean) => {
    if (free || snapBeats <= 0) return Math.max(0, Math.round(beat * 16) / 16);
    return Math.max(0, Math.round(beat / snapBeats) * snapBeats);
  };

  const valueToY = (val: number, laneY: number, param: AutomationParam) => {
    const meta = AUTO_PARAM_META[param];
    const norm = Math.min(1, Math.max(0, (val - meta.min) / (meta.max - meta.min)));
    return laneY + TRACK_H - 10 - norm * (TRACK_H - 20);
  };

  const yToValue = (y: number, laneY: number, param: AutomationParam) => {
    const meta = AUTO_PARAM_META[param];
    const norm = Math.min(1, Math.max(0, (laneY + TRACK_H - 10 - y) / (TRACK_H - 20)));
    return meta.min + norm * (meta.max - meta.min);
  };

  const tempoTopY = RULER_H;
  const tracksTopY = RULER_H + (showTempoLane ? TEMPO_H : 0);

  const bpmToTempoY = (bpm: number) => {
    const norm = Math.min(1, Math.max(0, (bpm - TEMPO_MIN) / (TEMPO_MAX - TEMPO_MIN)));
    return tempoTopY + TEMPO_H - 8 - norm * (TEMPO_H - 16);
  };

  const tempoYToBpm = (y: number) => {
    const norm = Math.min(1, Math.max(0, (tempoTopY + TEMPO_H - 8 - y) / (TEMPO_H - 16)));
    return Math.round(TEMPO_MIN + norm * (TEMPO_MAX - TEMPO_MIN));
  };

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

    // Serene Starry Night Meadow sky-to-horizon backdrop
    const skyGrad = ctx.createLinearGradient(0, tracksTopY, 0, height);
    skyGrad.addColorStop(0, '#090d16');
    skyGrad.addColorStop(0.68, '#0c121e');
    skyGrad.addColorStop(1, '#0b1818');
    ctx.fillStyle = skyGrad;
    ctx.fillRect(0, 0, width, height);

    // Whisper-soft pinpoint starlight in upper sky
    const skyH = Math.max(80, height - tracksTopY);
    for (const [nx, ny, rad, al] of NIGHT_STARS) {
      const sx = nx * width;
      const sy = tracksTopY + ny * skyH;
      ctx.fillStyle = `rgba(219, 234, 254, ${al.toFixed(3)})`;
      ctx.beginPath();
      ctx.arc(sx, sy, rad, 0, Math.PI * 2);
      ctx.fill();
    }

    const beatsPerBar = project.timeSigNum || 4;
    const startBeatVis = Math.floor(scrollX / pixelsPerBeat);
    const endBeatVis = Math.ceil((scrollX + width) / pixelsPerBeat) + 2;

    for (let b = Math.max(0, startBeatVis - (startBeatVis % beatsPerBar)); b <= endBeatVis; b += beatsPerBar) {
      const barIdx = Math.floor(b / beatsPerBar);
      const x = b * pixelsPerBeat - scrollX;
      const barW = beatsPerBar * pixelsPerBeat;
      if (barIdx % 2 === 1) {
        ctx.fillStyle = 'rgba(255, 255, 255, 0.018)';
        ctx.fillRect(x, tracksTopY, barW, height - tracksTopY);
      }
    }

    // Clip scrollable tracks region strictly below ruler & optional tempo lane
    ctx.save();
    ctx.beginPath();
    ctx.rect(0, tracksTopY, width, Math.max(0, height - tracksTopY));
    ctx.clip();

    // Track horizontal lanes
    project.tracks.forEach((trk, idx) => {
      const y = tracksTopY + idx * TRACK_H - scrollTop;
      if (y + TRACK_H < tracksTopY || y > height) return;
      if (trk.id === selectedTrackId) {
        ctx.fillStyle = 'rgba(56, 189, 248, 0.045)';
        ctx.fillRect(0, y, width, TRACK_H);
      }
      ctx.strokeStyle = '#242936';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(0, y + TRACK_H - 0.5);
      ctx.lineTo(width, y + TRACK_H - 0.5);
      ctx.stroke();
    });

    // Vertical Gridlines
    for (let b = Math.max(0, startBeatVis); b <= endBeatVis; b++) {
      const x = Math.round(b * pixelsPerBeat - scrollX) + 0.5;
      const isBar = b % beatsPerBar === 0;
      ctx.strokeStyle = isBar ? '#2e3545' : '#1d222d';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(x, tracksTopY);
      ctx.lineTo(x, height);
      ctx.stroke();
    }

    // Draw Clips per track (dimmed slightly in Automation Mode so curves pop!)
    project.tracks.forEach((trk, idx) => {
      const laneY = tracksTopY + idx * TRACK_H - scrollTop;
      if (laneY + TRACK_H < tracksTopY || laneY > height) return;

      ctx.save();
      if (automationMode) ctx.globalAlpha = 0.42;

      for (const clip of trk.clips) {
        const cx = clip.startBeat * pixelsPerBeat - scrollX;
        const cw = Math.max(12, clip.lengthBeats * pixelsPerBeat);
        if (cx + cw < 0 || cx > width) continue;

        const cy = laneY + 5;
        const ch = TRACK_H - 10;
        const isSel = clip.id === selectedClipId;
        const color = clip.color || trk.color;

        ctx.fillStyle = isSel ? `${color}44` : `${color}28`;
        ctx.beginPath();
        ctx.roundRect(cx, cy, cw, ch, 5);
        ctx.fill();

        ctx.fillStyle = isSel ? color : `${color}cc`;
        ctx.beginPath();
        ctx.roundRect(cx, cy, cw, 18, [5, 5, 0, 0]);
        ctx.fill();

        ctx.strokeStyle = isSel ? '#ffffff' : color;
        ctx.lineWidth = isSel ? 1.5 : 1;
        ctx.beginPath();
        ctx.roundRect(cx + 0.5, cy + 0.5, cw - 1, ch - 1, 5);
        ctx.stroke();

        ctx.save();
        ctx.beginPath();
        ctx.rect(cx + 4, cy, cw - 8, 18);
        ctx.clip();
        ctx.fillStyle = '#0c0e13';
        ctx.font = '600 10.5px Inter, Segoe UI, sans-serif';
        ctx.fillText(clip.name, cx + 6, cy + 12.5);
        ctx.restore();

        const bodyY = cy + 20;
        const bodyH = ch - 23;
        ctx.save();
        ctx.beginPath();
        ctx.rect(cx + 2, bodyY, cw - 4, bodyH);
        ctx.clip();

        if (clip.kind === 'midi' && clip.notes && clip.notes.length > 0) {
          let minP = 127;
          let maxP = 0;
          for (const n of clip.notes) {
            if (n.pitch < minP) minP = n.pitch;
            if (n.pitch > maxP) maxP = n.pitch;
          }
          const span = Math.max(12, maxP - minP + 2);
          ctx.fillStyle = '#e2e8f0';
          for (const n of clip.notes) {
            const nx = cx + n.startBeat * pixelsPerBeat;
            const nw = Math.max(2, n.lengthBeats * pixelsPerBeat - 1);
            const norm = (n.pitch - minP) / span;
            const ny = bodyY + bodyH - 4 - norm * (bodyH - 6);
            ctx.fillRect(nx, ny, nw, 3);
          }
        } else if (clip.kind === 'audio' && clip.peaks && clip.peaks.length > 0) {
          const midY = bodyY + bodyH / 2;
          ctx.fillStyle = `${color}dd`;
          const stepW = cw / clip.peaks.length;
          for (let i = 0; i < clip.peaks.length; i++) {
            const amp = Math.min(1, clip.peaks[i]) * (bodyH * 0.45);
            ctx.fillRect(cx + i * stepW, midY - amp, Math.max(1, stepW - 0.5), amp * 2);
          }
        }
        ctx.restore();

        ctx.fillStyle = 'rgba(255,255,255,0.45)';
        ctx.fillRect(cx + cw - 4, cy + ch / 2 - 7, 2, 14);
      }
      ctx.restore();

      // Live Growing Red Recording Clip Overlay on Armed Tracks!
      if (telemetry.isRecording && trk.armed) {
        const recStart = telemetry.recordStartBeat ?? 0;
        const recEnd = Math.max(recStart + 0.15, telemetry.playheadBeat);
        const rx = recStart * pixelsPerBeat - scrollX;
        const rw = Math.max(10, (recEnd - recStart) * pixelsPerBeat);
        const ry = laneY + 5;
        const rh = TRACK_H - 10;

        ctx.fillStyle = 'rgba(239, 68, 68, 0.34)';
        ctx.beginPath();
        ctx.roundRect(rx, ry, rw, rh, 5);
        ctx.fill();
        ctx.strokeStyle = '#ef4444';
        ctx.lineWidth = 1.5;
        ctx.stroke();

        ctx.fillStyle = '#fecaca';
        ctx.font = '700 10.5px JetBrains Mono, Consolas, monospace';
        ctx.fillText('● RECORDING...', rx + 8, ry + 18);
      }

      // Phase 3 Automation Curve Overlay
      if (automationMode) {
        const lane: AutomationLane | undefined = trk.automation?.find((l) => l.param === autoParam);
        const meta = AUTO_PARAM_META[autoParam];
        const pts = lane?.points ? [...lane.points].sort((a, b) => a.beat - b.beat) : [];

        if (pts.length > 0) {
          ctx.strokeStyle = meta.color;
          ctx.lineWidth = 2;
          ctx.beginPath();
          pts.forEach((pt, pi) => {
            const px = pt.beat * pixelsPerBeat - scrollX;
            const py = valueToY(pt.value, laneY, autoParam);
            if (pi === 0) {
              ctx.moveTo(0, py);
              ctx.lineTo(px, py);
            } else {
              ctx.lineTo(px, py);
            }
          });
          const lastPy = valueToY(pts[pts.length - 1].value, laneY, autoParam);
          ctx.lineTo(width, lastPy);
          ctx.stroke();

          // Soft fill under curve
          ctx.fillStyle = `${meta.color}1e`;
          ctx.lineTo(width, laneY + TRACK_H);
          ctx.lineTo(0, laneY + TRACK_H);
          ctx.closePath();
          ctx.fill();

          // Breakpoint Nodes + Labels
          ctx.font = '600 9.5px JetBrains Mono, Consolas, monospace';
          for (const pt of pts) {
            const px = pt.beat * pixelsPerBeat - scrollX;
            const py = valueToY(pt.value, laneY, autoParam);
            ctx.fillStyle = '#0c0e13';
            ctx.beginPath();
            ctx.arc(px, py, 5, 0, Math.PI * 2);
            ctx.fill();
            ctx.strokeStyle = meta.color;
            ctx.lineWidth = 2;
            ctx.stroke();

            ctx.fillStyle = '#f8fafc';
            ctx.fillText(meta.format(pt.value), px + 7, py - 4);
          }
        } else {
          // Subtle dashed baseline hint
          const midY = laneY + TRACK_H / 2;
          ctx.save();
          ctx.setLineDash([4, 4]);
          ctx.strokeStyle = `${meta.color}55`;
          ctx.beginPath();
          ctx.moveTo(0, midY);
          ctx.lineTo(width, midY);
          ctx.stroke();
          ctx.restore();
        }
      }
    });
    ctx.restore(); // end scrollable tracks clip

    // Global Tempo Automation Lane (Logic Pro Global Tempo Track style!)
    if (showTempoLane) {
      ctx.fillStyle = '#171412';
      ctx.fillRect(0, tempoTopY, width, TEMPO_H);
      ctx.strokeStyle = 'rgba(245, 158, 11, 0.45)';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(0, tempoTopY + TEMPO_H - 0.5);
      ctx.lineTo(width, tempoTopY + TEMPO_H - 0.5);
      ctx.stroke();

      // Horizontal BPM reference lines (80, 120, 160)
      for (const refBpm of [80, 120, 160]) {
        const ry = bpmToTempoY(refBpm);
        ctx.strokeStyle = 'rgba(245, 158, 11, 0.14)';
        ctx.beginPath();
        ctx.moveTo(0, ry);
        ctx.lineTo(width, ry);
        ctx.stroke();
      }

      // Vertical bar lines inside Tempo Lane
      for (let b = Math.max(0, startBeatVis); b <= endBeatVis; b += beatsPerBar) {
        const x = Math.round(b * pixelsPerBeat - scrollX) + 0.5;
        ctx.strokeStyle = 'rgba(245, 158, 11, 0.15)';
        ctx.beginPath();
        ctx.moveTo(x, tempoTopY);
        ctx.lineTo(x, tempoTopY + TEMPO_H);
        ctx.stroke();
      }

      const tPts = project.tempoPoints ? [...project.tempoPoints].sort((a, b) => a.beat - b.beat) : [];
      if (tPts.length > 0) {
        ctx.strokeStyle = project.tempoAutomationEnabled ? '#f59e0b' : '#78716c';
        ctx.lineWidth = 2;
        ctx.beginPath();
        tPts.forEach((pt, pi) => {
          const px = pt.beat * pixelsPerBeat - scrollX;
          const py = bpmToTempoY(pt.bpm);
          if (pi === 0) {
            ctx.moveTo(0, py);
            ctx.lineTo(px, py);
          } else {
            ctx.lineTo(px, py);
          }
        });
        const lastPy = bpmToTempoY(tPts[tPts.length - 1].bpm);
        ctx.lineTo(width, lastPy);
        ctx.stroke();

        ctx.fillStyle = project.tempoAutomationEnabled ? 'rgba(245, 158, 11, 0.15)' : 'rgba(120, 113, 108, 0.10)';
        ctx.lineTo(width, tempoTopY + TEMPO_H);
        ctx.lineTo(0, tempoTopY + TEMPO_H);
        ctx.closePath();
        ctx.fill();

        ctx.font = '700 9.5px JetBrains Mono, Consolas, monospace';
        for (const pt of tPts) {
          const px = pt.beat * pixelsPerBeat - scrollX;
          const py = bpmToTempoY(pt.bpm);
          ctx.fillStyle = '#0c0e13';
          ctx.beginPath();
          ctx.arc(px, py, 5, 0, Math.PI * 2);
          ctx.fill();
          ctx.strokeStyle = '#fbbf24';
          ctx.lineWidth = 2;
          ctx.stroke();
          ctx.fillStyle = '#fef3c7';
          ctx.fillText(`${Math.round(pt.bpm)}`, px + 7, py + 3);
        }
      } else {
        const baseY = bpmToTempoY(project.bpm);
        ctx.save();
        ctx.setLineDash([4, 4]);
        ctx.strokeStyle = 'rgba(245, 158, 11, 0.55)';
        ctx.beginPath();
        ctx.moveTo(0, baseY);
        ctx.lineTo(width, baseY);
        ctx.stroke();
        ctx.restore();
        ctx.fillStyle = 'rgba(253, 230, 138, 0.65)';
        ctx.font = '600 10px Inter, Segoe UI, sans-serif';
        ctx.fillText('Klik di lane amber ini untuk tambah titik perubahan Tempo BPM (ritardando / medley)...', 10, tempoTopY + 15);
      }
    }

    // Ruler bar on top
    ctx.fillStyle = '#121824';
    ctx.fillRect(0, 0, width, RULER_H);
    ctx.strokeStyle = 'rgba(148, 163, 184, 0.24)';
    ctx.beginPath();
    ctx.moveTo(0, RULER_H - 0.5);
    ctx.lineTo(width, RULER_H - 0.5);
    ctx.stroke();

    if (project.loopEnabled) {
      const lx = project.loopStartBeat * pixelsPerBeat - scrollX;
      const lw = (project.loopEndBeat - project.loopStartBeat) * pixelsPerBeat;
      ctx.fillStyle = 'rgba(245, 158, 11, 0.25)';
      ctx.fillRect(lx, 2, lw, RULER_H - 4);
      ctx.fillStyle = '#f59e0b';
      ctx.fillRect(lx, 0, lw, 3);
    }

    ctx.font = '600 10px JetBrains Mono, Consolas, monospace';
    for (let b = Math.max(0, startBeatVis); b <= endBeatVis; b++) {
      const x = Math.round(b * pixelsPerBeat - scrollX) + 0.5;
      const isBar = b % beatsPerBar === 0;
      ctx.strokeStyle = isBar ? '#64748b' : '#334155';
      ctx.beginPath();
      ctx.moveTo(x, isBar ? 12 : 20);
      ctx.lineTo(x, RULER_H);
      ctx.stroke();
      if (isBar) {
        const barNum = Math.floor(b / beatsPerBar) + 1;
        ctx.fillStyle = '#cbd5e1';
        ctx.fillText(String(barNum), x + 4, 12);
      }
    }

    // v0.9 Song Arrangement Marker Flags on Ruler
    if (project.markers && project.markers.length > 0) {
      ctx.font = '700 9.5px Inter, Segoe UI, sans-serif';
      for (const mk of project.markers) {
        const mx = mk.beat * pixelsPerBeat - scrollX;
        if (mx < -80 || mx > width + 10) continue;
        // Subtle vertical section divider line down tracks
        ctx.save();
        ctx.setLineDash([3, 4]);
        ctx.strokeStyle = `${mk.color}55`;
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(mx + 0.5, RULER_H);
        ctx.lineTo(mx + 0.5, height);
        ctx.stroke();
        ctx.restore();

        // Crisp flag pill on lower half of Ruler
        const tw = Math.min(72, Math.max(26, ctx.measureText(mk.name).width + 10));
        ctx.fillStyle = mk.color;
        ctx.beginPath();
        ctx.roundRect(mx, 13, tw, 13, [0, 3, 3, 0]);
        ctx.fill();
        ctx.fillStyle = '#090b10';
        ctx.fillText(mk.name, mx + 4, 22.5, tw - 6);
      }
    }

    // Playhead
    const px = telemetry.playheadBeat * pixelsPerBeat - scrollX;
    if (px >= -8 && px <= width + 8) {
      ctx.strokeStyle = telemetry.isRecording ? '#ef4444' : '#38bdf8';
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.moveTo(px, 0);
      ctx.lineTo(px, height);
      ctx.stroke();

      ctx.fillStyle = telemetry.isRecording ? '#ef4444' : '#38bdf8';
      ctx.beginPath();
      ctx.moveTo(px - 6, 0);
      ctx.lineTo(px + 6, 0);
      ctx.lineTo(px, 10);
      ctx.closePath();
      ctx.fill();
    }

    ctx.restore();
  }, [
    project,
    telemetry.playheadBeat,
    telemetry.isRecording,
    telemetry.recordStartBeat,
    selectedTrackId,
    selectedClipId,
    pixelsPerBeat,
    scrollX,
    scrollTop,
    showTempoLane,
    automationMode,
    autoParam,
    canvasSize.width,
    canvasSize.height,
  ]);

  const getCoords = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const rect = canvasRef.current!.getBoundingClientRect();
    const x = e.clientX - rect.left;
    const y = e.clientY - rect.top;
    const beat = Math.max(0, (x + scrollX) / pixelsPerBeat);
    const inTempoLane = showTempoLane && y > RULER_H && y <= tracksTopY;
    const trackIndex = Math.floor((y - tracksTopY + scrollTop) / TRACK_H);
    const laneY = tracksTopY + trackIndex * TRACK_H - scrollTop;
    return { x, y, beat, inTempoLane, trackIndex, laneY };
  };

  const hitTestClip = (trackIndex: number, x: number) => {
    if (trackIndex < 0 || trackIndex >= project.tracks.length) return null;
    const trk = project.tracks[trackIndex];
    for (let i = trk.clips.length - 1; i >= 0; i--) {
      const c = trk.clips[i];
      const cx = c.startBeat * pixelsPerBeat - scrollX;
      const cw = Math.max(12, c.lengthBeats * pixelsPerBeat);
      if (x >= cx && x <= cx + cw) {
        const isRightEdge = x >= cx + cw - 9;
        return { track: trk, clip: c, isRightEdge };
      }
    }
    return null;
  };

  const handleMouseDown = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const { x, y, beat, inTempoLane, trackIndex, laneY } = getCoords(e);
    if (y <= RULER_H) {
      if (project.loopEnabled) {
        const lsX = project.loopStartBeat * pixelsPerBeat - scrollX;
        const leX = project.loopEndBeat * pixelsPerBeat - scrollX;
        if (Math.abs(x - lsX) <= 8) {
          dragRef.current = { kind: 'loopStart' };
          return;
        }
        if (Math.abs(x - leX) <= 8) {
          dragRef.current = { kind: 'loopEnd' };
          return;
        }
      }
      dragRef.current = { kind: 'seek' };
      onSeek(snapValue(beat, e.altKey));
      return;
    }

    // Global Tempo Automation Lane editing
    if (inTempoLane) {
      const pts = project.tempoPoints || [];
      const hitPt = pts.find((pt) => {
        const px = pt.beat * pixelsPerBeat - scrollX;
        const py = bpmToTempoY(pt.bpm);
        return Math.hypot(x - px, y - py) <= 9;
      });
      if (e.button === 2) {
        if (hitPt) {
          onBeginUndoSnapshot();
          onUpdateTempoPoints(pts.filter((p) => p.id !== hitPt.id));
        }
        return;
      }
      onBeginUndoSnapshot();
      if (hitPt) {
        dragRef.current = { kind: 'moveTempoPoint', pointId: hitPt.id };
      } else {
        const newPt: TempoPoint = {
          id: `tp_${Date.now()}_${Math.floor(Math.random() * 999)}`,
          beat: snapValue(beat, e.altKey),
          bpm: tempoYToBpm(y),
        };
        const nextPts = [...pts, newPt].sort((a, b) => a.beat - b.beat);
        onUpdateTempoPoints(nextPts, true);
        dragRef.current = { kind: 'moveTempoPoint', pointId: newPt.id };
      }
      return;
    }

    if (trackIndex < 0 || trackIndex >= project.tracks.length) return;
    const trk = project.tracks[trackIndex];
    onSelectTrack(trk.id);

    // Automation Editing Interaction
    if (automationMode) {
      const lane = trk.automation?.find((l) => l.param === autoParam);
      const pts = lane?.points || [];
      const hitPt = pts.find((pt) => {
        const px = pt.beat * pixelsPerBeat - scrollX;
        const py = valueToY(pt.value, laneY, autoParam);
        return Math.hypot(x - px, y - py) <= 9;
      });

      if (e.button === 2) {
        if (hitPt) {
          onBeginUndoSnapshot();
          onUpdateAutomation(
            trk.id,
            autoParam,
            pts.filter((p) => p.id !== hitPt.id),
          );
        }
        return;
      }

      onBeginUndoSnapshot();
      if (hitPt) {
        dragRef.current = { kind: 'moveAutoPoint', trackId: trk.id, pointId: hitPt.id, laneY };
      } else {
        const newPt: AutomationPoint = {
          id: `ap_${Date.now()}_${Math.floor(Math.random() * 999)}`,
          beat: snapValue(beat, e.altKey),
          value: yToValue(y, laneY, autoParam),
        };
        const nextPts = [...pts, newPt].sort((a, b) => a.beat - b.beat);
        onUpdateAutomation(trk.id, autoParam, nextPts);
        dragRef.current = { kind: 'moveAutoPoint', trackId: trk.id, pointId: newPt.id, laneY };
      }
      return;
    }

    const hit = hitTestClip(trackIndex, x);
    if (hit) {
      onSelectClip(hit.track.id, hit.clip.id);
      onBeginUndoSnapshot();
      if (hit.isRightEdge) {
        dragRef.current = {
          kind: 'resizeClip',
          trackId: hit.track.id,
          clipId: hit.clip.id,
          origLen: hit.clip.lengthBeats,
          anchorBeat: beat,
        };
      } else {
        dragRef.current = {
          kind: 'moveClip',
          trackId: hit.track.id,
          clipId: hit.clip.id,
          origStart: hit.clip.startBeat,
          anchorBeat: beat,
        };
      }
    } else {
      onSelectClip(trk.id, null);
    }
  };

  const handleMouseMove = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const drag = dragRef.current;
    const { x, y, beat, inTempoLane, trackIndex } = getCoords(e);

    // Dynamic tactile hover cursor when not dragging
    if (drag.kind === 'none') {
      if (y <= RULER_H) {
        if (project.loopEnabled) {
          const lsX = project.loopStartBeat * pixelsPerBeat - scrollX;
          const leX = project.loopEndBeat * pixelsPerBeat - scrollX;
          if (Math.abs(x - lsX) <= 8 || Math.abs(x - leX) <= 8) {
            setHoverCursor('ew-resize');
            return;
          }
        }
        setHoverCursor('pointer');
        return;
      }
      if (inTempoLane || automationMode) {
        setHoverCursor('crosshair');
        return;
      }
      const hit = hitTestClip(trackIndex, x);
      if (hit) {
        setHoverCursor(hit.isRightEdge ? 'ew-resize' : 'grab');
      } else {
        setHoverCursor('default');
      }
      return;
    }

    if (drag.kind === 'seek') {
      onSeek(snapValue(beat, e.altKey));
    } else if (drag.kind === 'loopStart') {
      const nextStart = Math.min(project.loopEndBeat - 1, snapValue(beat, e.altKey));
      onLoopRangeChange(Math.max(0, nextStart), project.loopEndBeat);
    } else if (drag.kind === 'loopEnd') {
      const nextEnd = Math.max(project.loopStartBeat + 1, snapValue(beat, e.altKey));
      onLoopRangeChange(project.loopStartBeat, nextEnd);
    } else if (drag.kind === 'moveClip') {
      const delta = beat - drag.anchorBeat;
      const nextStart = snapValue(drag.origStart + delta, e.altKey);
      onUpdateClip(drag.trackId, drag.clipId, { startBeat: nextStart });
    } else if (drag.kind === 'resizeClip') {
      const delta = beat - drag.anchorBeat;
      const nextLen = Math.max(0.5, snapValue(drag.origLen + delta, e.altKey));
      onUpdateClip(drag.trackId, drag.clipId, { lengthBeats: nextLen });
    } else if (drag.kind === 'moveAutoPoint') {
      const trk = project.tracks.find((t) => t.id === drag.trackId);
      const pts = trk?.automation?.find((l) => l.param === autoParam)?.points || [];
      const nextBeat = snapValue(beat, e.altKey);
      const nextVal = yToValue(y, drag.laneY, autoParam);
      const updated = pts
        .map((p) => (p.id === drag.pointId ? { ...p, beat: nextBeat, value: nextVal } : p))
        .sort((a, b) => a.beat - b.beat);
      onUpdateAutomation(drag.trackId, autoParam, updated);
    } else if (drag.kind === 'moveTempoPoint') {
      const pts = project.tempoPoints || [];
      const nextBeat = snapValue(beat, e.altKey);
      const nextBpm = tempoYToBpm(y);
      const updated = pts
        .map((p) => (p.id === drag.pointId ? { ...p, beat: nextBeat, bpm: nextBpm } : p))
        .sort((a, b) => a.beat - b.beat);
      onUpdateTempoPoints(updated, true);
    }
  };

  const handleMouseUp = () => {
    dragRef.current = { kind: 'none' };
  };

  const handleDoubleClick = (e: React.MouseEvent<HTMLCanvasElement>) => {
    if (automationMode) return;
    const { x, y, beat, inTempoLane, trackIndex } = getCoords(e);
    if (y <= RULER_H || inTempoLane || trackIndex < 0 || trackIndex >= project.tracks.length) return;

    const hit = hitTestClip(trackIndex, x);
    if (hit) {
      onDoubleClickClip(hit.track.id, hit.clip.id);
    } else {
      const trk = project.tracks[trackIndex];
      const snapped = snapValue(beat, false);
      if (trk.type === 'audio') {
        onImportAudioAt(trk.id, snapped);
      } else {
        onCreateMidiClip(trk.id, snapped);
      }
    }
  };

  const handleWheel = (e: React.WheelEvent<HTMLCanvasElement>) => {
    if (e.ctrlKey) {
      e.preventDefault();
      setPixelsPerBeat((p) => Math.min(140, Math.max(18, p * (e.deltaY < 0 ? 1.12 : 0.88))));
    } else if (e.shiftKey || Math.abs(e.deltaX) > Math.abs(e.deltaY)) {
      setScrollX((sx) => Math.max(0, sx + (e.deltaX !== 0 ? e.deltaX : e.deltaY * 0.6)));
    } else {
      const maxY = Math.max(0, project.tracks.length * TRACK_H - 180);
      onScrollTopChange(Math.min(maxY, Math.max(0, scrollTop + e.deltaY * 0.65)));
    }
  };

  return (
    <div style={{ flex: 1, minWidth: 0, display: 'flex', flexDirection: 'column', overflow: 'hidden' }}>
      <div className="arrangement-toolbar">
        <div style={{ display: 'flex', alignItems: 'center', gap: 5, flexShrink: 0 }}>
          <select
            className="studio-select"
            style={{ height: 24, padding: '0 6px', fontSize: 10.5 }}
            value={snapBeats}
            onChange={(e) => setSnapBeats(Number(e.target.value))}
            title="Grid Snap Resolution"
          >
            <option value={4}>Snap: 1 Bar</option>
            <option value={1}>Snap: 1 Beat</option>
            <option value={0.5}>Snap: 1/8</option>
            <option value={0.25}>Snap: 1/16</option>
            <option value={0}>Snap: Off</option>
          </select>

          <button
            className="studio-btn subtle"
            style={{ height: 24, padding: '0 7px', fontSize: 10.5, borderColor: 'rgba(125,211,252,0.35)', color: '#7dd3fc' }}
            onClick={() => onAddMarker(snapValue(telemetry.playheadBeat, false))}
            title="Tambah Song Marker di posisi Playhead"
          >
            <Flag size={11} /> +Marker
          </button>

          <button
            className={`studio-btn ${showTempoLane ? 'active' : 'subtle'}`}
            style={{
              height: 24,
              padding: '0 7px',
              fontSize: 10.5,
              borderColor: showTempoLane ? 'rgba(245,158,11,0.7)' : undefined,
              color: showTempoLane ? '#fde68a' : undefined,
            }}
            onClick={onToggleTempoLane}
            title="Tampilkan Global Tempo Automation Track (60–200 BPM)"
          >
            <Gauge size={12} /> Tempo
          </button>

          <button
            className={`studio-btn ${automationMode ? 'active' : 'subtle'}`}
            style={{ height: 24, padding: '0 7px', fontSize: 10.5 }}
            onClick={() => setAutomationMode((a) => !a)}
            title="Mode Automation Curves (Volume, Pan, Cutoff, Reverb)"
          >
            <Activity size={12} /> Auto
          </button>

          {automationMode && (
            <select
              className="studio-select"
              style={{ height: 24, padding: '0 6px', fontSize: 10.5, borderColor: AUTO_PARAM_META[autoParam].color }}
              value={autoParam}
              onChange={(e) => setAutoParam(e.target.value as AutomationParam)}
            >
              {(Object.keys(AUTO_PARAM_META) as AutomationParam[]).map((k) => (
                <option key={k} value={k}>
                  {AUTO_PARAM_META[k].label}
                </option>
              ))}
            </select>
          )}

          {!automationMode && (
            <>
              <button
                className="studio-btn subtle icon-only"
                style={{ height: 24, width: 24 }}
                disabled={!selectedClipId}
                onClick={onSplitSelectedClip}
                title="Split Selected Clip at Playhead"
              >
                <Scissors size={12} />
              </button>
              <button
                className="studio-btn subtle icon-only"
                style={{ height: 24, width: 24 }}
                disabled={!selectedClipId}
                onClick={onDuplicateSelectedClip}
                title="Duplicate Selected Clip"
              >
                <Copy size={12} />
              </button>
              <button
                className="studio-btn subtle danger icon-only"
                style={{ height: 24, width: 24 }}
                disabled={!selectedClipId}
                onClick={onDeleteSelectedClip}
                title="Delete Selected Clip"
              >
                <Trash2 size={12} />
              </button>
            </>
          )}
        </div>

        {/* Bounded scrollable Marker Quick-Jump Rail (never overflows!) */}
        {project.markers && project.markers.length > 0 && (
          <div
            style={{
              flex: 1,
              minWidth: 0,
              display: 'flex',
              alignItems: 'center',
              gap: 4,
              overflowX: 'auto',
              padding: '0 4px',
            }}
          >
            {project.markers.map((mk) => (
              <button
                key={mk.id}
                className="studio-btn subtle"
                style={{
                  height: 20,
                  padding: '0 7px',
                  fontSize: 9.5,
                  borderColor: `${mk.color}66`,
                  color: mk.color,
                  flexShrink: 0,
                }}
                onClick={(e) => onJumpToMarker(mk, e.shiftKey)}
                onContextMenu={(e) => {
                  e.preventDefault();
                  onDeleteMarker(mk.id);
                }}
                title={`Klik = Lompat ke ${mk.name} (Bar ${Math.floor(mk.beat / (project.timeSigNum || 4)) + 1}) • Shift+Klik = Loop Bagian • Klik Kanan = Hapus`}
              >
                {mk.name}
              </button>
            ))}
          </div>
        )}

        <div style={{ display: 'flex', alignItems: 'center', gap: 4, flexShrink: 0 }}>
          <button
            className={`studio-btn ${autoFollow ? 'active' : 'subtle'}`}
            style={{ height: 24, padding: '0 7px', fontSize: 10 }}
            onClick={() => setAutoFollow((f) => !f)}
            title="Auto-Follow Playhead: Timeline ikut bergulir otomatis mengikuti garis biru saat Play"
          >
            <Navigation size={11} /> Follow
          </button>
          <button
            className="studio-btn subtle icon-only"
            style={{ height: 24, width: 24 }}
            onClick={() => setPixelsPerBeat((p) => Math.max(18, p * 0.82))}
            title="Zoom Out (Ctrl + Scroll)"
          >
            <ZoomOut size={12} />
          </button>
          <button
            className="studio-btn subtle icon-only"
            style={{ height: 24, width: 24 }}
            onClick={() => setPixelsPerBeat((p) => Math.min(140, p * 1.22))}
            title="Zoom In (Ctrl + Scroll)"
          >
            <ZoomIn size={12} />
          </button>
        </div>
      </div>

      <div ref={wrapRef} className="timeline-canvas-wrap">
        <canvas
          ref={canvasRef}
          onMouseDown={handleMouseDown}
          onMouseMove={handleMouseMove}
          onMouseUp={handleMouseUp}
          onMouseLeave={handleMouseUp}
          onContextMenu={(e) => e.preventDefault()}
          onDoubleClick={handleDoubleClick}
          onWheel={handleWheel}
          style={{
            display: 'block',
            cursor: dragRef.current.kind === 'moveClip' ? 'grabbing' : hoverCursor,
          }}
        />
      </div>

      {/* Interactive Horizontal Scrollbar for Long Songs */}
      {(() => {
        const viewW = Math.max(1, canvasSize.width);
        const ratio = Math.min(1, viewW / Math.max(viewW, totalContentW));
        const thumbW = Math.max(36, ratio * viewW);
        const travel = Math.max(1, viewW - thumbW);
        const thumbLeft = maxScrollX > 0 ? (scrollX / maxScrollX) * travel : 0;
        return (
          <div
            className="canvas-hscroll-bar"
            onMouseDown={(e) => {
              const rect = e.currentTarget.getBoundingClientRect();
              const clickX = e.clientX - rect.left;
              const targetLeft = Math.min(travel, Math.max(0, clickX - thumbW / 2));
              setScrollX((targetLeft / travel) * maxScrollX);
            }}
            title="Seret untuk menggeser timeline kiri / kanan"
          >
            <div
              className="canvas-hscroll-thumb"
              style={{ width: thumbW, left: thumbLeft }}
              onMouseDown={(e) => {
                e.stopPropagation();
                hScrollDragRef.current = {
                  active: true,
                  startClientX: e.clientX,
                  origScrollX: scrollX,
                };
                const onMove = (ev: MouseEvent) => {
                  if (!hScrollDragRef.current.active) return;
                  const dx = ev.clientX - hScrollDragRef.current.startClientX;
                  const next = hScrollDragRef.current.origScrollX + (dx / travel) * maxScrollX;
                  setScrollX(Math.min(maxScrollX, Math.max(0, next)));
                };
                const onUp = () => {
                  hScrollDragRef.current.active = false;
                  window.removeEventListener('mousemove', onMove);
                  window.removeEventListener('mouseup', onUp);
                };
                window.addEventListener('mousemove', onMove);
                window.addEventListener('mouseup', onUp);
              }}
            />
          </div>
        );
      })()}
    </div>
  );
};
