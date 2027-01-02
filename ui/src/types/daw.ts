export type TrackType = 'midi' | 'drum' | 'audio' | 'bus';
export type InstrumentType = 'poly_synth' | 'electric_piano' | 'drum_rack' | 'sampler' | 'vst3' | 'none';
export type SynthWaveform = 'saw' | 'square' | 'triangle' | 'sine';

export interface MidiNote {
  id: string;
  pitch: number; // 0-127
  startBeat: number; // relative to clip start
  lengthBeats: number;
  velocity: number; // 1-127
}

export interface AudioTake {
  id: string;
  name: string;
  filePath: string;
  lengthBeats: number;
  peaks?: number[];
}

export interface Clip {
  id: string;
  kind: 'midi' | 'audio';
  name: string;
  startBeat: number;
  lengthBeats: number;
  color?: string;
  // MIDI clip data
  notes?: MidiNote[];
  // Audio clip data
  filePath?: string;
  offsetBeats?: number;
  gainDb?: number;
  pitchSemitones?: number;
  playbackRate?: number;
  warpEnabled?: boolean;
  fadeInBeats?: number;
  fadeOutBeats?: number;
  reversed?: boolean;
  peaks?: number[]; // normalized 0..1 overview peaks
  takes?: AudioTake[];
  activeTakeIndex?: number;
}

// Hybrid-ready slot for Phase 2 (Ableton Session View / Logic Live Loops)
export interface SessionClipSlot {
  sceneIndex: number;
  clip: Clip | null;
  state: 'empty' | 'stopped' | 'queued' | 'playing';
}

export type AutomationParam = 'volumeDb' | 'pan' | 'cutoffHz' | 'reverbMix';

export interface AutomationPoint {
  id: string;
  beat: number;
  value: number;
}

export interface AutomationLane {
  param: AutomationParam;
  enabled: boolean;
  points: AutomationPoint[];
}

export interface TempoPoint {
  id: string;
  beat: number;
  bpm: number;
}

export interface ArrangementMarker {
  id: string;
  name: string;
  beat: number;
  color: string;
}

export interface SynthParams {
  waveform: SynthWaveform;
  cutoffHz: number;
  resonance: number;
  attackSec: number;
  decaySec: number;
  sustain: number;
  releaseSec: number;
  detuneCents: number;
  gainDb: number;
}

export interface ElectricPianoParams {
  preset: 'rhodes' | 'wurlitzer' | 'fm_bell' | 'organ';
  brightness: number;
  tineAmount: number;
  tremoloDepth: number;
  tremoloRateHz: number;
  releaseSec: number;
  gainDb: number;
}

export interface ArpeggiatorParams {
  enabled: boolean;
  mode: 'up' | 'down' | 'updown';
  rateBeats: number;
  octaves: number;
  gate: number;
}

export interface ChordTriggerParams {
  enabled: boolean;
  preset:
    | 'diatonic_triad'
    | 'diatonic_7th'
    | 'major'
    | 'minor'
    | 'maj7'
    | 'min7'
    | 'sus2'
    | 'sus4'
    | 'power5'
    | 'octave';
  scaleRoot: number;
  scaleMode: 'major' | 'minor';
  inversion: number;
}

export interface ModulationParams {
  lfoEnabled: boolean;
  lfoWaveform: 'sine' | 'triangle' | 'saw' | 'square' | 'random';
  lfoRateBeats: number;
  lfoDepth: number;
  lfoTarget: 'cutoff' | 'pan' | 'volume' | 'eqMid';
  macrosEnabled: boolean;
  macroTone: number;
  macroSpace: number;
  macroPunch: number;
  macroMotion: number;
}

export interface PitchCorrectionParams {
  enabled: boolean;
  keyRoot: number;
  scale: 'chromatic' | 'major' | 'minor' | 'pent_major' | 'pent_minor';
  retuneSpeedMs: number;
  amount: number;
  mix: number;
}

export interface CreativeFxParams {
  gateEnabled: boolean;
  gateThresholdDb: number;
  gateReleaseMs: number;
  deEsserEnabled: boolean;
  deEsserFreqHz: number;
  deEsserThresholdDb: number;
  deEsserAmount: number;
  satEnabled: boolean;
  satDrive: number;
  satMix: number;
  chorusEnabled: boolean;
  chorusRateHz: number;
  chorusDepthMs: number;
  chorusMix: number;
}

export interface DrumPadConfig {
  pitch: number;
  name?: string;
  samplePath?: string;
  gainDb: number;
  pitchSemitones: number;
  pan: number;
  muted: boolean;
}

export interface EqBandParams {
  type: number; // 0=HighPass, 1=LowShelf, 2=Bell, 3=HighShelf
  enabled: boolean;
  freqHz: number;
  gainDb: number;
  q: number;
}

export interface ParametricEqParams {
  enabled: boolean;
  bands: EqBandParams[];
}

export interface SamplerParams {
  samplePath: string;
  sampleName: string;
  rootPitch: number;
  startNorm: number;
  endNorm: number;
  cutoffHz: number;
  resonance: number;
  attackSec: number;
  decaySec: number;
  sustain: number;
  releaseSec: number;
  gainDb: number;
  loopSample: boolean;
}

