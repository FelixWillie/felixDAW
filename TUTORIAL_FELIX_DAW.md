# Panduan Pemula Felix DAW & Dasar Mixing Audio

Selamat datang di **Felix DAW**! Panduan ini ditulis khusus dengan bahasa santai dan praktis untuk kamu yang masih baru di dunia **DAW (Digital Audio Workstation)**, **VST3**, dan **Mixing / Audio Engineering**.

*(Tips: Panduan ringkas ini juga selalu bisa kamu buka langsung di dalam aplikasi lewat tombol **Panduan** di kanan atas!)*

---

## Bagian 1: Kenalan dengan Konsep Dasar DAW

Bayangkan DAW seperti **studio rekaman + alat musik + meja mixing** yang digabung dalam satu layar:

1. **Track (Lajur Instrumen)**  
   Setiap baris di timeline adalah satu instrumen terpisah (misalnya: Track 1 = Drum, Track 2 = Bass, Track 3 = Chords/Piano, Track 4 = Vokal).
2. **MIDI vs Audio**
   * **MIDI Track** menyimpan *instruksi nada digital* (nada apa, kapan bunyi, berapa lama, seberapa keras). Suaranya dihasilkan oleh instrumen virtual seperti **Felix Poly Synth**, **808 Drum Rack**, atau plugin **VST3 Instrument**. Enaknya: kamu bisa mengganti nada atau mengganti suara instrumennya kapan saja!
   * **Audio Track** menyimpan *rekaman suara asli* (`.wav`, `.mp3`, `.flac`) seperti vokal, rekaman gitar, atau drum loop.
3. **BPM, Bar, Beat & Loop**
   * **BPM (Beats Per Minute)** = kecepatan lagu.
     * Lo-Fi / Hip-Hop: `75–98 BPM`
     * Pop / R&B: `95–120 BPM`
     * House / EDM: `120–130 BPM`
   * **Bar & Beat**: Pada birama `4/4`, 1 Bar berisi 4 ketukan (Beat `1-2-3-4`).
   * **Loop** (garis oranye di atas angka Bar): Jika menyala, lagu akan terus berputar ulang di area itu — sangat membantu saat sedang bereksperimen bikin beat atau mixing!
4. **Arrangement vs Mixer**
   * **Arrangement Timeline (Tengah)**: Tempat menyusun alur lagu dari kiri ke kanan (Intro → Verse → Reff → Outro).
   * **Mixer Console (Tab Bawah)**: Tempat menyeimbangkan volume, kiri-kanan (panning), dan kebersihan suara semua track.

---

## Bagian 2: Tutorial Langkah demi Langkah Pakai Felix DAW

### Langkah 1 — Putar & Kenali Starter Project
1. Buka **Felix DAW** (klik 2x `Run_Felix_DAW.bat`).
2. Tekan **`Space`** untuk Play / Stop.
3. Coba klik tombol **`M` (Mute)** untuk membisukan track tertentu, atau **`S` (Solo)** untuk mendengar 1 track saja. Ini cara tercepat melatih telinga membedakan drum, bass, dan chord!

### Langkah 2 — Main Langsung Pakai Keyboard PC
Belum punya MIDI keyboard fisik? Tidak masalah!
1. Klik tombol **`Keys`** di bar atas.
2. Pilih track **Analog Bass**, **Neon Pad Chords**, atau **808 Drum Rack**.
3. Langsung tekan tombol keyboard PC:
   * Tuts putih: `A S D F G H J K L ;`
   * Tuts hitam: `W E T Y U O P`
   * Pindah oktaf rendah/tinggi: `Z` dan `X`
   * *(Khusus track Drum Rack: tombol `A` = Kick, `S` = Snare, `D` = Clap/Tom, `F# / T` = Hi-Hat!)*

### Langkah 3 — Menggambar & Mengedit Nada di Piano Roll
1. Klik 2x salah satu kotak (Clip) berwarna di Timeline untuk membukanya di tab **Piano Roll** bawah.
2. **Klik kiri di kotak kosong** → menambahkan nada baru.
3. **Seret badan kotak nada** → memindahkan waktu/tinggi nada.
4. **Seret tepi kanan kotak nada** → memanjangkan/memendekkan durasi nada.
5. **Klik kanan pada nada** → menghapus nada.
6. Pakai tombol **`Quantize`** agar semua nada otomatis rapi pas di garis ketukan, atau **`-Oct` / `+Oct`** untuk menaik-turunkan 1 oktaf!

