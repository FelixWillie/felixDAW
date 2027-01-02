import {
  AudioDeviceInfo,
  AvailablePlugin,
  ProjectState,
  TelemetryFrame,
  createDefaultChannelStrip,
  createDefaultSynthParams,
} from '../types/daw';

interface JuceBackend {
  emitEvent: (eventId: string, payload: unknown) => void;
  addEventListener: (eventId: string, fn: (payload: unknown) => void) => number;
  removeEventListener: (token: number) => void;
}

declare global {
  interface Window {
    __JUCE__?: {
      backend: JuceBackend;
      initialisationData?: {
        __juce__functions?: string[];
      };
    };
  }
}

class JuceBridgeClient {
  private promiseId = 1;
  private pending = new Map<number, (result: unknown) => void>();
  private initialised = false;

  public isNative(): boolean {
    return typeof window !== 'undefined' && Boolean(window.__JUCE__?.backend);
  }

  private ensureInit() {
    if (this.initialised || !this.isNative()) return;
    this.initialised = true;
    window.__JUCE__!.backend.addEventListener('__juce__complete', (payload: unknown) => {
      const ev = payload as { promiseId: number; result: unknown };
      const resolver = this.pending.get(ev.promiseId);
      if (resolver) {
        this.pending.delete(ev.promiseId);
        resolver(ev.result);
      }
    });
  }

  public invoke<T = unknown>(name: string, ...args: unknown[]): Promise<T> {
    if (!this.isNative()) {
      return Promise.resolve({ ok: false, error: 'Browser preview mode' } as T);
    }
    this.ensureInit();
    const id = this.promiseId++;
    return new Promise<T>((resolve) => {
      this.pending.set(id, (res) => resolve(res as T));
      window.__JUCE__!.backend.emitEvent('__juce__invoke', {
        name,
        params: args,
        resultId: id,
      });
    });
  }

  public onTelemetry(callback: (frame: TelemetryFrame) => void): () => void {
    if (!this.isNative()) {
      return () => {};
    }
    this.ensureInit();
    const token = window.__JUCE__!.backend.addEventListener('telemetry', (payload) => {
      callback(payload as TelemetryFrame);
    });
    return () => {
      window.__JUCE__?.backend.removeEventListener(token);
    };
  }

  public onProjectUpdated(callback: (project: ProjectState) => void): () => void {
    if (!this.isNative()) {
      return () => {};
    }
    this.ensureInit();
    const token = window.__JUCE__!.backend.addEventListener('projectUpdated', (payload) => {
      callback(payload as ProjectState);
    });
    return () => {
      window.__JUCE__?.backend.removeEventListener(token);
    };
  }

  public async getInitialState(): Promise<{
    project: ProjectState;
    plugins: AvailablePlugin[];
    audioDevice: AudioDeviceInfo;
    hasAutoBackup?: boolean;
  }> {
    if (!this.isNative()) {
      return {
        project: createFallbackProject(),
        plugins: [],
        audioDevice: {
          currentDevice: 'Browser Preview (Launch Sonar.exe for Real-Time Audio)',
          currentType: 'Preview',
          sampleRate: 48000,
          bufferSize: 512,
          availableDevices: [],
        },
        hasAutoBackup: false,
      };
    }
    return this.invoke('getInitialState');
  }

  public recoverAutoBackup() {
    return this.invoke<{ ok: boolean; project?: ProjectState; error?: string }>('recoverAutoBackup');
  }

  public syncProjectState(project: ProjectState) {
    return this.invoke<{ ok: boolean }>('syncProjectState', project);
  }

  public transportCommand(cmd: Record<string, unknown>) {
    return this.invoke<{
      ok: boolean;
      recording?: boolean;
      armedCount?: number;
      clipsAdded?: boolean;
      project?: ProjectState;
      error?: string;
    }>('transportCommand', cmd);
  }

  public auditionNote(trackId: string, pitch: number, velocity: number, isNoteOn: boolean) {
    return this.invoke<{ ok: boolean }>('auditionNote', trackId, pitch, velocity, isNoteOn);
  }

  public auditionCC(trackId: string, ccNumber: number, ccValue: number) {
    return this.invoke<{ ok: boolean }>('auditionCC', trackId, ccNumber, ccValue);
  }

  public scanVst3Plugins() {
    return this.invoke<{ ok: boolean; plugins: AvailablePlugin[] }>('scanVst3Plugins');
  }

  public loadVst3Plugin(trackId: string, pluginId: string, autoOpenUi = true) {
    return this.invoke<{
      ok: boolean;
      slotId?: string;
      pluginName?: string;
      isInstrument?: boolean;
      uiOpened?: boolean;
      project?: ProjectState;
      error?: string;
    }>('loadVst3Plugin', trackId, pluginId, autoOpenUi);
  }

  public removeVst3Plugin(trackId: string, slotId: string) {
    return this.invoke<{ ok: boolean; project?: ProjectState }>(
      'removeVst3Plugin',
      trackId,
      slotId,
    );
  }

  public openVst3Editor(slotId: string, title: string) {
    return this.invoke<{ ok: boolean; error?: string }>('openVst3Editor', slotId, title);
  }

