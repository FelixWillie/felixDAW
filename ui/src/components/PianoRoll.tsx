import React, { useEffect, useRef, useState } from 'react';
import { Clip, DRUM_PAD_NAMES, MidiNote, Track } from '../types/daw';
import { useCanvasSize } from '../hooks/useCanvasSize';

interface PianoRollProps {
  track: Track | null;
  clip: Clip | null;
  playheadBeat: number;
  timeSigNum?: number;
  onUpdateClipNotes: (trackId: string, clipId: string, notes: MidiNote[]) => void;
  onAuditionNote: (trackId: string, pitch: number, velocity: number, isNoteOn: boolean) => void;
}

const KEY_WIDTH = 74;
const ROW_H = 17;
const VEL_LANE_H = 62;
const MIN_PITCH = 28; // E1
const MAX_PITCH = 84; // C6
const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];

function velocityColor(vel: number): string {
  if (vel >= 106) return '#fbbf24';
  if (vel >= 72) return '#34d399';
  return '#7dd3fc';
}

const SCALE_DEFS: Record<string, { label: string; root: number; intervals: number[] }> = {
  off: { label: 'Scale: Off', root: 0, intervals: [] },
  c_major: { label: 'Scale: C Major', root: 0, intervals: [0, 2, 4, 5, 7, 9, 11] },
  a_minor: { label: 'Scale: A Minor', root: 9, intervals: [0, 2, 3, 5, 7, 8, 10] },
  d_minor: { label: 'Scale: D Minor', root: 2, intervals: [0, 2, 3, 5, 7, 8, 10] },
  g_major: { label: 'Scale: G Major', root: 7, intervals: [0, 2, 4, 5, 7, 9, 11] },
  f_major: { label: 'Scale: F Major', root: 5, intervals: [0, 2, 4, 5, 7, 9, 11] },
};

function isPitchInScale(pitch: number, scaleKey: string): boolean {
  const def = SCALE_DEFS[scaleKey];
  if (!def || def.intervals.length === 0) return false;
  const rel = ((pitch % 12) - def.root + 12) % 12;
  return def.intervals.includes(rel);
}

function isBlackKey(pitch: number): boolean {
  const m = pitch % 12;
  return m === 1 || m === 3 || m === 6 || m === 8 || m === 10;
}

function pitchLabel(pitch: number, isDrum: boolean): string {
  if (isDrum && DRUM_PAD_NAMES[pitch]) {
    return `${DRUM_PAD_NAMES[pitch]}`;
  }
  const octave = Math.floor(pitch / 12) - 1;
  return `${NOTE_NAMES[pitch % 12]}${octave}`;
}