### Langkah 4 — Menyusun Lagu di Arrangement Timeline
* **Buat Clip baru**: Klik 2x di area kosong pada lane track MIDI/Drum.
* **Pindah Clip**: Seret clip ke kiri/kanan. Tahan **`Alt`** untuk menggeser bebas tanpa snap.
* **Potong durasi (Trim)**: Seret tepi kanan clip.
* **Belah Clip (Split)**: Klik angka Bar di ruler atas supaya garis biru Playhead berada di tengah clip, lalu klik **`Split`**.
* **Duplikat Clip (`Dup`)**: Menggandakan clip tepat di sebelahnya untuk memperpanjang lagu.
* **Geser Area Loop**: Seret ujung kiri atau ujung kanan garis oranye Loop di ruler atas!
* **Salah langkah?** Tekan **`Ctrl + Z`** (Undo) atau **`Ctrl + Y`** (Redo).

### Langkah 5 — Import Audio, Simpan & Export WAV
* Klik **`Audio`** (kanan atas) untuk memasukkan file `.wav`, `.mp3`, `.flac`, atau `.ogg`.
* Klik ikon **Save** untuk menyimpan proyek sebagai file `.fdaw` (semua track, nada, efek, dan setting VST3 ikut tersimpan!).
* Klik **`WAV`** untuk merender seluruh lagu menjadi file stereo **24-bit WAV** siap didengarkan di mana saja.

---

## Bagian 3: Cara Menggunakan Plugin VST3 Lokal (Splice & Melodyne)

Saat kamu klik **Scan VST3**, Felix DAW memindai folder `C:\Program Files\Common Files\VST3`.

### Bedanya `[INST]` dan `[FX]`
* **`[INST]` (Instrument)**: Penghasil suara (synth, piano, gitar). Pasang di **MIDI Track**.
* **`[FX]` (Audio Effect)**: Pemroses suara (EQ, Reverb, Autotune, Splice Bridge, Melodyne). Bisa dipasang di track mana saja!

### Cara Memasang & Menguji Plugin
1. Pilih Track di Timeline.
2. Di panel kiri **Local VST3 Plugins**, pilih plugin dari daftar.
3. Klik tombol **`+ Load ke Track & Buka UI`**.
4. Jendela asli plugin akan langsung muncul! Jika nanti tertutup, klik **`Open UI`** di kartu pluginnya. Status hijau **`ACTIVE`** artinya plugin sedang aktif memproses audio secara real-time.

### Penjelasan 2 Plugin yang Terdeteksi di PC Kamu
1. **Splice Bridge (`[FX]`)**
   * Fungsinya bukan menghasilkan nada sendiri, melainkan **jembatan antara aplikasi desktop Splice dengan Felix DAW** agar kamu bisa mencoba sample dari katalog Splice dengan tempo BPM yang otomatis mengikuti Felix DAW.
   * **Cara pakai**: Pasang Splice Bridge di track **Audio**, buka aplikasi Splice di PC, lalu tekan **Play (`Space`)** di Felix DAW. *(Felix DAW sudah mengirim sinyal `AudioPlayHead` BPM & posisi bar ke Splice Bridge secara real-time!)*
2. **Celemony Melodyne (`[FX]`)**
   * Fungsinya untuk **koreksi pitch (nada fals) pada rekaman vokal/instrumen** (mirip Flex Pitch di Logic Pro).
   * **Cara pakai**: Import file vokal/audio ke track **Audio** → Load **Melodyne** di track tersebut → klik **Open UI** → klik tombol **`Transfer`** di pojok kiri atas jendela Melodyne → tekan **Play (`Space`)** di Felix DAW. Begitu selesai diputar, gelombang nada ("blob") akan muncul di Melodyne dan bisa kamu geser naik-turun!

### Rekomendasi Plugin VST3 Gratis Kualitas Pro (Opsional)
Kalau kamu mau mencoba lebih banyak instrumen & efek pro di Felix DAW, install ke folder VST3 standar lalu klik **Scan VST3**:
* **Vital** (`[INST]`): Wavetable Synthesizer gratis setara Serum.
* **Surge XT** (`[INST]`): Synthesizer open-source super lengkap.
* **Spitfire LABS** (`[INST]`): Piano lembut, Strings, & instrumen akustik gratis.
* **Valhalla Supermassive** (`[FX]`): Reverb & Delay megah gratis.
* **TDR Nova** (`[FX]`): Dynamic EQ profesional gratis.

---

## Bagian 4: Dasar Mixing & Audio Engineering untuk Pemula

Mixing bukan ilmu sihir — intinya hanya membuat **semua suara terdengar jelas, seimbang, dan tidak saling menabrak**. Ikuti 5 langkah berurutan ini:

