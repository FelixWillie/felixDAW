import React, { useState } from 'react';
import { X, BookOpen, Sliders, Cpu, PlayCircle, Keyboard } from 'lucide-react';

interface TutorialModalProps {
  onClose: () => void;
}

type TabId = 'basics' | 'workflow' | 'vst3' | 'mixing' | 'shortcuts';

export const TutorialModal: React.FC<TutorialModalProps> = ({ onClose }) => {
  const [tab, setTab] = useState<TabId>('basics');

  return (
    <div className="modal-backdrop" onClick={onClose}>
      <div className="tutorial-modal" onClick={(e) => e.stopPropagation()}>
        <div className="tutorial-header">
          <div style={{ display: 'flex', alignItems: 'center', gap: 8 }}>
            <BookOpen size={17} color="#38bdf8" />
            <span style={{ fontSize: 15, fontWeight: 700 }}>
              Panduan Cepat Felix DAW &amp; Mixing (Buku Manual Lengkap: BUKU_PANDUAN_LENGKAP_FELIX_DAW.md)
            </span>
          </div>
          <button className="studio-btn subtle icon-only" onClick={onClose}>
            <X size={14} />
          </button>
        </div>

        <div className="tutorial-tabs">
          <button className={`tut-tab ${tab === 'basics' ? 'active' : ''}`} onClick={() => setTab('basics')}>
            <PlayCircle size={13} /> 1. Konsep DAW
          </button>
          <button className={`tut-tab ${tab === 'workflow' ? 'active' : ''}`} onClick={() => setTab('workflow')}>
            <BookOpen size={13} /> 2. Pakai Felix DAW
          </button>
          <button className={`tut-tab ${tab === 'vst3' ? 'active' : ''}`} onClick={() => setTab('vst3')}>
            <Cpu size={13} /> 3. Plugin VST3 (Splice/Melodyne)
          </button>
          <button className={`tut-tab ${tab === 'mixing' ? 'active' : ''}`} onClick={() => setTab('mixing')}>
            <Sliders size={13} /> 4. Dasar Mixing
          </button>
          <button className={`tut-tab ${tab === 'shortcuts' ? 'active' : ''}`} onClick={() => setTab('shortcuts')}>
            <Keyboard size={13} /> 5. Shortcut
          </button>
        </div>

        <div className="tutorial-body">
          {tab === 'basics' && (
            <div className="tut-content">
              <h3>Apa Itu DAW (Digital Audio Workstation)?</h3>
              <p>
                Bayangkan DAW seperti <strong>studio rekaman + alat musik + meja mixing</strong> di dalam satu layar.
                Lagu dibangun dari beberapa lapisan suara (<strong>Track</strong>) yang berjalan beriringan dari kiri ke kanan di <strong>Timeline</strong>.
              </p>

              <div className="tut-grid">
                <div className="tut-card">
                  <h4>1. MIDI Track vs Audio Track</h4>
                  <ul>
                    <li><strong>MIDI Track (Synth / Drum)</strong>: Menyimpan <em>not balok digital</em> (nada, durasi, keras-lembut). Suaranya dihasilkan oleh instrumen (Poly Synth, 808 Drum Rack, atau VST3 Synth). Bisa diganti nadanya kapan saja!</li>
                    <li><strong>Audio Track (WAV / MP3)</strong>: Menyimpan <em>rekaman gelombang suara asli</em> (vokal, gitar, sample drum loop).</li>
                  </ul>
                </div>

                <div className="tut-card">
                  <h4>2. BPM, Bar, Beat &amp; Loop</h4>
                  <ul>
                    <li><strong>BPM (Tempo)</strong>: Kecepatan lagu (ketukan per menit). Hip-hop biasanya 85–100 BPM, Pop/House 118–128 BPM.</li>
                    <li><strong>Bar &amp; Beat</strong>: Di birama <code>4/4</code>, 1 Bar berisi 4 ketukan (Beat). Garis oranye di atas ruler adalah <strong>Loop</strong> — lagu akan terus mengulang di area itu.</li>
                  </ul>
                </div>

                <div className="tut-card">
                  <h4>3. Arrangement vs Mixer</h4>
                  <ul>
                    <li><strong>Arrangement Timeline</strong>: Tempat menyusun struktur lagu (Intro → Verse → Chorus) dari kiri ke kanan.</li>
                    <li><strong>Mixer Console</strong>: Tempat menyeimbangkan keras-pelannya setiap instrumen agar tidak saling menabrak.</li>
                  </ul>
                </div>
              </div>
            </div>
          )}

          {tab === 'workflow' && (
            <div className="tut-content">
              <h3>Langkah Cepat Bikin Lagu Pertama di Felix DAW</h3>
              <ol className="tut-steps">
                <li>
                  <strong>Tekan <code>Space</code> untuk Play/Stop</strong>: Lagu starter (Drums, Analog Bass, Neon Chords) akan langsung berbunyi. Coba klik tombol <strong>M (Mute)</strong> atau <strong>S (Solo)</strong> di tiap track untuk mendengar perbedaan tiap lapisan!
                </li>
                <li>
                  <strong>Coba Main Langsung Pakai Keyboard PC</strong>: Klik tombol <strong>Keys</strong> di bar atas (atau tekan tombol <code>A S D F G H J K</code>). Kalau sedang memilih <em>808 Drum Rack</em>, tombol <code>A</code> = Kick, <code>S</code> = Snare!
                </li>
                <li>
                  <strong>Edit Nada di Piano Roll (Panel Bawah)</strong>:
                  <ul>
                    <li>Klik 2x sebuah clip MIDI di timeline untuk membuka isinya di Piano Roll.</li>
                    <li><strong>Klik kiri kotak kosong</strong> = gambar nada baru.</li>
                    <li><strong>Seret badan nada</strong> = pindah posisi/tinggi nada; <strong>seret tepi kanan</strong> = ubah panjang nada.</li>
                    <li><strong>Klik kanan nada</strong> = hapus nada.</li>
                  </ul>
                </li>
                <li>
                  <strong>Ubah Warna Suara di Inspector (Panel Kiri)</strong>: Coba ganti <strong>Synth Preset</strong> (misalnya <em>Pluck Lead</em> atau <em>Lo-Fi Soft Keys</em>) dan <strong>Mixing Preset</strong> (<em>Punchy Drums</em>, <em>Dreamy Wide Space</em>) sambil lagu diputar!
                </li>
                <li>
                  <strong>Import Audio / Sample</strong>: Klik <strong>Import Audio</strong> di kanan atas (atau klik 2x lane track Audio kosong) untuk memasukkan file <code>.wav</code> / <code>.mp3</code> / <code>.flac</code>.
                </li>
                <li>
                  <strong>Simpan &amp; Export Jadi Lagu</strong>: Klik <strong>Save</strong> untuk menyimpan proyek (<code>.fdaw</code>), lalu klik <strong>Export WAV</strong> untuk merender lagu utuh kualitas 24-bit WAV!
                </li>
              </ol>
            </div>
          )}

          {tab === 'vst3' && (
            <div className="tut-content">
              <h3>Cara Kerja Plugin VST3 Lokal (Termasuk Splice &amp; Melodyne)</h3>
              <p>
                Di dunia DAW, <strong>VST3</strong> terbagi menjadi dua jenis:
              </p>
              <ul>
                <li><strong>[INST] Instrument</strong>: Penghasil suara baru (piano, synth, gitar, orkestra) yang dimainkan lewat MIDI/Piano Roll.</li>
                <li><strong>[FX] Effect</strong>: Pemroses audio yang sudah ada (reverb, EQ, autotune/pitch edit, bridge sample).</li>
              </ul>

              <div className="tut-card" style={{ marginTop: 10 }}>
                <h4>Cara Menggunakan Plugin yang Terdeteksi Saat Scan:</h4>
                <ol className="tut-steps">
                  <li>Pilih Track yang ingin dipasangi plugin (misalnya track <strong>Audio / Vocals</strong> atau track <strong>Synth</strong>).</li>
                  <li>Di panel kiri <strong>Local VST3 Plugins</strong>, pilih plugin dari dropdown lalu klik <strong>+ Load</strong>.</li>
                  <li>Jendela asli plugin akan otomatis terbuka! Jika tertutup, klik tombol <strong>Open UI</strong> kapan saja.</li>
                </ol>
              </div>

              <div className="tut-grid" style={{ marginTop: 10 }}>
                <div className="tut-card">
                  <h4>Tentang Splice Bridge (VST3 FX)</h4>
                  <p>
                    <strong>Splice Bridge</strong> adalah jembatan untuk mencoba sample dari aplikasi desktop <em>Splice</em> agar otomatis ikut tempo BPM Felix DAW.
                    Pasang di track <strong>Audio</strong>, buka aplikasi Splice Desktop, lalu tekan <strong>Play</strong> di Felix DAW — sekarang Felix DAW sudah mengirim sinkronisasi BPM &amp; PlayHead ke Splice Bridge!
                  </p>
                </div>
                <div className="tut-card">
                  <h4>Tentang Celemony Melodyne (VST3 FX)</h4>
                  <p>
                    <strong>Melodyne</strong> adalah plugin koreksi pitch vokal/instrumen (mirip Flex Pitch di Logic Pro).
                    Pasang di track Audio yang ada vokal/suaranya → klik <strong>Open UI</strong> → klik tombol <strong>Transfer</strong> di dalam Melodyne → tekan <strong>Play</strong> di Felix DAW supaya Melodyne merekam &amp; menganalisis nada audionya!
                  </p>
                </div>
              </div>

              <div className="tut-card" style={{ marginTop: 10, borderColor: 'rgba(56,189,248,0.4)' }}>
                <h4>Rekomendasi VST3 Gratis Berkualitas Pro untuk Dicoba:</h4>
                <p>
                  Kalau ingin menambah instrumen &amp; efek canggih ke <code>C:\Program Files\Common Files\VST3</code> lalu klik <strong>Scan VST3</strong>:
                </p>
                <ul>
                  <li><strong>Vital</strong> (Wavetable Synth gratis setara Serum) — <code>[INST]</code></li>
                  <li><strong>Surge XT</strong> (Synth hybrid super lengkap open-source) — <code>[INST]</code></li>
                  <li><strong>Spitfire LABS</strong> (Piano, Strings, Pad akustik sangat realistis) — <code>[INST]</code></li>
                  <li><strong>Valhalla Supermassive</strong> (Reverb &amp; Delay megah gratis) — <code>[FX]</code></li>
                  <li><strong>TDR Nova</strong> (Dynamic EQ pro gratis) — <code>[FX]</code></li>
                </ul>
              </div>
            </div>
          )}

          {tab === 'mixing' && (
            <div className="tut-content">
              <h3>5 Pondasi Mixing &amp; Audio Engineering untuk Pemula</h3>
              <p>
                Tujuan <strong>Mixing</strong> sederhana: membuat setiap instrumen terdengar <em>jelas, seimbang, enak di telinga, dan tidak saling berebut tempat</em>.
              </p>

              <div className="tut-grid">
                <div className="tut-card">
                  <h4>1. Volume &amp; Gain Staging (Paling Penting!)</h4>
                  <p>
                    Buka tab <strong>Mixer Console</strong> di bawah. Perhatikan bar hijau-kuning-merah (Peak Meter):
                  </p>
                  <ul>
                    <li><strong>Hijau–Kuning</strong> = Sehat &amp; bersih.</li>
                    <li><strong>Merah terus-menerus (Clipping)</strong> = Suara pecah/distorsi. Turunkan fader track-track yang terlalu keras, bukan cuma Master-nya!</li>
                    <li>Mulai dari <strong>Kick &amp; Bass</strong> dulu, baru masukkan Snare, Chord, lalu Melodi/Vokal paling depan.</li>
                  </ul>
                </div>

                <div className="tut-card">
                  <h4>2. Panning (Kiri – Tengah – Kanan)</h4>
                  <p>Bayangkan panggung band di depan Anda:</p>
                  <ul>
                    <li><strong>Tengah (C)</strong>: Kick, Snare, Bass, Vokal Utama (fondasi lagu harus stabil di tengah).</li>
                    <li><strong>Agak Kiri / Kanan (L30–R60)</strong>: Hi-hat, perkusi, gitar ritem, pad/synth kedua agar lagu terasa lebar &amp; lega.</li>
                  </ul>
                </div>

                <div className="tut-card">
                  <h4>3. 3-Band EQ (Mengatur Frekuensi)</h4>
                  <ul>
                    <li><strong>Low (120 Hz)</strong>: Suara bass/dentuman. Potong Low (<code>-4 dB</code>) di Pad/Vokal agar tidak "mendem" dan bentrok dengan Kick/Bass!</li>
                    <li><strong>Mid (1.2 kHz)</strong>: Badan vokal, snare, melodi. Terlalu tinggi = suara seperti kaleng; terlalu rendah = terasa kosong.</li>
                    <li><strong>High (6 kHz)</strong>: Kilau, udara, desis hi-hat. Angkat sedikit (<code>+2 dB</code>) untuk kesan modern &amp; cerah.</li>
                  </ul>
                </div>

                <div className="tut-card">
                  <h4>4. Compressor (Meratakan Dinamika)</h4>
                  <p>Bayangkan "tangan otomatis" yang mengecilkan bagian suara yang tiba-tiba terlalu keras:</p>
                  <ul>
                    <li><strong>Threshold (dB)</strong>: Ambang batas. Makin rendah (misal <code>-20 dB</code>), makin banyak suara yang kena kompresi.</li>
                    <li><strong>Ratio (misal 4:1)</strong>: Kekuatan tekanan. <code>2:1–3:1</code> = halus (vokal/pad), <code>4:1–6:1</code> = padat &amp; nendang (drums/bass).</li>
                  </ul>
                </div>

                <div className="tut-card">
                  <h4>5. Delay &amp; Reverb (Ruang &amp; Dimensi 3D)</h4>
                  <ul>
                    <li><strong>Delay</strong>: Gema berirama (1/8 atau Dotted 1/8) — bikin melodi &amp; vokal lebih hidup tanpa bikin suara keruh.</li>
                    <li><strong>Reverb</strong>: Pantulan ruangan — bikin suara terasa luas &amp; menyatu.</li>
                    <li><strong>Aturan Emas Pemula</strong>: Jangan taruh Reverb terlalu besar (<code>Mix &gt; 35%</code>) atau di Bass/Kick, nanti mix jadi keruh ("mendem").</li>
                  </ul>
                </div>
              </div>
            </div>
          )}

          {tab === 'shortcuts' && (
            <div className="tut-content">
              <h3>Daftar Shortcut Cepat Felix DAW</h3>
              <table className="shortcut-table">
                <tbody>
                  <tr><td><code>Space</code></td><td>Play / Stop Transport</td></tr>
                  <tr><td><code>Tab</code></td><td>Pindah Cepat Arrangement Timeline ↔ Session View (Ableton Mode)</td></tr>
                  <tr><td><code>L</code></td><td>Nyala / Matikan Loop Cycle</td></tr>
                  <tr><td><code>M</code></td><td>Nyala / Matikan Metronome Click</td></tr>
                  <tr><td><code>Ctrl + Z</code></td><td>Undo perubahan terakhir</td></tr>
                  <tr><td><code>Ctrl + Y</code> / <code>Ctrl + Shift + Z</code></td><td>Redo perubahan</td></tr>
                  <tr><td><code>A S D F G H J K L ;</code> + <code>W E T Y U O P</code></td><td>Mainkan nada langsung saat Virtual MIDI Keyboard aktif</td></tr>
                  <tr><td><code>Z</code> / <code>X</code></td><td>Turunkan / Naikkan Oktaf Virtual Keyboard</td></tr>
                  <tr><td><code>Double-Click Lane Kosong</code></td><td>Buat Clip MIDI baru (atau Import Audio di track Audio)</td></tr>
                  <tr><td><code>Drag Tepi Kanan Clip / Note</code></td><td>Trim / Ubah durasi Clip atau MIDI Note</td></tr>
                  <tr><td><code>Alt + Drag Clip</code></td><td>Geser Clip bebas tanpa snap grid</td></tr>
                  <tr><td><code>Klik Kanan Note (Piano Roll)</code></td><td>Hapus MIDI Note</td></tr>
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