export interface ChannelStripParams {
  creative?: CreativeFxParams;
  pitchCorrection?: PitchCorrectionParams;
  eqEnabled: boolean;
  eqLowDb: number;
  eqMidDb: number;
  eqHighDb: number;
  paramEq?: ParametricEqParams;
  compEnabled: boolean;
  compThresholdDb: number;
  compRatio: number;
  compSidechainTrackId?: string;
  delayEnabled: boolean;
  delayTimeBeats: number;
  delayFeedback: number;
  delayMix: number;
  reverbEnabled: boolean;
  reverbRoomSize: number;
  reverbDamping: number;
  reverbMix: number;
}

export interface MasterBusParams {
  volumeDb: number;
  eqEnabled: boolean;
  eqLowDb: number;
  eqMidDb: number;
  eqHighDb: number;
  glueCompEnabled: boolean;
  glueThresholdDb: number;
  glueRatio: number;
  stereoWidth: number;
  limiterEnabled: boolean;
  limiterCeilingDb: number;
}

export interface ReturnBusParams {
  reverbRoomSize: number;
  reverbDamping: number;
  reverbReturnDb: number;
  delayTimeBeats: number;
  delayFeedback: number;
  delayReturnDb: number;
}

export interface PluginSlot {
  id: string;
  pluginId: string;
  name: string;
  manufacturer: string;
  format: string;
  isInstrument: boolean;
  bypassed: boolean;
  hasEditor: boolean;
  loaded: boolean;
}

export interface Track {
  id: string;
  name: string;
  type: TrackType;
  color: string;
  volumeDb: number;
  pan: number; // -1..1
  sendReverb?: number; // 0..1 Send A
  sendDelay?: number;  // 0..1 Send B
  routeToBusId?: string;
  muted: boolean;
  solo: boolean;
  armed: boolean;
  inputChannel: number;
  inputStereo: boolean;
  inputMonitor: boolean;
  outputBus: number;
  instrumentType: InstrumentType;
  synthParams: SynthParams;
  epianoParams?: ElectricPianoParams;
  samplerParams?: SamplerParams;
  chordTrigger?: ChordTriggerParams;
  arp?: ArpeggiatorParams;
  modulation?: ModulationParams;
  drumPads?: DrumPadConfig[];
  fx: ChannelStripParams;
  plugins: PluginSlot[];
  clips: Clip[];
  sessionSlots: SessionClipSlot[];
  automation?: AutomationLane[];
  playbackSource: 'arrangement' | 'session';
  activeSessionScene?: number;
}

export interface ProjectState {
  name: string;
  bpm: number;
  tempoAutomationEnabled?: boolean;
  tempoPoints?: TempoPoint[];
  timeSigNum: number;
  timeSigDen: number;
  loopEnabled: boolean;
  loopStartBeat: number;
  loopEndBeat: number;
  metronomeEnabled: boolean;
  masterVolumeDb: number;
  masterBus?: MasterBusParams;
  returnBus?: ReturnBusParams;
  sceneNames?: string[];
  markers?: ArrangementMarker[];
  tracks: Track[];
}

export interface AvailablePlugin {
  pluginId: string;
  name: string;
  manufacturer: string;
  category: string;
  format: string;
  fileOrIdentifier: string;
  isInstrument: boolean;
}

export interface TelemetryFrame {
  isPlaying: boolean;
  isRecording: boolean;
  playheadBeat: number;
  currentBpm?: number;
  recordStartBeat?: number;
  cpuLoad: number;
  sampleRate: number;
  bufferSize: number;
  deviceName: string;
  deviceType?: string;
  numActiveInputs?: number;
  numActiveOutputs?: number;
  activeRecorderCount?: number;
  connectedMidiInputs?: number;
  masterPeakL: number;
  masterPeakR: number;
  momentaryLufs?: number;
  limiterGrDb?: number;
  spectrumBands?: number[];
  trackSpectrumBands?: number[];
  inputPeaks?: number[];
  trackPeaks: Record<string, { l: number; r: number }>;
}

export interface AudioDeviceInfo {
  currentDevice: string;
  currentType: string;
  currentInputDevice?: string;
  currentOutputDevice?: string;
  sampleRate: number;
  bufferSize: number;
  numActiveInputs?: number;
  numActiveOutputs?: number;
  hasControlPanel?: boolean;
  availableTypes?: string[];
  availableDevices: string[];
  availableInputDevices?: string[];
  availableOutputDevices?: string[];
  availableSampleRates?: number[];
  availableBufferSizes?: number[];
  inputChannelNames?: string[];
  outputChannelNames?: string[];
}

export const TRACK_COLORS = [
  '#38bdf8', // sky
  '#fb7185', // rose
  '#a78bfa', // violet
  '#34d399', // emerald
  '#fbbf24', // amber
  '#f97316', // orange
  '#2dd4bf', // teal
  '#e879f9', // fuchsia
];