export const PianoRoll: React.FC<PianoRollProps> = ({
  track,
  clip,
  playheadBeat,
  timeSigNum = 4,
  onUpdateClipNotes,
  onAuditionNote,
}) => {
  const wrapRef = useRef<HTMLDivElement | null>(null);
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const canvasSize = useCanvasSize(wrapRef);
  const [quantize, setQuantize] = useState(0.25); // 1/16 default
  const [pxPerBeat, setPxPerBeat] = useState(72);
  const [scrollY, setScrollY] = useState(340);
  const [scrollX, setScrollX] = useState(0);
  const [activeKeyPitch, setActiveKeyPitch] = useState<number | null>(null);
  const [scaleKey, setScaleKey] = useState<string>('a_minor');
  const [hoverCursor, setHoverCursor] = useState<string>('crosshair');
  const [confirmClear, setConfirmClear] = useState(false);

  useEffect(() => {
    if (!confirmClear) return;
    const t = setTimeout(() => setConfirmClear(false), 3000);
    return () => clearTimeout(t);
  }, [confirmClear]);

  const dragNoteRef = useRef<{
    mode: 'none' | 'move' | 'resize' | 'audition' | 'velocity';
    noteId?: string;
    origStart?: number;
    origLen?: number;
    origPitch?: number;
    anchorBeat?: number;
    auditionPitch?: number;
  }>({ mode: 'none' });

  // Auto-center pitch scroll when switching between Drum Rack and Synth tracks
  useEffect(() => {
    if (!track) return;
    const targetPitch = track.type === 'drum' ? 46 : 67;
    const rowIdx = MAX_PITCH - targetPitch;
    setScrollY(Math.max(0, rowIdx * ROW_H - 40));
  }, [track?.id, track?.type]);

  useEffect(() => {
    const canvas = canvasRef.current;
    const wrap = wrapRef.current;
    if (!canvas || !wrap || !track || !clip || clip.kind !== 'midi') return;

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

    const gridH = Math.max(80, height - VEL_LANE_H);
    const velTopY = gridH;

    ctx.fillStyle = '#0c1018';
    ctx.fillRect(0, 0, width, height);

    const isDrum = track.type === 'drum';
    const totalRows = MAX_PITCH - MIN_PITCH + 1;

    // Clip pitch grid strictly above Velocity Lane
    ctx.save();
    ctx.beginPath();
    ctx.rect(0, 0, width, gridH);
    ctx.clip();

    // 1. Pitch Rows Grid
    for (let r = 0; r < totalRows; r++) {
      const pitch = MAX_PITCH - r;
      const y = r * ROW_H - scrollY;
      if (y + ROW_H < 0 || y > gridH) continue;

      const black = isBlackKey(pitch);
      const inScale = !isDrum && scaleKey !== 'off' && isPitchInScale(pitch, scaleKey);
      ctx.fillStyle = inScale ? '#13222d' : black ? '#0b0f17' : '#111622';
      ctx.fillRect(KEY_WIDTH, y, width - KEY_WIDTH, ROW_H);

      if (pitch % 12 === 0) {
        ctx.strokeStyle = 'rgba(148,163,184,0.22)';
      } else {
        ctx.strokeStyle = 'rgba(148,163,184,0.08)';
      }
      ctx.beginPath();
      ctx.moveTo(KEY_WIDTH, y + ROW_H - 0.5);
      ctx.lineTo(width, y + ROW_H - 0.5);
      ctx.stroke();
    }

    // 2. Vertical Quantize Gridlines
    const clipLen = Math.max(4, clip.lengthBeats);
    const step = Math.max(0.25, quantize);
    const maxBeat = Math.ceil(clipLen + 4);
    for (let b = 0; b <= maxBeat; b += step) {
      const x = Math.round(KEY_WIDTH + b * pxPerBeat - scrollX) + 0.5;
      if (x < KEY_WIDTH || x > width) continue;
      const isBar = Math.abs(b % Math.max(1, timeSigNum)) < 0.001;
      const isBeat = Math.abs(b % 1) < 0.001;
      ctx.strokeStyle = isBar ? 'rgba(148,163,184,0.28)' : isBeat ? 'rgba(148,163,184,0.14)' : 'rgba(148,163,184,0.06)';
      ctx.beginPath();
      ctx.moveTo(x, 0);
      ctx.lineTo(x, gridH);
      ctx.stroke();
    }

    // Clip end boundary shade
    const endX = KEY_WIDTH + clip.lengthBeats * pxPerBeat - scrollX;
    if (endX < width) {
      ctx.fillStyle = 'rgba(0, 0, 0, 0.35)';
      ctx.fillRect(Math.max(KEY_WIDTH, endX), 0, width - endX, gridH);
    }

    // 3. Draw MIDI Notes
    const notes = clip.notes || [];
    for (const n of notes) {
      const r = MAX_PITCH - n.pitch;
      const ny = r * ROW_H - scrollY + 1;
      const nx = KEY_WIDTH + n.startBeat * pxPerBeat - scrollX;
      const nw = Math.max(6, n.lengthBeats * pxPerBeat - 1);
      if (ny + ROW_H < 0 || ny > gridH || nx + nw < KEY_WIDTH || nx > width) continue;

      const velAlpha = 0.45 + (n.velocity / 127) * 0.55;
      ctx.fillStyle = track.color;
      ctx.globalAlpha = velAlpha;
      ctx.beginPath();
      ctx.roundRect(nx, ny, nw, ROW_H - 2, 3);
      ctx.fill();
      ctx.globalAlpha = 1;

      ctx.strokeStyle = '#ffffffaa';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.roundRect(nx + 0.5, ny + 0.5, nw - 1, ROW_H - 3, 3);
      ctx.stroke();
    }

    // 4. Playhead inside clip (pitch grid)
    const localPlayBeat = playheadBeat - clip.startBeat;
    if (localPlayBeat >= 0 && localPlayBeat <= clip.lengthBeats) {
      const px = KEY_WIDTH + localPlayBeat * pxPerBeat - scrollX;
      if (px >= KEY_WIDTH && px <= width) {
        ctx.strokeStyle = '#7dd3fc';
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.moveTo(px, 0);
        ctx.lineTo(px, gridH);
        ctx.stroke();
      }
    }

    // 5. Left Piano Keyboard / Drum Pad Sidebar
    ctx.fillStyle = '#090d14';
    ctx.fillRect(0, 0, KEY_WIDTH, gridH);

    ctx.font = '600 10px JetBrains Mono, Consolas, monospace';
    for (let r = 0; r < totalRows; r++) {
      const pitch = MAX_PITCH - r;
      const y = r * ROW_H - scrollY;
      if (y + ROW_H < 0 || y > gridH) continue;

      const black = isBlackKey(pitch);
      const isActive = activeKeyPitch === pitch;
      const hasDrumName = isDrum && Boolean(DRUM_PAD_NAMES[pitch]);

      if (isActive) {
        ctx.fillStyle = '#7dd3fc';
      } else if (hasDrumName) {
        ctx.fillStyle = '#1d2536';
      } else {
        ctx.fillStyle = black ? '#101520' : '#d5dce8';
      }
      ctx.fillRect(0, y, KEY_WIDTH - 1, ROW_H - 1);

      if (hasDrumName || pitch % 12 === 0 || isActive) {
        ctx.fillStyle = isActive
          ? '#090d14'
          : hasDrumName
            ? '#f8fafc'
            : black
              ? '#94a3b8'
              : '#1e293b';
        ctx.fillText(pitchLabel(pitch, isDrum), 6, y + ROW_H - 4.5);
      }
    }

    ctx.strokeStyle = 'rgba(148,163,184,0.24)';
    ctx.beginPath();
    ctx.moveTo(KEY_WIDTH - 0.5, 0);
    ctx.lineTo(KEY_WIDTH - 0.5, gridH);
    ctx.stroke();
    ctx.restore(); // end pitch grid clip

    // 6. v1.0 Interactive Velocity & Expression Lane (bottom VEL_LANE_H strip)
    ctx.fillStyle = '#090d15';
    ctx.fillRect(0, velTopY, width, VEL_LANE_H);
    ctx.strokeStyle = 'rgba(148,163,184,0.28)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(0, velTopY + 0.5);
    ctx.lineTo(width, velTopY + 0.5);
    ctx.stroke();

    // Left VEL Label Gutter
    ctx.fillStyle = '#0d121d';
    ctx.fillRect(0, velTopY + 1, KEY_WIDTH - 1, VEL_LANE_H - 1);
    ctx.strokeStyle = 'rgba(148,163,184,0.24)';
    ctx.beginPath();
    ctx.moveTo(KEY_WIDTH - 0.5, velTopY);
    ctx.lineTo(KEY_WIDTH - 0.5, height);
    ctx.stroke();
    ctx.fillStyle = '#9aa8be';
    ctx.font = '700 9.5px JetBrains Mono, Consolas, monospace';
    ctx.fillText('VELOCITY', 8, velTopY + 16);
    ctx.fillStyle = '#65738b';
    ctx.font = '600 8.5px JetBrains Mono, Consolas, monospace';
    ctx.fillText('127', 48, velTopY + 16);
    ctx.fillText('64', 52, velTopY + VEL_LANE_H / 2 + 4);
    ctx.fillText('1', 57, height - 6);

    // Mid reference line (vel 64)
    ctx.strokeStyle = 'rgba(148,163,184,0.12)';
    ctx.beginPath();
    ctx.moveTo(KEY_WIDTH, Math.round(velTopY + VEL_LANE_H * 0.5) + 0.5);
    ctx.lineTo(width, Math.round(velTopY + VEL_LANE_H * 0.5) + 0.5);
    ctx.stroke();

    // Draw Velocity Stems + Caps aligned 1:1 with MIDI notes
    const barPlotH = VEL_LANE_H - 12;
    for (const n of notes) {
      const nx = KEY_WIDTH + n.startBeat * pxPerBeat - scrollX + 4;
      if (nx < KEY_WIDTH + 2 || nx > width - 2) continue;
      const norm = Math.max(0.05, Math.min(1, n.velocity / 127));
      const topY = height - 5 - norm * barPlotH;
      const col = velocityColor(n.velocity);

      ctx.strokeStyle = col;
      ctx.lineWidth = 2.5;
      ctx.beginPath();
      ctx.moveTo(nx, height - 4);
      ctx.lineTo(nx, topY);
      ctx.stroke();

      ctx.fillStyle = col;
      ctx.beginPath();
      ctx.arc(nx, topY, 3.5, 0, Math.PI * 2);
      ctx.fill();
    }

    // Playhead through Velocity Lane
    if (localPlayBeat >= 0 && localPlayBeat <= clip.lengthBeats) {
      const px = KEY_WIDTH + localPlayBeat * pxPerBeat - scrollX;
      if (px >= KEY_WIDTH && px <= width) {
        ctx.strokeStyle = 'rgba(125,211,252,0.55)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(px, velTopY);
        ctx.lineTo(px, height);
        ctx.stroke();
      }
    }

    ctx.restore();
  }, [
    track,
    clip,
    playheadBeat,
    timeSigNum,
    quantize,
    pxPerBeat,
    scrollX,
    scrollY,
    activeKeyPitch,
    scaleKey,
    canvasSize.width,
    canvasSize.height,
  ]);

  if (!track || !clip || clip.kind !== 'midi') {
    return (
      <div
        style={{
          flex: 1,
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'center',
          color: 'var(--text-muted)',
          fontSize: 12,
        }}
      >
        Select or double-click a MIDI / Drum clip in the Arrangement Timeline to edit notes in the
        Piano Roll.
      </div>
    );
  }

  const getPointer = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const rect = canvasRef.current!.getBoundingClientRect();
    const x = e.clientX - rect.left;
    const y = e.clientY - rect.top;
    const gridH = Math.max(80, rect.height - VEL_LANE_H);
    const inVelLane = y >= gridH;
    const beat = Math.max(0, (x - KEY_WIDTH + scrollX) / pxPerBeat);
    const row = Math.floor((y + scrollY) / ROW_H);
    const pitch = Math.min(MAX_PITCH, Math.max(MIN_PITCH, MAX_PITCH - row));
    const velFromY = Math.round(
      Math.min(127, Math.max(10, ((rect.height - 5 - y) / Math.max(12, VEL_LANE_H - 12)) * 127)),
    );
    return { x, y, beat, pitch, inVelLane, velFromY };
  };

  const paintVelocityAt = (x: number, vel: number) => {
    const notes = clip.notes || [];
    if (notes.length === 0) return;
    let changed = false;
    const next = notes.map((n) => {
      const nx = KEY_WIDTH + n.startBeat * pxPerBeat - scrollX + 4;
      if (Math.abs(x - nx) <= Math.max(10, pxPerBeat * 0.22)) {
        changed = true;
        return { ...n, velocity: vel };
      }
      return n;
    });
    if (changed) {
      onUpdateClipNotes(track.id, clip.id, next);
    }
  };

  const snap = (b: number) => Math.max(0, Math.floor(b / quantize) * quantize);

  const handleMouseDown = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const { x, beat, pitch, inVelLane, velFromY } = getPointer(e);
    const notes = clip.notes || [];

    // Interactive Velocity Lane Drag / Paint!
    if (inVelLane) {
      if (x >= KEY_WIDTH) {
        dragNoteRef.current = { mode: 'velocity' };
        paintVelocityAt(x, velFromY);
      }
      return;
    }

    // Left sidebar keyboard audition
    if (x < KEY_WIDTH) {
      setActiveKeyPitch(pitch);
      dragNoteRef.current = { mode: 'audition', auditionPitch: pitch };
      onAuditionNote(track.id, pitch, 0.85, true);
      return;
    }

    // Hit test existing note
    const hit = notes.find((n) => {
      const nx = KEY_WIDTH + n.startBeat * pxPerBeat - scrollX;
      const nw = Math.max(6, n.lengthBeats * pxPerBeat);
      return n.pitch === pitch && x >= nx && x <= nx + nw;
    });

    // Right-click deletes note
    if (e.button === 2) {
      if (hit) {
        onUpdateClipNotes(
          track.id,
          clip.id,
          notes.filter((n) => n.id !== hit.id),
        );
      }
      return;
    }

    if (hit) {
      const nx = KEY_WIDTH + hit.startBeat * pxPerBeat - scrollX;
      const nw = Math.max(6, hit.lengthBeats * pxPerBeat);
      const onRightEdge = x >= nx + nw - 8;
      dragNoteRef.current = {
        mode: onRightEdge ? 'resize' : 'move',
        noteId: hit.id,
        origStart: hit.startBeat,
        origLen: hit.lengthBeats,
        origPitch: hit.pitch,
        anchorBeat: beat,
      };
      onAuditionNote(track.id, hit.pitch, hit.velocity / 127, true);
      setTimeout(() => onAuditionNote(track.id, hit.pitch, 0, false), 140);
    } else {
      // Draw a brand-new note!
      const newNote: MidiNote = {
        id: `n_${Date.now()}_${Math.floor(Math.random() * 1000)}`,
        pitch,
        startBeat: snap(beat),
        lengthBeats: Math.max(0.25, quantize),
        velocity: 105,
      };
      onUpdateClipNotes(track.id, clip.id, [...notes, newNote]);
      onAuditionNote(track.id, pitch, 0.85, true);
      setTimeout(() => onAuditionNote(track.id, pitch, 0, false), 160);
      dragNoteRef.current = {
        mode: 'resize',
        noteId: newNote.id,
        origStart: newNote.startBeat,
        origLen: newNote.lengthBeats,
        origPitch: newNote.pitch,
        anchorBeat: beat,
      };
    }
  };

  const handleMouseMove = (e: React.MouseEvent<HTMLCanvasElement>) => {
    const drag = dragNoteRef.current;
    const { x, beat, pitch, inVelLane, velFromY } = getPointer(e);

    if (drag.mode === 'none') {
      if (inVelLane) {
        setHoverCursor(x >= KEY_WIDTH ? 'ns-resize' : 'default');
        return;
      }
      if (x < KEY_WIDTH) {
        setHoverCursor('pointer');
        return;
      }
      const notes = clip.notes || [];
      const hit = notes.find((n) => {
        const nx = KEY_WIDTH + n.startBeat * pxPerBeat - scrollX;
        const nw = Math.max(6, n.lengthBeats * pxPerBeat);
        return n.pitch === pitch && x >= nx && x <= nx + nw;
      });
      if (hit) {
        const nx = KEY_WIDTH + hit.startBeat * pxPerBeat - scrollX;
        const nw = Math.max(6, hit.lengthBeats * pxPerBeat);
        setHoverCursor(x >= nx + nw - 8 ? 'ew-resize' : 'grab');
      } else {
        setHoverCursor('crosshair');
      }
      return;
    }
    if (drag.mode === 'audition') return;

    if (drag.mode === 'velocity') {
      if (x >= KEY_WIDTH) paintVelocityAt(x, velFromY);
      return;
    }
    const notes = clip.notes || [];

    if (drag.mode === 'move' && drag.noteId) {
      const delta = beat - (drag.anchorBeat ?? 0);
      const nextStart = Math.max(0, Math.round(((drag.origStart ?? 0) + delta) / quantize) * quantize);
      onUpdateClipNotes(
        track.id,
        clip.id,
        notes.map((n) => (n.id === drag.noteId ? { ...n, startBeat: nextStart, pitch } : n)),
      );
    } else if (drag.mode === 'resize' && drag.noteId) {
      const delta = beat - (drag.anchorBeat ?? 0);
      const nextLen = Math.max(
        quantize,
        Math.round(((drag.origLen ?? quantize) + delta) / quantize) * quantize,
      );
      onUpdateClipNotes(
        track.id,
        clip.id,
        notes.map((n) => (n.id === drag.noteId ? { ...n, lengthBeats: nextLen } : n)),
      );
    }
  };

  const handleMouseUp = () => {
    if (dragNoteRef.current.mode === 'audition' && dragNoteRef.current.auditionPitch !== undefined) {
      onAuditionNote(track.id, dragNoteRef.current.auditionPitch, 0, false);
      setActiveKeyPitch(null);
    }
    dragNoteRef.current = { mode: 'none' };
  };

  const handleWheel = (e: React.WheelEvent<HTMLCanvasElement>) => {
    if (e.shiftKey) {
      setScrollX((sx) => Math.max(0, sx + e.deltaY * 0.6));
    } else if (e.ctrlKey) {
      e.preventDefault();
      setPxPerBeat((p) => Math.min(180, Math.max(32, p * (e.deltaY < 0 ? 1.12 : 0.88))));
    } else {
      const maxScroll = (MAX_PITCH - MIN_PITCH + 1) * ROW_H - 160;
      setScrollY((sy) => Math.min(maxScroll, Math.max(0, sy + e.deltaY * 0.5)));
    }
  };

  return (
    <div style={{ flex: 1, display: 'flex', flexDirection: 'column', minHeight: 0 }}>
      <div
        style={{
          height: 30,
          background: '#111622',
          borderBottom: '1px solid var(--border-subtle)',
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'space-between',
          padding: '0 10px',
          gap: 8,
          overflowX: 'auto',
        }}
      >
        <div style={{ display: 'flex', alignItems: 'center', gap: 7, minWidth: 0, flexShrink: 0 }}>
          <span
            style={{
              width: 8,
              height: 8,
              borderRadius: 2,
              background: track.color,
            }}
          />
          <span style={{ fontWeight: 600 }}>
            {track.name} — {clip.name}
          </span>
          <span style={{ color: 'var(--text-muted)', fontSize: 10.5 }}>
            ({clip.notes?.length ?? 0} notes)
          </span>
        </div>

        <div style={{ display: 'flex', alignItems: 'center', gap: 6 }}>
          {track.type !== 'drum' && (
            <select
              className="studio-select"
              style={{ height: 22, padding: '0 6px' }}
              value={scaleKey}
              onChange={(e) => setScaleKey(e.target.value)}
              title="Sorot baris nada yang cocok secara harmonis agar pemula tidak fals!"
            >
              {Object.entries(SCALE_DEFS).map(([k, v]) => (
                <option key={k} value={k}>
                  {v.label}
                </option>
              ))}
            </select>
          )}
          <button
            className="studio-btn subtle"
            style={{ height: 22, padding: '0 7px', fontSize: 10.5 }}
            onClick={() => {
              const now = Date.now();
              if (track.type === 'drum') {
                // Instant 4-beat modern starter drum pattern
                const beat: MidiNote[] = [
                  { id: `g_${now}_1`, pitch: 36, startBeat: 0, lengthBeats: 0.25, velocity: 118 },
                  { id: `g_${now}_2`, pitch: 42, startBeat: 0.5, lengthBeats: 0.2, velocity: 78 },
                  { id: `g_${now}_3`, pitch: 38, startBeat: 1, lengthBeats: 0.25, velocity: 110 },
                  { id: `g_${now}_4`, pitch: 42, startBeat: 1.5, lengthBeats: 0.2, velocity: 78 },
                  { id: `g_${now}_5`, pitch: 36, startBeat: 2, lengthBeats: 0.25, velocity: 118 },
                  { id: `g_${now}_6`, pitch: 36, startBeat: 2.5, lengthBeats: 0.25, velocity: 98 },
                  { id: `g_${now}_7`, pitch: 38, startBeat: 3, lengthBeats: 0.25, velocity: 114 },
                  { id: `g_${now}_8`, pitch: 46, startBeat: 3.5, lengthBeats: 0.25, velocity: 88 },
                ];
                onUpdateClipNotes(track.id, clip.id, beat);
              } else {
                // Instant Pop/EDM chord progression Am - F - C - G
                const chords = [
                  [57, 60, 64],
                  [53, 57, 60],
                  [60, 64, 67],
                  [55, 59, 62],
                ];
                const gen: MidiNote[] = [];
                chords.forEach((ch, bi) => {
                  if (bi * 1 >= clip.lengthBeats) return;
                  const step = clip.lengthBeats >= 8 ? 4 : 1;
                  ch.forEach((p, pi) => {
                    if (bi * step < clip.lengthBeats) {
                      gen.push({
                        id: `gc_${now}_${bi}_${pi}`,
                        pitch: p,
                        startBeat: bi * step,
                        lengthBeats: step * 0.9,
                        velocity: 88,
                      });
                    }
                  });
                });
                onUpdateClipNotes(track.id, clip.id, gen);
              }
            }}
            title={
              track.type === 'drum'
                ? 'Isi pola beat drum starter otomatis (1-klik untuk pemula)'
                : 'Isi progresi chord Am-F-C-G otomatis (1-klik untuk pemula)'
            }
          >
            {track.type === 'drum' ? '+ Beat' : '+ Chords'}
          </button>
          <button
            className="studio-btn subtle"
            style={{ height: 22, padding: '0 7px', fontSize: 10.5 }}
            onClick={() => {
              const quantized = (clip.notes || []).map((n) => ({
                ...n,
                startBeat: Math.max(0, Math.round(n.startBeat / quantize) * quantize),
              }));
              onUpdateClipNotes(track.id, clip.id, quantized);
            }}
            title="Rapikan semua nada tepat ke garis grid (Quantize)"
          >
            Quantize
          </button>
          <button
            className="studio-btn subtle"
            style={{ height: 22, padding: '0 7px', fontSize: 10.5, color: '#fbbf24' }}
            onClick={() => {
              const step = Math.max(0.25, quantize);
              const swung = (clip.notes || []).map((n) => {
                const idxFloat = n.startBeat / step;
                const idx = Math.round(idxFloat);
                if (Math.abs(idxFloat - idx) < 0.22 && idx % 2 === 1) {
                  return {
                    ...n,
                    startBeat: Math.min(clip.lengthBeats - 0.05, n.startBeat + step * 0.28),
                  };
                }
                return n;
              });
              onUpdateClipNotes(track.id, clip.id, swung);
            }}
            title="Groove Swing: Geser sedikit nada off-beat (ketukan ganjil 1/16 atau 1/8) agar groove lebih hidup & tidak kaku!"
          >
            Swing
          </button>
          <button
            className="studio-btn subtle"
            style={{ height: 22, padding: '0 7px', fontSize: 10.5, color: '#6ee7b7' }}
            onClick={() => {
              const humanized = (clip.notes || []).map((n) => {
                const timingJitter = (Math.random() * 2 - 1) * 0.025;
                const velJitter = Math.round((Math.random() * 2 - 1) * 12);
                return {
                  ...n,
                  startBeat: Math.max(0, Math.min(clip.lengthBeats - 0.05, n.startBeat + timingJitter)),
                  velocity: Math.max(20, Math.min(127, n.velocity + velJitter)),
                };
              });
              onUpdateClipNotes(track.id, clip.id, humanized);
            }}
            title="Humanize: Tambah variasi timing mikro (±12ms) & dinamika keras-pelan (velocity) agar terdengar seperti dimainkan manusia sungguhan!"
          >
            Humanize
          </button>
          <button
            className="studio-btn subtle"
            style={{ height: 22, padding: '0 6px', fontSize: 10.5 }}
            onClick={() => {
              const shifted = (clip.notes || []).map((n) => ({
                ...n,
                pitch: Math.max(MIN_PITCH, n.pitch - 12),
              }));
              onUpdateClipNotes(track.id, clip.id, shifted);
            }}
            title="Turunkan semua nada 1 oktaf (-12)"
          >
            -Oct
          </button>
          <button
            className="studio-btn subtle"
            style={{ height: 22, padding: '0 6px', fontSize: 10.5 }}
            onClick={() => {
              const shifted = (clip.notes || []).map((n) => ({
                ...n,
                pitch: Math.min(MAX_PITCH, n.pitch + 12),
              }));
              onUpdateClipNotes(track.id, clip.id, shifted);
            }}
            title="Naikkan semua nada 1 oktaf (+12)"
          >
            +Oct
          </button>
          <button
            className={`studio-btn ${confirmClear ? 'record-active' : 'subtle danger'}`}
            style={{ height: 22, padding: '0 7px', fontSize: 10.5 }}
            onClick={() => {
              if (!confirmClear) {
                setConfirmClear(true);
              } else {
                setConfirmClear(false);
                onUpdateClipNotes(track.id, clip.id, []);
              }
            }}
            title={confirmClear ? 'Klik sekali lagi untuk mengosongkan semua nada di clip ini' : 'Hapus semua nada di clip ini'}
          >
            {confirmClear ? 'Confirm Clear?' : 'Clear'}
          </button>
          <select
            className="studio-select"
            style={{ height: 22, padding: '0 6px' }}
            value={quantize}
            onChange={(e) => setQuantize(Number(e.target.value))}
          >
            <option value={1}>Grid: 1/4</option>
            <option value={0.5}>Grid: 1/8</option>
            <option value={0.25}>Grid: 1/16</option>
          </select>
        </div>
      </div>

      <div ref={wrapRef} style={{ flex: 1, minHeight: 0, position: 'relative', overflow: 'hidden' }}>
        <canvas
          ref={canvasRef}
          onMouseDown={handleMouseDown}
          onMouseMove={handleMouseMove}
          onMouseUp={handleMouseUp}
          onMouseLeave={handleMouseUp}
          onContextMenu={(e) => e.preventDefault()}
          onWheel={handleWheel}
          style={{ display: 'block', cursor: hoverCursor }}
        />
      </div>

      {/* Horizontal Scrollbar for Long MIDI Clips */}
      {(() => {
        const viewW = Math.max(1, canvasSize.width - KEY_WIDTH);
        const contentW = Math.max(viewW, (clip.lengthBeats + 4) * pxPerBeat);
        const maxSX = Math.max(0, contentW - viewW);
        if (maxSX <= 2) return null;
        const thumbW = Math.max(36, (viewW / contentW) * viewW);
        const travel = Math.max(1, viewW - thumbW);
        const thumbLeft = KEY_WIDTH + (scrollX / maxSX) * travel;
        return (
          <div
            className="canvas-hscroll-bar"
            onMouseDown={(e) => {
              const rect = e.currentTarget.getBoundingClientRect();
              const cx = Math.max(0, e.clientX - rect.left - KEY_WIDTH);
              const target = Math.min(travel, Math.max(0, cx - thumbW / 2));
              setScrollX((target / travel) * maxSX);
            }}
          >
            <div
              className="canvas-hscroll-thumb"
              style={{ width: thumbW, left: thumbLeft }}
              onMouseDown={(e) => {
                e.stopPropagation();
                const startX = e.clientX;
                const origSX = scrollX;
                const onMove = (ev: MouseEvent) => {
                  const dx = ev.clientX - startX;
                  setScrollX(Math.min(maxSX, Math.max(0, origSX + (dx / travel) * maxSX)));
                };
                const onUp = () => {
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
