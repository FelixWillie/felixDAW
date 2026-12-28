import React, { useEffect, useRef, useState } from 'react';
import { ZoomIn, ZoomOut, Scissors, Copy, Trash2 } from 'lucide-react';
import { Clip, ProjectState, TelemetryFrame } from '../types/daw';

interface ArrangementTimelineProps {
  project: ProjectState;
  telemetry: TelemetryFrame;
  selectedTrackId: string | null;
  selectedClipId: string | null;
  scrollTop: number;
  onScrollTopChange: (y: number) => void;
  onSelectTrack: (trackId: string) => void;
  onSelectClip: (trackId: string, clipId: string | null) => void;
  onDoubleClickClip: (trackId: string, clipId: string) => void;
  onSeek: (beat: number) => void;
  onLoopRangeChange: (startBeat: number, endBeat: number) => void;
  onUpdateClip: (trackId: string, clipId: string, patch: Partial<Clip>) => void;
  onCreateMidiClip: (trackId: string, startBeat: number) => void;
  onImportAudioAt: (trackId: string, startBeat: number) => void;
  onSplitSelectedClip: () => void;
  onDuplicateSelectedClip: () => void;
  onDeleteSelectedClip: () => void;
}

const RULER_H = 28;
const TRACK_H = 76;

type DragMode =
  | { kind: 'none' }
  | { kind: 'seek' }
  | { kind: 'loopStart' }
  | { kind: 'loopEnd' }
  | { kind: 'moveClip'; trackId: string; clipId: string; origStart: number; anchorBeat: number }
  | { kind: 'resizeClip'; trackId: string; clipId: string; origLen: number; anchorBeat: number };