### 1. Gain Staging & Volume Balance (70% Hasil Mixing!)
Buka tab **Mixer Console** di panel bawah dan perhatikan **Peak Meter** (batang warna hijau-kuning-merah):
* **Hijau – Kuning** = Aman & bersih.
* **Merah terus-menerus (Clipping)** = Suara terlalu keras dan bisa pecah.
* **Aturan Emas**: Jangan naikin semua fader ke atas! Mulailah dengan **menurunkan** fader track yang terlalu dominan.
* Urutan menyeimbangkan volume yang paling mudah:
  1. **Kick & Snare (Drums)** sebagai pondasi ritme.
  2. **Bass** menyatu dengan Kick.
  3. **Chords / Pad** sebagai pengisi harmoni (jangan terlalu keras sampai menenggelamkan drum).
  4. **Lead Melodi / Vokal** paling depan dan paling jelas.

### 2. Panning (Kiri – Tengah – Kanan)
Bayangkan semua instrumen berdiri di panggung di depanmu:
* **Tengah (`C`)**: Kick, Snare, Bass, Vokal Utama — wajib di tengah agar lagu terasa kokoh.
* **Agak Kiri / Kanan (`L25` – `R50`)**: Hi-hat, perkusi, gitar ritem, synth pendamping. Hasilnya lagu langsung terasa jauh lebih lebar dan lega!

### 3. 3-Band EQ (Memberi "Ruang Frekuensi")
Setiap suara menempati wilayah frekuensi berbeda:
* **Low (`120 Hz`)** = dentuman bass / kick.
  * *Trik paling ampuh untuk pemula*: Kurangi **Low (`-3` sampai `-6 dB`)** pada track **Pad, Piano, Gitar, dan Vokal**! Ini langsung membuat lagu terdengar jauh lebih bersih karena tidak bertabrakan dengan Bass & Kick.
* **Mid (`1.2 kHz`)** = isi / karakter utama vokal, snare, melodi.
  * Kebanyakan Mid = suara seperti "kaleng/telepon". Kekurangan Mid = suara terdengar tipis/jauh.
* **High (`6 kHz`)** = kilau, kejernihan, desis hi-hat & udara vokal.
  * Angkat sedikit (`+1.5` hingga `+3 dB`) untuk kesan modern & jernih.

### 4. Compressor (Meratakan Keras-Pelannya Suara)
Bayangkan seorang teknisi yang otomatis menurunkan volume tiap kali suara melonjak terlalu keras:
* **Threshold (dB)**: Titik mulai bekerja. Misalnya `-16 dB` artinya suara yang lebih keras dari `-16 dB` akan ditekan.
* **Ratio**: Seberapa kuat tekanannya.
  * `2:1 – 3:1` = Lembut & natural (cocok untuk Vokal, Piano, Pad).
  * `4:1 – 6:1` = Padat & *punchy* (cocok untuk Drums & Bass).

### 5. Delay & Reverb (Memberi Ruang 3D)
* **Ping-Pong Delay**: Gema yang memantul kiri-kanan sesuai tempo lagu (`1/8` atau `Dotted 1/8`). Cocok untuk vokal, pluck lead, dan synth agar terasa hidup tanpa bikin keruh.
* **Studio Reverb**: Simulasi pantulan ruangan.
  * **Kesalahan paling umum pemula**: Reverb terlalu besar (`Mix > 40%`) atau dipasang di Bass/Kick → suara jadi "mendem" dan jauh. Jaga `Mix` di kisaran **`12% – 28%`** saja!

*(Tip cepat di Felix DAW: Coba dropdown **✨ Terapkan Preset Mixing Cepat...** di panel Inspector kiri untuk langsung mendengar contoh setelan `Punchy Drums`, `Tight Warm Bass`, `Dreamy Wide Space`, atau `Crisp Vocal`!)*

---

## Ringkasan Shortcut Keyboard
| Tombol | Fungsi |
| :--- | :--- |
| `Space` | Play / Stop |
| `L` | Nyala / Matikan Loop |
| `M` | Nyala / Matikan Metronome |
| `Ctrl + Z` / `Ctrl + Y` | Undo / Redo |
| `A–;` & `W–P` | Mainkan Virtual MIDI Keyboard (saat `Keys` aktif) |
| `Z` / `X` | Turunkan / Naikkan Oktaf Virtual Keyboard |
| `Double-Click Lane` | Buat MIDI Clip baru / Import Audio |
| `Klik Kanan Note` | Hapus note di Piano Roll |
| `Ctrl + Scroll` | Zoom Horizontal Timeline / Piano Roll |