export const DRUM_PAD_NAMES: Record<number, string> = {
  36: 'Kick',
  37: 'Rim',
  38: 'Snare',
  39: 'Clap',
  40: 'E-Snare',
  41: 'Low Tom',
  42: 'CH Hat',
  43: 'Mid Tom',
  44: 'Pedal Hat',
  45: 'Hi Tom',
  46: 'OH Hat',
  49: 'Crash',
  51: 'Ride',
};

export function createDefaultSynthParams(): SynthParams {
  return {
    waveform: 'saw',
    cutoffHz: 3200,
    resonance: 0.25,
    attackSec: 0.012,
    decaySec: 0.18,
    sustain: 0.65,
    releaseSec: 0.25,
    detuneCents: 6,
    gainDb: -4,
  };
}

export function createDefaultElectricPianoParams(): ElectricPianoParams {
  return {
    preset: 'rhodes',
    brightness: 0.55,
    tineAmount: 0.45,
    tremoloDepth: 0.28,
    tremoloRateHz: 4.2,
    releaseSec: 0.35,
    gainDb: -2,
  };
}

export function createDefaultArpParams(): ArpeggiatorParams {
  return {
    enabled: false,
    mode: 'up',
    rateBeats: 0.25,
    octaves: 1,
    gate: 0.72,
  };
}

export function createDefaultChordTrigger(): ChordTriggerParams {
  return {
    enabled: false,
    preset: 'diatonic_triad',
    scaleRoot: 0,
    scaleMode: 'major',
    inversion: 0,
  };
}

export function createDefaultModulation(): ModulationParams {
  return {
    lfoEnabled: false,
    lfoWaveform: 'sine',
    lfoRateBeats: 1.0,
    lfoDepth: 0.45,
    lfoTarget: 'cutoff',
    macrosEnabled: false,
    macroTone: 0.5,
    macroSpace: 0.0,
    macroPunch: 0.0,
    macroMotion: 0.0,
  };
}

export function createDefaultPitchCorrection(): PitchCorrectionParams {
  return {
    enabled: false,
    keyRoot: 0,
    scale: 'major',
    retuneSpeedMs: 25,
    amount: 1.0,
    mix: 1.0,
  };
}

export function createDefaultCreativeFx(): CreativeFxParams {
  return {
    gateEnabled: false,
    gateThresholdDb: -40,
    gateReleaseMs: 80,
    deEsserEnabled: false,
    deEsserFreqHz: 6500,
    deEsserThresholdDb: -18,
    deEsserAmount: 0.65,
    satEnabled: false,
    satDrive: 0.35,
    satMix: 0.65,
    chorusEnabled: false,
    chorusRateHz: 0.85,
    chorusDepthMs: 4.5,
    chorusMix: 0.4,
  };
}

export function createDefaultParametricEq(): ParametricEqParams {
  return {
    enabled: true,
    bands: [
      { type: 0, enabled: false, freqHz: 80, gainDb: 0, q: 0.707 },
      { type: 1, enabled: true, freqHz: 120, gainDb: 0, q: 0.707 },
      { type: 2, enabled: true, freqHz: 650, gainDb: 0, q: 1.1 },
      { type: 2, enabled: true, freqHz: 2400, gainDb: 0, q: 1.1 },
      { type: 3, enabled: true, freqHz: 6500, gainDb: 0, q: 0.707 },
    ],
  };
}

export function createDefaultSamplerParams(): SamplerParams {
  return {
    samplePath: '',
    sampleName: '',
    rootPitch: 60,
    startNorm: 0,
    endNorm: 1,
    cutoffHz: 12000,
    resonance: 0.12,
    attackSec: 0.008,
    decaySec: 0.25,
    sustain: 0.85,
    releaseSec: 0.3,
    gainDb: 0,
    loopSample: false,
  };
}

export function createDefaultChannelStrip(): ChannelStripParams {
  return {
    creative: createDefaultCreativeFx(),
    pitchCorrection: createDefaultPitchCorrection(),
    eqEnabled: true,
    eqLowDb: 0,
    eqMidDb: 0,
    eqHighDb: 0,
    paramEq: createDefaultParametricEq(),
    compEnabled: false,
    compThresholdDb: -16,
    compRatio: 3.5,
    compSidechainTrackId: '',
    delayEnabled: false,
    delayTimeBeats: 0.5,
    delayFeedback: 0.35,
    delayMix: 0.22,
    reverbEnabled: false,
    reverbRoomSize: 0.55,
    reverbDamping: 0.45,
    reverbMix: 0.2,
  };
}

export function createDefaultMasterBus(): MasterBusParams {
  return {
    volumeDb: -1.5,
    eqEnabled: false,
    eqLowDb: 0,
    eqMidDb: 0,
    eqHighDb: 0,
    glueCompEnabled: false,
    glueThresholdDb: -12,
    glueRatio: 2.5,
    stereoWidth: 1.0,
    limiterEnabled: true,
    limiterCeilingDb: -0.8,
  };
}

export function createDefaultReturnBus(): ReturnBusParams {
  return {
    reverbRoomSize: 0.72,
    reverbDamping: 0.38,
    reverbReturnDb: -3.0,
    delayTimeBeats: 0.75,
    delayFeedback: 0.38,
    delayReturnDb: -4.0,
  };
}