export const ArrangementTimeline: React.FC<ArrangementTimelineProps> = ({
  project,
  telemetry,
  selectedTrackId,
  selectedClipId,
  scrollTop,
  onScrollTopChange,
  onSelectTrack,
  onSelectClip,
  onDoubleClickClip,
  onSeek,
  onLoopRangeChange,
  onUpdateClip,
  onCreateMidiClip,
  onImportAudioAt,
  onSplitSelectedClip,
  onDuplicateSelectedClip,
  onDeleteSelectedClip,
}) => {
  const wrapRef = useRef<HTMLDivElement | null>(null);
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const [pixelsPerBeat, setPixelsPerBeat] = useState(46);
  const [snapBeats, setSnapBeats] = useState(1.0);
  const [scrollX, setScrollX] = useState(0);
  const dragRef = useRef<DragMode>({ kind: 'none' });

  const snapValue = (beat: number, free: boolean) => {
    if (free || snapBeats <= 0) return Math.max(0, Math.round(beat * 16) / 16);
    return Math.max(0, Math.round(beat / snapBeats) * snapBeats);
  };

  // Render Canvas on state or telemetry update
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

    // Background
    ctx.fillStyle = '#13161d';
    ctx.fillRect(0, 0, width, height);

    const beatsPerBar = project.timeSigNum || 4;
    const startBeatVis = Math.floor(scrollX / pixelsPerBeat);
    const endBeatVis = Math.ceil((scrollX + width) / pixelsPerBeat) + 2;

    // Alternating bar background bands
    for (let b = Math.max(0, startBeatVis - (startBeatVis % beatsPerBar)); b <= endBeatVis; b += beatsPerBar) {
      const barIdx = Math.floor(b / beatsPerBar);
      const x = b * pixelsPerBeat - scrollX;
      const barW = beatsPerBar * pixelsPerBeat;
      if (barIdx % 2 === 1) {
        ctx.fillStyle = 'rgba(255, 255, 255, 0.018)';
        ctx.fillRect(x, RULER_H, barW, height - RULER_H);
      }
    }

    // Track horizontal lanes
    project.tracks.forEach((trk, idx) => {
      const y = RULER_H + idx * TRACK_H - scrollTop;
      if (y + TRACK_H < RULER_H || y > height) return;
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

    // Vertical Beat & Bar Gridlines
    for (let b = Math.max(0, startBeatVis); b <= endBeatVis; b++) {
      const x = Math.round(b * pixelsPerBeat - scrollX) + 0.5;
      const isBar = b % beatsPerBar === 0;
      ctx.strokeStyle = isBar ? '#2e3545' : '#1d222d';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(x, RULER_H);
      ctx.lineTo(x, height);
      ctx.stroke();
    }

    // Draw Clips per track
    project.tracks.forEach((trk, idx) => {
      const laneY = RULER_H + idx * TRACK_H - scrollTop;
      if (laneY + TRACK_H < RULER_H || laneY > height) return;
      for (const clip of trk.clips) {
        const cx = clip.startBeat * pixelsPerBeat - scrollX;
        const cw = Math.max(12, clip.lengthBeats * pixelsPerBeat);
        if (cx + cw < 0 || cx > width) continue;

        const cy = laneY + 5;
        const ch = TRACK_H - 10;
        const isSel = clip.id === selectedClipId;
        const color = clip.color || trk.color;

        // Clip body
        ctx.fillStyle = isSel ? `${color}44` : `${color}28`;
        ctx.beginPath();
        ctx.roundRect(cx, cy, cw, ch, 5);
        ctx.fill();

        // Clip header strip
        ctx.fillStyle = isSel ? color : `${color}cc`;
        ctx.beginPath();
        ctx.roundRect(cx, cy, cw, 18, [5, 5, 0, 0]);
        ctx.fill();

        // Clip outline
        ctx.strokeStyle = isSel ? '#ffffff' : color;
        ctx.lineWidth = isSel ? 1.5 : 1;
        ctx.beginPath();
        ctx.roundRect(cx + 0.5, cy + 0.5, cw - 1, ch - 1, 5);
        ctx.stroke();

        // Clip label
        ctx.save();
        ctx.beginPath();
        ctx.rect(cx + 4, cy, cw - 8, 18);
        ctx.clip();
        ctx.fillStyle = '#0c0e13';
        ctx.font = '600 10.5px Inter, Segoe UI, sans-serif';
        ctx.fillText(clip.name, cx + 6, cy + 12.5);
        ctx.restore();

        // Clip content preview (MIDI notes or Audio waveform)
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

        // Right resize grip indicator
        ctx.fillStyle = 'rgba(255,255,255,0.45)';
        ctx.fillRect(cx + cw - 4, cy + ch / 2 - 7, 2, 14);
      }
    });

    // Ruler bar on top
    ctx.fillStyle = '#1b1f29';
    ctx.fillRect(0, 0, width, RULER_H);
    ctx.strokeStyle = '#363e50';
    ctx.beginPath();
    ctx.moveTo(0, RULER_H - 0.5);
    ctx.lineTo(width, RULER_H - 0.5);
    ctx.stroke();

    // Loop Cycle Highlight on Ruler
    if (project.loopEnabled) {
      const lx = project.loopStartBeat * pixelsPerBeat - scrollX;
      const lw = (project.loopEndBeat - project.loopStartBeat) * pixelsPerBeat;
      ctx.fillStyle = 'rgba(245, 158, 11, 0.25)';
      ctx.fillRect(lx, 2, lw, RULER_H - 4);
      ctx.fillStyle = '#f59e0b';
      ctx.fillRect(lx, 0, lw, 3);
    }

    // Ruler Bar Numbers & Ticks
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

    // Playhead line + cap
    const px = telemetry.playheadBeat * pixelsPerBeat - scrollX;
    if (px >= -8 && px <= width + 8) {
      ctx.strokeStyle = '#38bdf8';
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.moveTo(px, 0);
      ctx.lineTo(px, height);
      ctx.stroke();

      ctx.fillStyle = '#38bdf8';
      ctx.beginPath();
      ctx.moveTo(px - 6, 0);
      ctx.lineTo(px + 6, 0);
      ctx.lineTo(px, 10);
      ctx.closePath();
      ctx.fill();
    }

    ctx.restore();
  }, [project, telemetry.playheadBeat, selectedTrackId, selectedClipId, pixelsPerBeat, scrollX, scrollTop]);

  const getCoords = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const rect = canvasRef.current!.getBoundingClientRect();
    const x = e.clientX - rect.left;
    const y = e.clientY - rect.top;
    const beat = Math.max(0, (x + scrollX) / pixelsPerBeat);
    const trackIndex = Math.floor((y - RULER_H + scrollTop) / TRACK_H);
    return { x, y, beat, trackIndex };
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
    const { x, y, beat, trackIndex } = getCoords(e);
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

    if (trackIndex >= 0 && trackIndex < project.tracks.length) {
      const trk = project.tracks[trackIndex];
      onSelectTrack(trk.id);

      const hit = hitTestClip(trackIndex, x);
      if (hit) {
        onSelectClip(hit.track.id, hit.clip.id);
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
    }
  };

  const handleMouseMove = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const drag = dragRef.current;
    if (drag.kind === 'none') return;

    const { beat } = getCoords(e);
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
    }
  };

  const handleMouseUp = () => {
    dragRef.current = { kind: 'none' };
  };

  const handleDoubleClick = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const { x, y, beat, trackIndex } = getCoords(e);
    if (y <= RULER_H || trackIndex < 0 || trackIndex >= project.tracks.length) return;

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
    <div style={{ flex: 1, minWidth: 0, display: 'flex', flexDirection: 'column' }}>
      <div className="arrangement-toolbar">
        <div style={{ display: 'flex', alignItems: 'center', gap: 6 }}>
          <span style={{ fontSize: 10.5, color: 'var(--text-secondary)', fontWeight: 600 }}>
            SNAP:
          </span>
          <select
            className="studio-select"
            style={{ height: 24, padding: '0 6px' }}
            value={snapBeats}
            onChange={(e) => setSnapBeats(Number(e.target.value))}
          >
            <option value={4}>1 Bar</option>
            <option value={1}>1 Beat</option>
            <option value={0.5}>1/8</option>
            <option value={0.25}>1/16</option>
            <option value={0}>Off</option>
          </select>

          <button
            className="studio-btn subtle"
            style={{ height: 24 }}
            disabled={!selectedClipId}
            onClick={onSplitSelectedClip}
            title="Split Selected Clip at Playhead"
          >
            <Scissors size={12} /> Split
          </button>
          <button
            className="studio-btn subtle"
            style={{ height: 24 }}
            disabled={!selectedClipId}
            onClick={onDuplicateSelectedClip}
            title="Duplicate Selected Clip"
          >
            <Copy size={12} /> Dup
          </button>
          <button
            className="studio-btn subtle danger"
            style={{ height: 24 }}
            disabled={!selectedClipId}
            onClick={onDeleteSelectedClip}
            title="Delete Selected Clip"
          >
            <Trash2 size={12} />
          </button>
        </div>

        <div style={{ display: 'flex', alignItems: 'center', gap: 6 }}>
          <span style={{ fontSize: 10.5, color: 'var(--text-muted)' }}>
            Double-click lane to add clip • Drag clip edge to trim
          </span>
          <button
            className="studio-btn subtle icon-only"
            style={{ height: 24, width: 24 }}
            onClick={() => setPixelsPerBeat((p) => Math.max(18, p * 0.82))}
            title="Zoom Out"
          >
            <ZoomOut size={12} />
          </button>
          <button
            className="studio-btn subtle icon-only"
            style={{ height: 24, width: 24 }}
            onClick={() => setPixelsPerBeat((p) => Math.min(140, p * 1.22))}
            title="Zoom In"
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
          onDoubleClick={handleDoubleClick}
          onWheel={handleWheel}
          style={{ display: 'block', cursor: 'default' }}
        />
      </div>
    </div>
  );
};
