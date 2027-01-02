import React, { useEffect, useRef, useState } from 'react';
import { ChevronLeft, ChevronRight, Keyboard, X } from 'lucide-react';
import { DRUM_PAD_NAMES, Track } from '../types/daw';

interface VirtualKeyboardProps {
  track: Track | null;
  onAuditionNote: (trackId: string, pitch: number, velocity: number, isNoteOn: boolean) => void;
  onAuditionCC: (trackId: string, ccNumber: number, ccValue: number) => void;
  onClose: () => void;
}

interface KeyDef {
  semitone: number;
  label: string;
  pcKey: string;
  isBlack: boolean;
}

// 1.5 octaves mapped to Ableton-style home-row PC keys (A..K, W..U)
const KEY_LAYOUT: KeyDef[] = [
  { semitone: 0, label: 'C', pcKey: 'a', isBlack: false },
  { semitone: 1, label: 'C#', pcKey: 'w', isBlack: true },
  { semitone: 2, label: 'D', pcKey: 's', isBlack: false },
  { semitone: 3, label: 'D#', pcKey: 'e', isBlack: true },
  { semitone: 4, label: 'E', pcKey: 'd', isBlack: false },
  { semitone: 5, label: 'F', pcKey: 'f', isBlack: false },
  { semitone: 6, label: 'F#', pcKey: 't', isBlack: true },
  { semitone: 7, label: 'G', pcKey: 'g', isBlack: false },
  { semitone: 8, label: 'G#', pcKey: 'y', isBlack: true },
  { semitone: 9, label: 'A', pcKey: 'h', isBlack: false },
  { semitone: 10, label: 'A#', pcKey: 'u', isBlack: true },
  { semitone: 11, label: 'B', pcKey: 'j', isBlack: false },
  { semitone: 12, label: 'C', pcKey: 'k', isBlack: false },
  { semitone: 13, label: 'C#', pcKey: 'o', isBlack: true },
  { semitone: 14, label: 'D', pcKey: 'l', isBlack: false },
  { semitone: 15, label: 'D#', pcKey: 'p', isBlack: true },
  { semitone: 16, label: 'E', pcKey: ';', isBlack: false },
];

