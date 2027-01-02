import React, { useEffect, useState } from 'react';
import {
  X,
  RefreshCw,
  Sliders,
  Radio,
  ExternalLink,
  Layers,
  CheckCircle2,
  Headphones,
  Activity,
  ChevronDown,
  ChevronUp,
} from 'lucide-react';
import { AudioDeviceInfo, TelemetryFrame } from '../types/daw';

export type LiveMixerTemplateId = 'stereo_2ch' | 'band_8ch' | 'band_16ch' | 'console_32ch';

interface AudioSettingsModalProps {
  audioDevice: AudioDeviceInfo | null;
  telemetry: TelemetryFrame;
  onClose: () => void;
  onRescan: () => Promise<void>;
  onConfigure: (cfg: {
    deviceType: string;
    inputDevice: string;
    outputDevice: string;
    sampleRate: number;
    bufferSize: number;
  }) => Promise<void>;
  onOpenAsioPanel: () => Promise<void>;
  onApplyTemplate: (templateId: LiveMixerTemplateId) => void;
  onArmAllAudio: (arm: boolean) => void;
}

type IoTab = 'device' | 'monitor' | 'live';

export const AudioSettingsModal: React.FC<AudioSettingsModalProps> = ({
  audioDevice,
  telemetry,
  onClose,
  onRescan,
  onConfigure,
  onOpenAsioPanel,
  onApplyTemplate,
  onArmAllAudio,
}) => {
  const [activeTab, setActiveTab] = useState<IoTab>('device');
  const [deviceType, setDeviceType] = useState(audioDevice?.currentType || 'Windows Audio');
  const [inputDevice, setInputDevice] = useState(audioDevice?.currentInputDevice || '');
  const [outputDevice, setOutputDevice] = useState(audioDevice?.currentOutputDevice || '');
  const [sampleRate, setSampleRate] = useState(audioDevice?.sampleRate || 48000);
  const [bufferSize, setBufferSize] = useState(audioDevice?.bufferSize || 512);
  const [showAdvanced, setShowAdvanced] = useState(false);
  const [applying, setApplying] = useState(false);
  const [rescanning, setRescanning] = useState(false);
  const [pendingTemplate, setPendingTemplate] = useState<LiveMixerTemplateId | null>(null);

  useEffect(() => {
    if (!audioDevice) return;
    setDeviceType(audioDevice.currentType || 'Windows Audio');
    setInputDevice(audioDevice.currentInputDevice || audioDevice.availableInputDevices?.[0] || '');
    setOutputDevice(audioDevice.currentOutputDevice || audioDevice.availableOutputDevices?.[0] || '');
    setSampleRate(audioDevice.sampleRate || 48000);
    setBufferSize(audioDevice.bufferSize || 512);
  }, [audioDevice]);

  const isAsio = deviceType.toLowerCase() === 'asio';
  const latencyNum = (bufferSize / Math.max(8000, sampleRate)) * 1000;
  const latencyLabel =
    latencyNum <= 6 ? 'Ultra-Cepat' : latencyNum <= 14 ? 'Responsif' : 'Stabil';

  const availableTypes = audioDevice?.availableTypes || ['Windows Audio', 'ASIO', 'DirectSound'];
  const standardDriverType =
    availableTypes.find((t) => t.toLowerCase().includes('windows audio')) ||
    availableTypes.find((t) => t.toLowerCase() !== 'asio') ||
    'Windows Audio';
  const hasAsioType = availableTypes.some((t) => t.toLowerCase() === 'asio');

  const handleApply = async (overrideType?: string, overrideBuffer?: number) => {
    setApplying(true);
    await onConfigure({
      deviceType: overrideType ?? deviceType,
      inputDevice,
      outputDevice,
      sampleRate,
      bufferSize: overrideBuffer ?? bufferSize,
    });
    setApplying(false);
  };

  const handleSwitchMode = async (mode: 'standard' | 'asio') => {
    const nextType = mode === 'asio' ? 'ASIO' : standardDriverType;
    setDeviceType(nextType);
    await handleApply(nextType);
  };

  const handleRescan = async () => {
    setRescanning(true);
    await onRescan();
    setRescanning(false);
  };

  const pickClosestBuffer = (target: number) => {
    const list = audioDevice?.availableBufferSizes?.length
      ? audioDevice.availableBufferSizes
      : [64, 128, 256, 512, 1024];
    let best = list[0];
    let bestDist = Math.abs(best - target);
    for (const v of list) {
      const d = Math.abs(v - target);
      if (d < bestDist) {
        best = v;
        bestDist = d;
      }
    }
    setBufferSize(best);
  };

  const inputPeaks = telemetry.inputPeaks || [];
  const inputNames = audioDevice?.inputChannelNames || [];
  const visibleChannels = Math.max(inputPeaks.length, inputNames.length, audioDevice?.numActiveInputs || 0);

  return (
    <div className="modal-backdrop" onClick={onClose}>
      <div
        className="tutorial-modal"
        style={{ width: 'min(780px, 94vw)' }}
        onClick={(e) => e.stopPropagation()}
      >
        {/* Modal Header */}
        <div className="tutorial-header">
          <div style={{ display: 'flex', alignItems: 'center', gap: 9 }}>
            <Radio size={16} color="#6ee7b7" />
            <div>
              <div style={{ fontSize: 14, fontWeight: 700, letterSpacing: 0.2 }}>
                Audio &amp; Mixer I/O
              </div>
              <div style={{ fontSize: 10.5, color: 'var(--text-muted)' }}>
                Atur speaker, headphone, audio interface, atau koneksi USB digital mixer
              </div>
            </div>
          </div>
          <div style={{ display: 'flex', gap: 6 }}>
            <button className="studio-btn subtle" onClick={handleRescan} disabled={rescanning}>
              <RefreshCw size={12} className={rescanning ? 'spin' : ''} />
              {rescanning ? 'Memindai...' : 'Scan Perangkat'}
            </button>
            <button className="studio-btn subtle icon-only" onClick={onClose}>
              <X size={14} />
            </button>
          </div>
        </div>

        {/* Clean Live Connection Status Strip */}
        <div
          style={{
            padding: '8px 16px',
            background: '#0b1019',
            borderBottom: '1px solid var(--border-subtle)',
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'space-between',
            flexWrap: 'wrap',
            gap: 8,
            fontSize: 11,
          }}
        >
          <div style={{ display: 'flex', alignItems: 'center', gap: 8 }}>
            <span className="status-dot" />
            <span style={{ color: 'var(--text-muted)' }}>Aktif:</span>
            <strong style={{ color: 'var(--text-primary)' }}>
              {audioDevice?.currentDevice || 'Default Audio'}
            </strong>
            <span className="io-pill">{audioDevice?.currentType || 'Audio'}</span>
          </div>
          <div
            style={{
              display: 'flex',
              alignItems: 'center',
              gap: 10,
              fontFamily: 'var(--font-mono)',
              fontSize: 10.5,
              color: 'var(--text-secondary)',
            }}
          >
            <span>
              {audioDevice?.numActiveInputs ?? 0} IN / {audioDevice?.numActiveOutputs ?? 0} OUT
            </span>
            <span>·</span>
            <span>{(sampleRate / 1000).toFixed(1)} kHz</span>
            <span>·</span>
            <span style={{ color: '#6ee7b7' }}>
              ~{latencyNum.toFixed(1)} ms ({latencyLabel})
            </span>
          </div>
        </div>

        {/* 3 Focused Tabs (Zero Clutter!) */}
        <div className="tutorial-tabs">
          <button
            className={`tut-tab ${activeTab === 'device' ? 'active' : ''}`}
            onClick={() => setActiveTab('device')}
          >
            <Headphones size={13} /> 1. Perangkat Audio
          </button>
          <button
            className={`tut-tab ${activeTab === 'monitor' ? 'active' : ''}`}
            onClick={() => setActiveTab('monitor')}
          >
            <Activity size={13} /> 2. Cek Sinyal Masuk ({visibleChannels} Ch)
          </button>
          <button
            className={`tut-tab ${activeTab === 'live' ? 'active' : ''}`}
            onClick={() => setActiveTab('live')}
          >
            <Layers size={13} /> 3. Template Live Band
          </button>
        </div>

        <div className="tutorial-body" style={{ display: 'flex', flexDirection: 'column', gap: 14 }}>
          {/* TAB 1: SIMPLE AUDIO SETUP */}
          {activeTab === 'device' && (
            <>
              {/* Step 1: Two Clear Mode Cards */}
              <div>
                <div style={{ fontSize: 11.5, fontWeight: 700, color: 'var(--text-secondary)', marginBottom: 7 }}>
                  Langkah 1 — Pilih cara kamu memakai Sonar sekarang:
                </div>
                <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 10 }}>
                  <button
                    className="template-card-btn"
                    style={{
                      borderColor: !isAsio ? 'var(--accent-blue)' : undefined,
                      background: !isAsio ? 'rgba(125,211,252,0.09)' : undefined,
                    }}
                    onClick={() => handleSwitchMode('standard')}
                  >
                    <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', width: '100%' }}>
                      <strong>Laptop &amp; Headphone ({standardDriverType})</strong>
                      {!isAsio && <span className="status-badge-ok">AKTIF</span>}
                    </div>
                    <span>
                      Paling simpel untuk bikin lagu &amp; mixing pakai speaker/headphone laptop atau mic USB standar.
                    </span>
                  </button>

                  <button
                    className="template-card-btn"
                    style={{
                      borderColor: isAsio ? 'var(--accent-meadow)' : undefined,
                      background: isAsio ? 'rgba(110,231,183,0.09)' : undefined,
                      opacity: hasAsioType ? 1 : 0.65,
                    }}
                    onClick={() => handleSwitchMode('asio')}
                  >
                    <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', width: '100%' }}>
                      <strong style={{ color: '#6ee7b7' }}>Audio Interface / Digital Mixer (ASIO)</strong>
                      {isAsio && <span className="status-badge-ok">AKTIF</span>}
                    </div>
                    <span>
                      Wajib saat colok Mixer Digital (SQ-5, X32, M32, TF) atau Soundcard (Focusrite, Audient) 2–64 ch.
                    </span>
                  </button>
                </div>
              </div>

              {/* Step 2: Clean Device Selectors */}
              <div className="tut-card" style={{ display: 'flex', flexDirection: 'column', gap: 10 }}>
                <div style={{ fontSize: 11.5, fontWeight: 700, color: 'var(--text-secondary)' }}>
                  Langkah 2 — Pilih Perangkat Suara
                </div>

                {isAsio ? (
                  <label className="io-field">
                    <span>Driver Mixer / Audio Interface ASIO</span>
                    <select
                      className="studio-select"
                      value={outputDevice}
                      onChange={(e) => {
                        setOutputDevice(e.target.value);
                        setInputDevice(e.target.value);
                      }}
                    >
                      {(audioDevice?.availableOutputDevices?.length
                        ? audioDevice.availableOutputDevices
                        : ['Belum ada driver ASIO terpasang di Windows']).map((d) => (
                        <option key={d} value={d}>
                          {d}
                        </option>
                      ))}
                    </select>
                  </label>
                ) : (
                  <div className="io-form-grid">
                    <label className="io-field">
                      <span>Output (Speaker / Headphone)</span>
                      <select
                        className="studio-select"
                        value={outputDevice}
                        onChange={(e) => setOutputDevice(e.target.value)}
                      >
                        {(audioDevice?.availableOutputDevices || []).map((d) => (
                          <option key={d} value={d}>
                            {d}
                          </option>
                        ))}
                      </select>
                    </label>
                    <label className="io-field">
                      <span>Input (Mikrofon / Line In)</span>
                      <select
                        className="studio-select"
                        value={inputDevice}
                        onChange={(e) => setInputDevice(e.target.value)}
                      >
                        {(audioDevice?.availableInputDevices || []).map((d) => (
                          <option key={d} value={d}>
                            {d}
                          </option>
                        ))}
                      </select>
                    </label>
                  </div>
                )}

                {/* Human-friendly Latency Presets */}
                <div style={{ display: 'flex', flexDirection: 'column', gap: 5, marginTop: 2 }}>
                  <span style={{ fontSize: 10.5, color: 'var(--text-secondary)' }}>
                    Mode Kinerja &amp; Delay (Buffer Size: <strong>{bufferSize} samples</strong> · ~{latencyNum.toFixed(1)} ms)
                  </span>
                  <div style={{ display: 'grid', gridTemplateColumns: 'repeat(3, 1fr)', gap: 6 }}>
                    <button
                      className={`studio-btn ${bufferSize <= 192 ? 'active' : 'subtle'}`}
                      onClick={() => pickClosestBuffer(128)}
                      title="Delay super kecil saat main keyboard / rekam vokal langsung"
                    >
                      Responsif (Live)
                    </button>
                    <button
                      className={`studio-btn ${bufferSize > 192 && bufferSize <= 512 ? 'active' : 'subtle'}`}
                      onClick={() => pickClosestBuffer(480)}
                      title="Paling cocok untuk produksi & mixing sehari-hari"
                    >
                      Seimbang (Studio)
                    </button>
                    <button
                      className={`studio-btn ${bufferSize > 512 ? 'active' : 'subtle'}`}
                      onClick={() => pickClosestBuffer(1024)}
                      title="Paling aman & anti putus-putus saat rekam banyak channel"
                    >
                      Stabil (32-Ch Rec)
                    </button>
                  </div>
                </div>

                {/* Collapsible Advanced Section */}
                <div>
                  <button
                    className="studio-btn subtle"
                    style={{ height: 22, fontSize: 10.5, padding: '0 8px' }}
                    onClick={() => setShowAdvanced((s) => !s)}
                  >
                    <Sliders size={11} />
                    Pengaturan Lanjutan (Sample Rate / Buffer Manual)
                    {showAdvanced ? <ChevronUp size={11} /> : <ChevronDown size={11} />}
                  </button>

                  {showAdvanced && (
                    <div className="io-form-grid" style={{ marginTop: 8 }}>
                      <label className="io-field">
                        <span>Driver API</span>
                        <select
                          className="studio-select"
                          value={deviceType}
                          onChange={(e) => {
                            setDeviceType(e.target.value);
                            handleApply(e.target.value);
                          }}
                        >
                          {availableTypes.map((t) => (
                            <option key={t} value={t}>
                              {t}
                            </option>
                          ))}
                        </select>
                      </label>
                      <label className="io-field">
                        <span>Sample Rate (Default: 48 kHz)</span>
                        <select
                          className="studio-select"
                          value={sampleRate}
                          onChange={(e) => setSampleRate(Number(e.target.value))}
                        >
                          {(audioDevice?.availableSampleRates?.length
                            ? audioDevice.availableSampleRates
                            : [44100, 48000, 88200, 96000]).map((sr) => (
                            <option key={sr} value={sr}>
                              {(sr / 1000).toFixed(1)} kHz
                            </option>
                          ))}
                        </select>
                      </label>
                      <label className="io-field">
                        <span>Buffer Size Manual</span>
                        <select
                          className="studio-select"
                          value={bufferSize}
                          onChange={(e) => setBufferSize(Number(e.target.value))}
                        >
                          {(audioDevice?.availableBufferSizes?.length
                            ? audioDevice.availableBufferSizes
                            : [64, 128, 256, 512, 1024]).map((bs) => (
                            <option key={bs} value={bs}>
                              {bs} samples
                            </option>
                          ))}
                        </select>
                      </label>
                    </div>
                  )}
                </div>

                {/* Action Row */}
                <div style={{ display: 'flex', gap: 8, marginTop: 4, alignItems: 'center' }}>
                  <button className="studio-btn export-primary" onClick={() => handleApply()} disabled={applying}>
                    <CheckCircle2 size={13} />
                    {applying ? 'Menerapkan...' : 'Simpan & Terapkan'}
                  </button>
                  {audioDevice?.hasControlPanel && (
                    <button className="studio-btn subtle" onClick={onOpenAsioPanel}>
                      <ExternalLink size={12} /> Buka Panel ASIO Mixer
                    </button>
                  )}
                </div>
              </div>
            </>
          )}

          {/* TAB 2: LIVE INPUT SIGNAL CHECK */}
          {activeTab === 'monitor' && (
            <div className="tut-card" style={{ display: 'flex', flexDirection: 'column', gap: 10 }}>
              <div className="helper-hint-box">
                <strong>Cara cek sinyal:</strong> Coba bicara di mikrofon atau kirim suara dari mixer/gitar.
                Kalau batang meteran hijau di bawah ikut naik, artinya audio sudah berhasil masuk ke Sonar!
              </div>

              {visibleChannels === 0 ? (
                <div style={{ padding: '18px 8px', textAlign: 'center', color: 'var(--text-muted)', fontSize: 12 }}>
                  Belum ada channel input aktif. Kembali ke tab <strong>1. Perangkat Audio</strong> lalu pilih perangkat Input atau driver ASIO Anda.
                </div>
              ) : (
                <div className="input-matrix-grid">
                  {Array.from({ length: Math.min(visibleChannels, 32) }).map((_, ch) => {
                    const pk = inputPeaks[ch] || 0;
                    const pct = Math.min(100, Math.round(Math.pow(pk, 0.55) * 100));
                    const label = inputNames[ch] || `Input ${ch + 1}`;
                    return (
                      <div key={ch} className="input-ch-cell" title={label}>
                        <div className="input-ch-meter" style={{ height: 64 }}>
                          <div className="input-ch-fill" style={{ height: `${pct}%` }} />
                        </div>
                        <span className="input-ch-num">{ch + 1}</span>
                      </div>
                    );
                  })}
                </div>
              )}
            </div>
          )}

          {/* TAB 3: LIVE MULTITRACK TEMPLATES & MIXER GUIDE */}
          {activeTab === 'live' && (
            <>
              <div className="tut-card">
                <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: 8 }}>
                  <h4 style={{ margin: 0 }}>Template Multitrack 1-Klik (Auto-Patch Input)</h4>
                  <div style={{ display: 'flex', gap: 6 }}>
                    <button
                      className="studio-btn subtle"
                      style={{ height: 24, fontSize: 10.5, borderColor: 'rgba(239,68,68,0.55)', color: '#fca5a5' }}
                      onClick={() => onArmAllAudio(true)}
                    >
                      Arm All Audio (R)
                    </button>
                    <button
                      className="studio-btn subtle"
                      style={{ height: 24, fontSize: 10.5 }}
                      onClick={() => onArmAllAudio(false)}
                    >
                      Disarm All
                    </button>
                  </div>
                </div>

                {pendingTemplate && (
                  <div
                    className="helper-hint-box"
                    style={{
                      borderColor: 'rgba(245,158,11,0.55)',
                      background: 'rgba(245,158,11,0.1)',
                      marginBottom: 8,
                      display: 'flex',
                      alignItems: 'center',
                      justifyContent: 'space-between',
                      gap: 10,
                    }}
                  >
                    <span style={{ color: '#fde68a' }}>
                      Template live akan mengganti daftar track saat ini (bisa di-Undo dengan <code>Ctrl+Z</code>). Lanjutkan?
                    </span>
                    <div style={{ display: 'flex', gap: 6, flexShrink: 0 }}>
                      <button
                        className="studio-btn export-primary"
                        style={{ height: 24, fontSize: 10.5 }}
                        onClick={() => {
                          const tid = pendingTemplate;
                          setPendingTemplate(null);
                          onApplyTemplate(tid);
                        }}
                      >
                        Ya, Terapkan
                      </button>
                      <button
                        className="studio-btn subtle"
                        style={{ height: 24, fontSize: 10.5 }}
                        onClick={() => setPendingTemplate(null)}
                      >
                        Batal
                      </button>
                    </div>
                  </div>
                )}

                <div className="tut-grid" style={{ marginTop: 6 }}>
                  <button className="template-card-btn" onClick={() => setPendingTemplate('stereo_2ch')}>
                    <strong>2-Ch Audio Interface</strong>
                    <span>Vokal + Gitar / Focusrite / Audient (In 1–2)</span>
                  </button>
                  <button className="template-card-btn" onClick={() => setPendingTemplate('band_8ch')}>
                    <strong>8-Ch Band Kecil</strong>
                    <span>Drum, Bass, Gitar, Keys, 2 Vokal (In 1–8)</span>
                  </button>
                  <button className="template-card-btn" onClick={() => setPendingTemplate('band_16ch')}>
                    <strong>16-Ch Band / Worship</strong>
                    <span>Full Drum, Bass, Gitar, Keys L/R, Vokal (In 1–16)</span>
                  </button>
                  <button className="template-card-btn" onClick={() => setPendingTemplate('console_32ch')}>
                    <strong>32-Ch Digital Console</strong>
                    <span>Allen &amp; Heath SQ-5 / X32 / M32 / Yamaha TF (In 1–32)</span>
                  </button>
                </div>
              </div>

              <div className="tut-grid" style={{ marginTop: 0 }}>
                <div className="tut-card">
                  <h4>Allen &amp; Heath (SQ-5/6/7, Qu, CQ)</h4>
                  <p style={{ fontSize: 11.5 }}>
                    Pasang <em>SQ/Qu ASIO Driver</em> → colok kabel USB-B → di mixer buka{' '}
                    <code>I/O → Tie Lines → USB</code> (kirim Preamp 1–32 ke USB) → pilih mode <strong>ASIO</strong> di Tab 1.
                  </p>
                </div>
                <div className="tut-card">
                  <h4>Behringer / Midas (X32, M32, Wing, XR18)</h4>
                  <p style={{ fontSize: 11.5 }}>
                    Pasang <em>X-USB / Wing ASIO Driver</em> → di mixer buka{' '}
                    <code>Routing → Card Out</code> → arahkan <code>Local/AES50 1–32</code> ke Card Out (48 kHz).
                  </p>
                </div>
                <div className="tut-card">
                  <h4>Yamaha (TF, DM3, QL) &amp; Soundcraft</h4>
                  <p style={{ fontSize: 11.5 }}>
                    Pasang <em>Yamaha Steinberg USB Driver</em> / <em>Soundcraft ASIO</em> → pilih driver di Tab 1 → seluruh input otomatis aktif.
                  </p>
                </div>
              </div>
            </>
          )}
        </div>
      </div>
    </div>
  );
};