---

## Bagian 5: Menghubungkan Digital Mixer Universal & Rekam Multitrack Live

Felix DAW v0.3 mendukung **ASIO + WASAPI hingga 64×64 channel**, sehingga bisa langsung dipakai merekam multitrack dari **berbagai tipe digital mixer & audio interface**:
* **Allen & Heath**: SQ-5 / SQ-6 / SQ-7 (32×32 @ 48/96 kHz), Qu-16/24/32, CQ-18T/20B, Avantis
* **Behringer / Midas**: X32 / M32 (32×32), Wing (48×48), XR18 / MR18 (18×18)
* **Yamaha**: TF1 / TF3 / TF5 (34×34), DM3, QL / CL, MG-XU
* **PreSonus StudioLive**, **Soundcraft Ui24R / Si Impact**, **Zoom LiveTrak**, **Focusrite Scarlett**, **Audient**, **MOTU**, **RME**, dll.

### Langkah Rekam Sesi Musik Live (Multitrack):
1. **Install Driver ASIO Resmi Mixer** di Windows (misalnya *Allen & Heath SQ Windows Driver*, *Behringer X-USB Driver*, *Yamaha Steinberg USB Driver*), lalu sambungkan kabel **USB-B** dari mixer ke PC.
2. **Buka Menu `Mixer I/O`** di bar atas Felix DAW → pilih **Driver Type: `ASIO`** → pilih nama mixer Anda → samakan **Sample Rate** (`48 kHz` atau `96 kHz` sesuai pengaturan di mixer) → klik **`Apply & Buka Semua Channel`**.
3. **Cek Monitor Sinyal Real-Time**: Di bagian tengah jendela `Mixer I/O`, bar hijau **Ch 1..32** akan langsung menyala begitu ada mic atau alat musik berbunyi dari mixer!
4. **Pilih Template 1-Klik**: Klik **8-Ch**, **16-Ch**, atau **32-Ch Full Digital Console** — semua track langsung dibuat, diberi nama instrumen, di-patch ke `In 1..32`, dan di-Arm (`R`) otomatis!
5. **Mulai Rekam**: Tekan tombol **Record (●)** di bar atas! Felix DAW merekam semua track secara bersamaan ke file **24-bit WAV terpisah** di `D:\Felix_DAW\recordings\Session_...\` menggunakan *background disk writer* tanpa glitch.
6. **Stop**: Begitu tekan **Stop**, semua rekaman multitrack otomatis muncul beserta waveform-nya di Arrangement Timeline — siap langsung di-mixing atau dikirim balik ke mixer untuk **Virtual Soundcheck** lewat dropdown `Output Bus → Direct Out Ch 1..32`!

---

## Bagian 6: Fitur Hybrid v0.4 — Ableton Session View, Automation Curves & USB MIDI

### 1. Ableton-Style Hybrid Session View (`Tab`)
* Tekan tombol **`Tab`** (atau klik tab **`Session`** di bar atas) untuk beralih instan antara **Arrangement Timeline** dan **Session Clip Launcher**!
* Klik **`▶`** pada kotak clip mana saja untuk *jamming* loop secara instan, atau klik **`▶ 1. Intro / 2. Full Groove / 3. Breakdown`** di kolom kanan (**SCENES**) untuk menjalankan satu baris penuh bersamaan!
* Klik tombol panah **`→`** di kartu clip untuk langsung mengirim (*stamp*) loop favoritmu ke Arrangement Timeline, lalu klik **`Back to Arrangement`** untuk kembali ke mode timeline linear.

### 2. Automation Curves (Volume, Pan, Filter Cutoff, Reverb)
* Di **Arrangement Timeline**, klik tombol **`Automation`** lalu pilih parameter (`Synth Cutoff Hz`, `Volume dB`, `Pan L/R`, atau `Reverb Mix`).
* **Klik kiri** pada lane track untuk menambah titik kurva, **seret titik** naik-turun/kiri-kanan untuk membentuk efek *sweep* atau *fade-in/out*, dan **klik kanan titik** untuk menghapusnya.
* *(Starter project sudah dilengkapi contoh kurva Filter Cutoff Sweep di track **Neon Pad Chords**!)*

### 3. Rekam Live MIDI (Keyboard PC / USB MIDI Controller)
* Colokkan keyboard MIDI USB (atau aktifkan tombol **`Keys`**), klik **Arm (`R`)** pada track MIDI/Drum, lalu tekan **Record (`●`)** — semua nada yang kamu mainkan akan otomatis terekam menjadi clip MIDI baru di Timeline!