export const VirtualKeyboard: React.FC<VirtualKeyboardProps> = ({
  track,
  onAuditionNote,
  onAuditionCC,
  onClose,
}) => {
  // Default C2 (36) for Drum Rack so keys A/D/F#/etc hit Kick/Snare/Hats, C3 (48) for Synths
  const [baseOctave, setBaseOctave] = useState<number>(3);
  const [sustainOn, setSustainOn] = useState<boolean>(false);
  const [pressedPitches, setPressedPitches] = useState<Set<number>>(new Set());
  const heldByKeyRef = useRef<Map<string, number>>(new Map());

  const toggleSustain = () => {
    if (!track || track.type === 'audio') return;
    const next = !sustainOn;
    setSustainOn(next);
    onAuditionCC(track.id, 64, next ? 127 : 0);
  };

  useEffect(() => {
    if (track?.type === 'drum') {
      setBaseOctave(2); // C2 = MIDI 36 (Kick!)
    } else if (track?.type === 'midi') {
      setBaseOctave(3); // C3 = MIDI 48
    }
  }, [track?.id, track?.type]);

  const baseMidi = (baseOctave + 1) * 12;

  const triggerNoteOn = (pitch: number) => {
    if (!track || track.type === 'audio') return;
    onAuditionNote(track.id, pitch, 0.88, true);
    setPressedPitches((prev) => new Set(prev).add(pitch));
  };

  const triggerNoteOff = (pitch: number) => {
    if (!track || track.type === 'audio') return;
    onAuditionNote(track.id, pitch, 0, false);
    setPressedPitches((prev) => {
      const next = new Set(prev);
      next.delete(pitch);
      return next;
    });
  };

  // Global computer-keyboard playing (Ableton-style)
  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      if (e.repeat || e.ctrlKey || e.metaKey || e.altKey) return;
      const target = e.target as HTMLElement | null;
      if (target && (target.tagName === 'INPUT' || target.tagName === 'SELECT' || target.tagName === 'TEXTAREA')) {
        return;
      }

      const key = e.key.toLowerCase();
      if (key === 'z') {
        setBaseOctave((o) => Math.max(1, o - 1));
        return;
      }
      if (key === 'x') {
        setBaseOctave((o) => Math.min(6, o + 1));
        return;
      }

      const def = KEY_LAYOUT.find((k) => k.pcKey === key);
      if (def && track && track.type !== 'audio') {
        const pitch = baseMidi + def.semitone;
        if (!heldByKeyRef.current.has(key)) {
          heldByKeyRef.current.set(key, pitch);
          triggerNoteOn(pitch);
        }
      }
    };

    const onKeyUp = (e: KeyboardEvent) => {
      const key = e.key.toLowerCase();
      const pitch = heldByKeyRef.current.get(key);
      if (pitch !== undefined) {
        heldByKeyRef.current.delete(key);
        triggerNoteOff(pitch);
      }
    };

    const onBlur = () => {
      heldByKeyRef.current.forEach((pitch) => triggerNoteOff(pitch));
      heldByKeyRef.current.clear();
    };

    window.addEventListener('keydown', onKeyDown);
    window.addEventListener('keyup', onKeyUp);
    window.addEventListener('blur', onBlur);
    return () => {
      window.removeEventListener('keydown', onKeyDown);
      window.removeEventListener('keyup', onKeyUp);
      window.removeEventListener('blur', onBlur);
    };
  }, [track, baseMidi]);

  const whiteKeys = KEY_LAYOUT.filter((k) => !k.isBlack);
  const blackKeys = KEY_LAYOUT.filter((k) => k.isBlack);
  const whiteW = 46;

  // Map black key semitone to visual left offset in white-key units
  const blackOffsetIndex: Record<number, number> = {
    1: 0.68,
    3: 1.72,
    6: 3.68,
    8: 4.7,
    10: 5.74,
    13: 7.68,
    15: 8.72,
  };

  return (
    <div className="virtual-keyboard-bar">
      <div className="vk-sidebar">
        <div style={{ display: 'flex', alignItems: 'center', gap: 6, fontWeight: 700, fontSize: 11.5 }}>
          <Keyboard size={13} color="#38bdf8" />
          <span>MIDI Keyboard</span>
        </div>
        <div style={{ fontSize: 10, color: 'var(--text-muted)' }}>
          Target:{' '}
          <strong style={{ color: track?.color || '#fff' }}>
            {track ? (track.type === 'audio' ? `${track.name} (Audio)` : track.name) : 'None'}
          </strong>
        </div>
        <div style={{ display: 'flex', alignItems: 'center', gap: 4 }}>
          <button
            className="studio-btn subtle icon-only"
            style={{ width: 22, height: 22 }}
            onClick={() => setBaseOctave((o) => Math.max(1, o - 1))}
            title="Octave Down (Z)"
          >
            <ChevronLeft size={12} />
          </button>
          <span style={{ fontFamily: 'var(--font-mono)', fontSize: 11, minWidth: 54, textAlign: 'center' }}>
            Oct C{baseOctave}
          </span>
          <button
            className="studio-btn subtle icon-only"
            style={{ width: 22, height: 22 }}
            onClick={() => setBaseOctave((o) => Math.min(6, o + 1))}
            title="Octave Up (X)"
          >
            <ChevronRight size={12} />
          </button>
          <button
            className={`toggle-chip ${sustainOn ? 'on' : ''}`}
            style={{ marginLeft: 4 }}
            onClick={toggleSustain}
            title="Virtual Sustain Pedal (MIDI CC64): Tahan ekor nada piano/synth!"
          >
            {sustainOn ? 'SUS ON' : 'SUS'}
          </button>
        </div>
        <div style={{ fontSize: 9.5, color: 'var(--text-muted)' }}>
          Ketik <code>A–;</code> / <code>W–P</code> • <code>Z/X</code> Oktaf
        </div>
      </div>

      <div className="vk-keys-wrap" style={{ width: whiteKeys.length * whiteW, position: 'relative' }}>
        {whiteKeys.map((k) => {
          const pitch = baseMidi + k.semitone;
          const active = pressedPitches.has(pitch);
          const drumName = track?.type === 'drum' ? DRUM_PAD_NAMES[pitch] : undefined;
          return (
            <button
              key={k.semitone}
              className={`vk-white-key ${active ? 'active' : ''}`}
              style={{ width: whiteW }}
              onMouseDown={() => triggerNoteOn(pitch)}
              onMouseUp={() => triggerNoteOff(pitch)}
              onMouseLeave={() => active && triggerNoteOff(pitch)}
            >
              <span className="vk-pc-hint">{k.pcKey.toUpperCase()}</span>
              <span className="vk-note-hint">
                {drumName || `${k.label}${baseOctave + Math.floor(k.semitone / 12)}`}
              </span>
            </button>
          );
        })}

        {blackKeys.map((k) => {
          const pitch = baseMidi + k.semitone;
          const active = pressedPitches.has(pitch);
          const leftPx = (blackOffsetIndex[k.semitone] ?? 0) * whiteW;
          const drumName = track?.type === 'drum' ? DRUM_PAD_NAMES[pitch] : undefined;
          return (
            <button
              key={k.semitone}
              className={`vk-black-key ${active ? 'active' : ''}`}
              style={{ left: leftPx }}
              onMouseDown={() => triggerNoteOn(pitch)}
              onMouseUp={() => triggerNoteOff(pitch)}
              onMouseLeave={() => active && triggerNoteOff(pitch)}
              title={drumName || k.label}
            >
              <span style={{ fontSize: 9, opacity: 0.85 }}>{k.pcKey.toUpperCase()}</span>
            </button>
          );
        })}
      </div>

      <button
        className="studio-btn subtle icon-only"
        style={{ alignSelf: 'flex-start' }}
        onClick={onClose}
        title="Close Virtual Keyboard"
      >
        <X size={13} />
      </button>
    </div>
  );
};
