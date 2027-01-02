import React, { useState } from 'react';
import { X, BookOpen, Sliders, Cpu, PlayCircle, Keyboard, Sparkles } from 'lucide-react';

interface TutorialModalProps {
  onClose: () => void;
}

type TabId = 'basics' | 'workflow' | 'pro' | 'vst3' | 'mixing' | 'shortcuts';

export const TutorialModal: React.FC<TutorialModalProps> = ({ onClose }) => {
  const [tab, setTab] = useState<TabId>('basics');

  return (
    <div className="modal-backdrop" onClick={onClose}>
      <div className="tutorial-modal" onClick={(e) => e.stopPropagation()}>
        <div className="tutorial-header">
          <div style={{ display: 'flex', alignItems: 'center', gap: 9 }}>
            <BookOpen size={16} color="#7dd3fc" />
            <div>
              <div style={{ fontSize: 14, fontWeight: 700 }}>
                Panduan Cepat Sonar v1.0
              </div>
              <div style={{ fontSize: 10.5, color: 'var(--text-muted)' }}>
                Manual lengkap 32 bab tersedia di file BUKU_PANDUAN_LENGKAP_FELIX_DAW.md
              </div>
            </div>
          </div>
          <button className="studio-btn subtle icon-only" onClick={onClose}>
            <X size={14} />
          </button>
        </div>

        <div className="tutorial-tabs">
          <button className={`tut-tab ${tab === 'basics' ? 'active' : ''}`} onClick={() => setTab('basics')}>
            <PlayCircle size={13} /> 1. Dasar DAW
          </button>
          <button className={`tut-tab ${tab === 'workflow' ? 'active' : ''}`} onClick={() => setTab('workflow')}>
            <BookOpen size={13} /> 2. Bikin Lagu
          </button>
          <button className={`tut-tab ${tab === 'pro' ? 'active' : ''}`} onClick={() => setTab('pro')}>
            <Sparkles size={13} /> 3. Fitur Pro v1.0
          </button>
          <button className={`tut-tab ${tab === 'mixing' ? 'active' : ''}`} onClick={() => setTab('mixing')}>
            <Sliders size={13} /> 4. Mixing &amp; Vokal
          </button>
          <button className={`tut-tab ${tab === 'vst3' ? 'active' : ''}`} onClick={() => setTab('vst3')}>
            <Cpu size={13} /> 5. VST3 &amp; Mixer
          </button>
          <button className={`tut-tab ${tab === 'shortcuts' ? 'active' : ''}`} onClick={() => setTab('shortcuts')}>
            <Keyboard size={13} /> 6. Shortcut
          </button>
        </div>

        <div className="tutorial-body">
          {tab === 'basics' && (
            <div className="tut-content">
              <h3>Selamat Datang di Sonar</h3>
              <p>
                Sonar menggabungkan kekuatan <strong>Arrangement Timeline (Logic Pro)</strong>,{' '}
                <strong>Session Clip Launcher (Ableton Live)</strong>, dan{' '}
                <strong>Rekaman Multitrack Live 64-Ch</strong> dalam satu aplikasi desktop.
              </p>

              <div className="tut-grid">
                <div className="tut-card">
                  <h4>4 Jenis Track di Sonar</h4>
                  <ul>
                    <li><strong>MIDI Track</strong>: Menyimpan nada digital — pilih instrumen <em>Poly Synth</em>, <em>FM Electric Piano / Organ</em>, <em>Melodic Sampler</em>, atau <em>VST3</em>.</li>
                    <li><strong>Drum Track</strong>: <em>Drum Rack 12-Pad</em> (808 Synth atau sample WAV/MP3 custom).</li>
                    <li><strong>Audio Track</strong>: Rekaman vokal, gitar, mixer live, atau file WAV/MP3/FLAC.</li>
                    <li><strong>Group Bus (+Bus)</strong>: Menggabungkan banyak track (mis. Drum Bus / Vocal Bus) untuk di-mix bersamaan.</li>
                  </ul>
                </div>

                <div className="tut-card">
                  <h4>4 Panel Bawah (Dock)</h4>
                  <ul>
                    <li><strong>Piano Roll</strong>: Menggambar nada MIDI + mengatur <em>Velocity</em> (keras-lembut) di panel grafik bawah.</li>
                    <li><strong>Mixer Console</strong>: Volume fader, Pan, Aux Send Reverb/Delay, dan Master fader.</li>
                    <li><strong>Visual EQ</strong>: 5-Band Parametric EQ interaktif di atas spektrum FFT live tiap track.</li>
                    <li><strong>Spectrum &amp; Master</strong>: Analyzer FFT 512-pt, LUFS meter, Master EQ, Glue Comp, Stereo Width &amp; Limiter.</li>
                  </ul>
                </div>
              </div>
            </div>
          )}

          {tab === 'workflow' && (
            <div className="tut-content">
              <h3>Langkah Cepat Membuat Lagu Pertama</h3>
              <ol className="tut-steps">
                <li>
                  <strong>Tekan <code>Space</code> untuk Play/Stop</strong>: Coba tekan tombol <strong>M (Mute)</strong> atau <strong>S (Solo)</strong> di tiap track untuk mendengar perannya.
                </li>
                <li>
                  <strong>Main Tanpa Takut Fals</strong>: Aktifkan <strong>1-Key Chord Trigger (Diatonic)</strong> di Inspector kiri, lalu buka tombol <strong>Keys</strong> di bar atas — cukup tekan 1 tombol keyboard PC (<code>A–K</code>) langsung berbunyi chord penuh!
                </li>
                <li>
                  <strong>Edit Nada &amp; Dinamika di Piano Roll</strong>: Klik 2x clip MIDI → klik kotak kosong untuk tambah nada, klik kanan untuk hapus, lalu seret batang <strong>Velocity</strong> di bagian bawah agar sentuhannya terasa alami (atau klik tombol <strong>Swing</strong> &amp; <strong>Humanize</strong>).
                </li>
                <li>
                  <strong>Buka File &amp; Export di Pojok Kanan Atas</strong>: Semua impor/simpan ada di menu <strong>File ▾</strong> (termasuk <em>Recover Auto-Backup</em> jika lupa save!), dan semua render ada di menu <strong>Export ▾</strong> (Mixdown WAV, Multi-Track Stems, dan MIDI <code>.mid</code>).
                </li>
              </ol>
            </div>
          )}

          {tab === 'pro' && (
            <div className="tut-content">
              <h3>Fitur Lengkap Sonar v1.0</h3>
              <div className="tut-grid">
                <div className="tut-card">
                  <h4>Instrumen Bawaan Lengkap</h4>
                  <ul>
                    <li><strong>FM Electric Piano &amp; Organ</strong>: Rhodes hangat, Wurlitzer, DX7 FM Bell, dan Drawbar Organ + stereo tremolo.</li>
                    <li><strong>Poly Synth VA</strong> &amp; <strong>Melodic Sampler</strong> (ubah 1 sample WAV jadi instrumen nada!).</li>
                    <li><strong>Hardware Sustain Pedal (CC64)</strong> &amp; <strong>Mod Wheel (CC1)</strong> otomatis aktif dari keyboard USB MIDI.</li>
                  </ul>
                </div>
                <div className="tut-card">
                  <h4>Modulation, Tempo &amp; Slicer</h4>
                  <ul>
                    <li><strong>Tempo-Synced LFO + 4 Macro Knobs</strong> (<em>Tone, Space, Punch, Motion</em>) di setiap track.</li>
                    <li><strong>Global Tempo Map &amp; Song Markers</strong> (<code>+Marker</code>, <code>Tempo</code>, <code>TAP</code>, birama <code>3/4</code> &amp; <code>6/8</code>).</li>
                    <li><strong>Audio Warp</strong> (ubah tempo tanpa jadi chipmunk), <strong>Take Folders</strong>, &amp; <strong>Slice to Drum Rack</strong>!</li>
                  </ul>
                </div>
              </div>
            </div>
          )}

          {tab === 'mixing' && (
            <div className="tut-content">
              <h3>Rantai Efek Vokal &amp; Mixing Studio</h3>
              <p>
                Setiap track di Sonar otomatis memproses audio dalam urutan standar studio pro:
                <code>Noise Gate → Auto-Tune → De-Esser → Visual EQ → Tape Saturation → Compressor/Sidechain → Stereo Chorus → Delay → Reverb</code>.
              </p>
              <div className="tut-grid">
                <div className="tut-card">
                  <h4>Resep Cepat Vokal Bersih</h4>
                  <ul>
                    <li>Nyalakan <strong>Noise Gate</strong> (<code>-40 dB</code>) untuk hilangkan bunyi AC/kipas.</li>
                    <li>Nyalakan <strong>Vocal Pitch Correct</strong> sesuai kunci lagu (<code>Retune 40–70ms</code> untuk natural).</li>
                    <li>Nyalakan <strong>De-Esser</strong> (<code>6.5k Hz</code>) untuk meredam desis huruf "S".</li>
                    <li>Di <strong>Visual EQ</strong>, pilih preset <em>Vocal Clean</em> (potong gemuruh di bawah 95 Hz).</li>
                  </ul>
                </div>
                <div className="tut-card">
                  <h4>Resep Mix Padat &amp; Rapi</h4>
                  <ul>
                    <li>Buat track <strong>+Bus</strong> (mis. <em>Drum Bus</em>) lalu arahkan track drum via <strong>Route To</strong> di Inspector.</li>
                    <li>Gunakan <strong>Sidechain</strong> pada Compressor track Bass/Pad (Key: <em>808 Drum Rack</em>) agar kick menendang bersih!</li>
                    <li>Di tab <strong>Spectrum &amp; Master</strong>, pilih preset <em>Streaming Polish (-1.0 dB)</em>.</li>
                  </ul>
                </div>
              </div>
            </div>
          )}

          {tab === 'vst3' && (
            <div className="tut-content">
              <h3>Plugin VST3 Lokal &amp; Digital Mixer</h3>
              <div className="tut-grid">
                <div className="tut-card">
                  <h4>Scan &amp; Load VST3</h4>
                  <p>
                    Taruh plugin <code>.vst3</code> di <code>C:\Program Files\Common Files\VST3</code> → klik <strong>Scan VST3</strong> di Inspector kiri → <strong>Load ke Track &amp; Buka UI</strong>.
                    Rekomendasi gratis: <em>Vital</em>, <em>Surge XT</em>, <em>Spitfire LABS</em>, <em>Valhalla Supermassive</em>, <em>TDR Nova</em>.
                  </p>
                </div>
                <div className="tut-card">
                  <h4>Rekam Live Band via Mixer</h4>
                  <p>
                    Klik tombol <strong>I/O</strong> di kanan atas → pilih mode <strong>ASIO</strong> → buka tab <strong>Template Live Band</strong> (2/8/16/32-Ch) → cek meteran di tab <strong>Cek Sinyal Masuk</strong> → tekan tombol <strong>Record ●</strong>!
                  </p>
                </div>
              </div>
            </div>
          )}

          {tab === 'shortcuts' && (
            <div className="tut-content">
              <h3>Daftar Shortcut Cepat Sonar</h3>
              <table className="shortcut-table">
                <tbody>
                  <tr><td><code>Space</code></td><td>Play / Stop Transport</td></tr>
                  <tr><td><code>Home</code> / <code>Enter</code></td><td>Kembali cepat ke Bar 1</td></tr>
                  <tr><td><code>R</code></td><td>Mulai / Stop Rekaman Multitrack</td></tr>
                  <tr><td><code>Ctrl + S</code></td><td>Simpan Proyek (<code>.fdaw</code>)</td></tr>
                  <tr><td><code>Ctrl + D</code></td><td>Duplikat Clip yang dipilih</td></tr>
                  <tr><td><code>Delete</code> / <code>Backspace</code></td><td>Hapus Clip yang dipilih di Timeline</td></tr>
                  <tr><td><code>Double-Click Slider / Fader</code></td><td>Reset otomatis ke <code>0.0 dB</code> / Center <code>C</code></td></tr>
                  <tr><td><code>Tab</code></td><td>Pindah Arrangement Timeline ↔ Session View</td></tr>
                  <tr><td><code>L</code> / <code>M</code></td><td>Toggle Loop Cycle / Metronome Click</td></tr>
                  <tr><td><code>Ctrl + Z</code> / <code>Ctrl + Y</code></td><td>Undo / Redo (hingga 40 langkah)</td></tr>
                  <tr><td><code>A–;</code> &amp; <code>W–P</code> / <code>Z X</code></td><td>Main nada di Virtual Keyboard &amp; ganti Oktaf</td></tr>
                  <tr><td><code>Shift + Klik Marker</code></td><td>Otomatis pasang Loop di bagian lagu tersebut</td></tr>
                  <tr><td><code>Double-Click Lane Kosong</code></td><td>Buat Clip MIDI baru / Import Audio</td></tr>
                  <tr><td><code>Drag Batang Bawah Piano Roll</code></td><td>Atur Velocity (keras-pelan) setiap nada MIDI</td></tr>
                  <tr><td><code>Alt + Drag Clip</code></td><td>Geser Clip bebas tanpa snap grid</td></tr>
                  <tr><td><code>Ctrl + Scroll Mouse</code></td><td>Zoom In / Zoom Out Horizontal</td></tr>
                </tbody>
              </table>
            </div>
          )}
        </div>
      </div>
    </div>
  );
};