  public importAudioDialog(trackId: string, startBeat: number) {
    return this.invoke<{ ok: boolean; project?: ProjectState; error?: string }>(
      'importAudioDialog',
      trackId,
      startBeat,
    );
  }

  public saveProjectDialog() {
    return this.invoke<{ ok: boolean; path?: string; error?: string }>('saveProjectDialog');
  }

  public loadProjectDialog() {
    return this.invoke<{ ok: boolean; project?: ProjectState; error?: string }>('loadProjectDialog');
  }

  public exportWavDialog() {
    return this.invoke<{ ok: boolean; path?: string; error?: string }>('exportWavDialog');
  }

  public getAudioDeviceInfo() {
    return this.invoke<{ ok: boolean; audioDevice?: AudioDeviceInfo }>('getAudioDeviceInfo');
  }

  public rescanAudioDevices() {
    return this.invoke<{ ok: boolean; audioDevice?: AudioDeviceInfo }>('rescanAudioDevices');
  }

  public configureAudioDevice(config: {
    deviceType: string;
    inputDevice: string;
    outputDevice: string;
    sampleRate: number;
    bufferSize: number;
  }) {
    return this.invoke<{ ok: boolean; audioDevice?: AudioDeviceInfo; error?: string }>(
      'configureAudioDevice',
      config,
    );
  }

  public openAsioControlPanel() {
    return this.invoke<{ ok: boolean; error?: string }>('openAsioControlPanel');
  }

  public sessionCommand(cmd: Record<string, unknown>) {
    return this.invoke<{ ok: boolean; project?: ProjectState; error?: string }>(
      'sessionCommand',
      cmd,
    );
  }

  public loadDrumPadSampleDialog(trackId: string, pitch: number) {
    return this.invoke<{ ok: boolean; project?: ProjectState; error?: string }>(
      'loadDrumPadSampleDialog',
      trackId,
      pitch,
    );
  }

  public clearDrumPadSample(trackId: string, pitch: number) {
    return this.invoke<{ ok: boolean; project?: ProjectState }>(
      'clearDrumPadSample',
      trackId,
      pitch,
    );
  }

  public setInspectedTrack(trackId: string) {
    return this.invoke<{ ok: boolean }>('setInspectedTrack', trackId);
  }

  public loadSamplerFileDialog(trackId: string) {
    return this.invoke<{ ok: boolean; project?: ProjectState; error?: string }>(
      'loadSamplerFileDialog',
      trackId,
    );
  }

  public importMidiDialog() {
    return this.invoke<{ ok: boolean; tracksImported?: number; project?: ProjectState; error?: string }>(
      'importMidiDialog',
    );
  }

  public exportMidiDialog() {
    return this.invoke<{ ok: boolean; path?: string; error?: string }>('exportMidiDialog');
  }

  public bounceTrackToAudio(trackId: string) {
    return this.invoke<{ ok: boolean; project?: ProjectState; error?: string }>(
      'bounceTrackToAudio',
      trackId,
    );
  }

  public sliceAudioClipToDrumRack(trackId: string, clipId: string) {
    return this.invoke<{ ok: boolean; sliceCount?: number; project?: ProjectState; error?: string }>(
      'sliceAudioClipToDrumRack',
      trackId,
      clipId,
    );
  }

  public exportStemsDialog() {
    return this.invoke<{ ok: boolean; filesWritten?: number; path?: string; error?: string }>(
      'exportStemsDialog',
    );
  }
}

function createFallbackProject(): ProjectState {
  return {
    name: 'Felix Preview Session',
    bpm: 122,
    timeSigNum: 4,
    timeSigDen: 4,
    loopEnabled: true,
    loopStartBeat: 0,
    loopEndBeat: 16,
    metronomeEnabled: false,
    masterVolumeDb: -1.5,
    tracks: [
      {
        id: 'trk_drums',
        name: '808 Drum Rack',
        type: 'drum',
        color: '#fb7185',
        volumeDb: -1.5,
        pan: 0,
        muted: false,
        solo: false,
        armed: false,
        inputChannel: 0,
        inputStereo: false,
        inputMonitor: false,
        outputBus: 0,
        instrumentType: 'drum_rack',
        synthParams: createDefaultSynthParams(),
        fx: createDefaultChannelStrip(),
        plugins: [],
        clips: [
          {
            id: 'clip_d1',
            kind: 'midi',
            name: 'Main Groove',
            startBeat: 0,
            lengthBeats: 16,
            notes: [
              { id: 'n1', pitch: 36, startBeat: 0, lengthBeats: 0.25, velocity: 118 },
              { id: 'n2', pitch: 38, startBeat: 1, lengthBeats: 0.25, velocity: 110 },
              { id: 'n3', pitch: 36, startBeat: 2, lengthBeats: 0.25, velocity: 118 },
              { id: 'n4', pitch: 38, startBeat: 3, lengthBeats: 0.25, velocity: 110 },
            ],
          },
        ],
        sessionSlots: [],
        playbackSource: 'arrangement',
      },
    ],
  };
}

export const juceBridge = new JuceBridgeClient();
