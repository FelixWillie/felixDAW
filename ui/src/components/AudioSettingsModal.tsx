import React, { useEffect, useState } from 'react';
import { X, RefreshCw, Sliders, Radio, ExternalLink, Layers, CheckCircle2 } from 'lucide-react';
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
  const [deviceType, setDeviceType] = useState(audioDevice?.currentType || 'Windows Audio');
  const [inputDevice, setInputDevice] = useState(audioDevice?.currentInputDevice || '');
  const [outputDevice, setOutputDevice] = useState(audioDevice?.currentOutputDevice || '');
  const [sampleRate, setSampleRate] = useState(audioDevice?.sampleRate || 48000);
  const [bufferSize, setBufferSize] = useState(audioDevice?.bufferSize || 512);
  const [applying, setApplying] = useState(false);
  const [rescanning, setRescanning] = useState(false);

  useEffect(() => {
    if (!audioDevice) return;
    setDeviceType(audioDevice.currentType || 'Windows Audio');
    setInputDevice(audioDevice.currentInputDevice || audioDevice.availableInputDevices?.[0] || '');
    setOutputDevice(audioDevice.currentOutputDevice || audioDevice.availableOutputDevices?.[0] || '');
    setSampleRate(audioDevice.sampleRate || 48000);
    setBufferSize(audioDevice.bufferSize || 512);
  }, [audioDevice]);

  const isAsio = deviceType.toLowerCase() === 'asio';
  const latencyMs = ((bufferSize / Math.max(8000, sampleRate)) * 1000).toFixed(1);

  const handleApply = async (overrideType?: string) => {
    setApplying(true);
    await onConfigure({
      deviceType: overrideType ?? deviceType,
      inputDevice,
      outputDevice,
      sampleRate,
      bufferSize,
    });
    setApplying(false);
  };

  const handleRescan = async () => {
    setRescanning(true);
    await onRescan();
    setRescanning(false);
  };

  const inputPeaks = telemetry.inputPeaks || [];
  const inputNames = audioDevice?.inputChannelNames || [];
  const visibleChannels = Math.max(inputPeaks.length, inputNames.length, audioDevice?.numActiveInputs || 0);

  return (
    <div className="modal-backdrop" onClick={onClose}>
      <div className="tutorial-modal" style={{ width: 'min(920px, 95vw)' }} onClick={(e) => e.stopPropagation()}>
        <div className="tutorial-header">
          <div style={{ display: 'flex', alignItems: 'center', gap: 8 }}>
            <Radio size={17} color="#38bdf8" />
            <span style={{ fontSize: 15, fontWeight: 700 }}>
              Universal Audio &amp; Digital Mixer I/O (ASIO / WASAPI)
            </span>
          </div>
          <div style={{ display: 'flex', gap: 6 }}>
            <button className="studio-btn subtle" onClick={handleRescan} disabled={rescanning}>
              <RefreshCw size={12} className={rescanning ? 'spin' : ''} />
              {rescanning ? 'Scanning...' : 'Rescan USB Mixer'}
            </button>
            <button className="studio-btn subtle icon-only" onClick={onClose}>
              <X size={14} />
            </button>
          </div>
        </div>

        <div className="tutorial-body" style={{ display: 'flex', flexDirection: 'column', gap: 14 }}>
          {/* Hardware Driver Configuration */}
          <div className="tut-card">
            <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: 10 }}>
              <h4 style={{ margin: 0, display: 'flex', alignItems: 'center', gap: 6 }}>
                <Sliders size={13} /> 1. Konfigurasi Driver &amp; Mixer Audio
              </h4>
              <span className="status-badge-ok">
                {audioDevice?.currentType || 'Audio'} • {audioDevice?.numActiveInputs ?? 0} IN /{' '}
                {audioDevice?.numActiveOutputs ?? 0} OUT • ~{latencyMs} ms
              </span>
            </div>

            <div className="io-form-grid">
              <label className="io-field">
                <span>Driver Type (Pilih ASIO untuk Digital Mixer 8–64 Ch)</span>
                <select
                  className="studio-select"
                  value={deviceType}
                  onChange={(e) => {
                    const nextType = e.target.value;
                    setDeviceType(nextType);
                    handleApply(nextType);
                  }}
                >
                  {(audioDevice?.availableTypes || ['ASIO', 'Windows Audio', 'DirectSound']).map((t) => (
                    <option key={t} value={t}>
                      {t === 'ASIO' ? 'ASIO (Recommended: SQ-5, X32, M32, TF, Focusrite, dll.)' : t}
                    </option>
                  ))}
                </select>
              </label>

              {isAsio ? (
                <label className="io-field">
                  <span>ASIO Mixer / Audio Interface</span>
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
                      : ['(Tidak ada ASIO driver terdeteksi — Install driver mixer Anda)']).map((d) => (
                      <option key={d} value={d}>
                        {d}
                      </option>
                    ))}
                  </select>
                </label>
              ) : (
                <>
                  <label className="io-field">
                    <span>Input Device (Mic / USB Mixer)</span>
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
                  <label className="io-field">
                    <span>Output Device (Speaker / Headphone / Mixer)</span>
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
                </>
              )}

              <label className="io-field">
                <span>Sample Rate (Cocokkan dengan Mixer: 48 kHz / 96 kHz)</span>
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
                <span>Buffer Size (Kecil = Low Latency, Besar = Stabil Rekam 32 Ch)</span>
                <select
                  className="studio-select"
                  value={bufferSize}
                  onChange={(e) => setBufferSize(Number(e.target.value))}
                >
                  {(audioDevice?.availableBufferSizes?.length
                    ? audioDevice.availableBufferSizes
                    : [64, 128, 256, 512, 1024]).map((bs) => (
                    <option key={bs} value={bs}>
                      {bs} samples ({((bs / Math.max(8000, sampleRate)) * 1000).toFixed(1)} ms)
                    </option>
                  ))}
                </select>
              </label>
            </div>

            <div style={{ display: 'flex', gap: 8, marginTop: 12, alignItems: 'center' }}>
              <button className="studio-btn active" onClick={() => handleApply()} disabled={applying}>
                <CheckCircle2 size={13} />
                {applying ? 'Applying...' : 'Apply & Buka Semua Channel'}
              </button>
              {audioDevice?.hasControlPanel && (
                <button className="studio-btn" onClick={onOpenAsioPanel}>
                  <ExternalLink size={12} /> Open ASIO Control Panel
                </button>
              )}
              <span style={{ fontSize: 11, color: 'var(--text-muted)', marginLeft: 'auto' }}>
                Aktif sekarang: <strong style={{ color: 'var(--text-primary)' }}>{audioDevice?.currentDevice}</strong>
              </span>
            </div>
          </div>

          {/* Live Hardware Input Activity Matrix */}
          <div className="tut-card">
            <h4 style={{ marginBottom: 8 }}>
              2. Monitor Sinyal Masuk Real-Time ({visibleChannels} Input Channel Terdeteksi)
            </h4>
            {visibleChannels === 0 ? (
              <div style={{ fontSize: 11.5, color: 'var(--text-muted)' }}>
                Belum ada input channel aktif. Sambungkan USB mixer / audio interface Anda, pilih driver{' '}
                <strong>ASIO</strong> atau <strong>Windows Audio</strong>, lalu klik <strong>Apply</strong>.
              </div>
            ) : (
              <div className="input-matrix-grid">
                {Array.from({ length: Math.min(visibleChannels, 32) }).map((_, ch) => {
                  const pk = inputPeaks[ch] || 0;
                  const pct = Math.min(100, Math.round(Math.pow(pk, 0.55) * 100));
                  const label = inputNames[ch] || `In ${ch + 1}`;
                  return (
                    <div key={ch} className="input-ch-cell" title={label}>
                      <div className="input-ch-meter">
                        <div className="input-ch-fill" style={{ height: `${pct}%` }} />
                      </div>
                      <span className="input-ch-num">{ch + 1}</span>
                    </div>
                  );
                })}
              </div>
            )}
          </div>

          {/* 1-Click Universal Live Mixer Session Templates */}
          <div className="tut-card">
            <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: 8 }}>
              <h4 style={{ margin: 0, display: 'flex', alignItems: 'center', gap: 6 }}>
                <Layers size={13} /> 3. Template Multitrack Live Session (1-Klik Auto-Patch Input)
              </h4>
              <div style={{ display: 'flex', gap: 6 }}>
                <button
                  className="studio-btn"
                  style={{ height: 24, fontSize: 10.5, borderColor: 'rgba(239,68,68,0.6)', color: '#fca5a5' }}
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

            <div className="tut-grid" style={{ marginTop: 6 }}>
              <button className="template-card-btn" onClick={() => onApplyTemplate('stereo_2ch')}>
                <strong>2-Ch USB Interface</strong>
                <span>Focusrite / Audient / Mic + Gitar (In 1–2)</span>
              </button>
              <button className="template-card-btn" onClick={() => onApplyTemplate('band_8ch')}>
                <strong>8-Ch Small Band Live</strong>
                <span>Drum, Bass, Gitar, Keys, 2 Vokal (In 1–8)</span>
              </button>
              <button className="template-card-btn" onClick={() => onApplyTemplate('band_16ch')}>
                <strong>16-Ch Live Band / Worship</strong>
                <span>Full Drum Kit, Bass, Gitar, Keys L/R, 3 Vokal (In 1–16)</span>
              </button>
              <button className="template-card-btn" onClick={() => onApplyTemplate('console_32ch')}>
                <strong>32-Ch Full Digital Console</strong>
                <span>Allen &amp; Heath SQ-5 / X32 / M32 / TF5 / Wing (In 1–32)</span>
              </button>
            </div>
          </div>

          {/* Universal Brand Setup Cheat-Sheet */}
          <div className="tut-grid" style={{ marginTop: 0 }}>
            <div className="tut-card">
              <h4>Allen &amp; Heath (SQ-5/6/7, Qu, CQ)</h4>
              <p style={{ fontSize: 11.5 }}>
                Install <em>SQ/Qu Windows ASIO Driver</em> → colok USB-B → di mixer buka{' '}
                <code>I/O → Tie Lines → USB</code> (kirim Preamp mentah ke USB 1–32) → cek{' '}
                <code>SETUP → Audio → USB</code> (48kHz / 96kHz).
              </p>
            </div>
            <div className="tut-card">
              <h4>Behringer / Midas (X32, M32, Wing, XR18)</h4>
              <p style={{ fontSize: 11.5 }}>
                Install <em>X-USB / X-LIVE / Wing ASIO Driver</em> → di mixer buka{' '}
                <code>Routing → Card Out</code> → set <code>Local 1–32</code> atau <code>AES50</code> ke Card Out 1–32 (48 kHz).
              </p>
            </div>
            <div className="tut-card">
              <h4>Yamaha (TF, DM3, QL) &amp; PreSonus / Soundcraft</h4>
              <p style={{ fontSize: 11.5 }}>
                Install <em>Yamaha Steinberg USB Driver</em> / <em>Universal Control</em> / <em>Soundcraft ASIO</em> → pilih driver di dropdown ASIO atas → seluruh channel input otomatis terbuka!
              </p>
            </div>
          </div>
        </div>
      </div>
    </div>
  );
};
