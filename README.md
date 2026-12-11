# Walkie-Talkie ESP32 (Wi-Fi UDP & ESP-NOW)

Proyek mata kuliah **Mikrokontroler dan IoT** — Kelompok 3, Kelas 3A-TNK, D4 Teknik Telekomunikasi, Politeknik Negeri Bandung (2026).

Sistem walkie-talkie *half-duplex* berbasis dua perangkat **ESP32** menggunakan mikrofon I2S **INMP441**, amplifier I2S **MAX98357A**, tombol *Push-to-Talk* (PTT), dan dua mode komunikasi nirkabel yang dapat dipilih tanpa upload ulang: **ESP-NOW** (langsung antar-perangkat) dan **Wi-Fi UDP** (melalui jaringan lokal/hotspot).

---

## Struktur Direktori

```text
WiFi_Walie-Talkie/
├── PPT_Proposal/                 # Proposal (.docx) dan presentasi (.pptx)
├── docs/
│   ├── pinout.md                 # Pinout final, skema catu daya, dan catatan wiring
│   ├── wiring_diagram.html       # Diagram wiring interaktif lengkap (buka di browser)
│   └── test_report_template.md   # Template tabel uji lapangan (PDR, RTT, RSSI, MOS)
├── firmware/
│   └── walkie_talkie/            # Firmware utama (1 kode untuk kedua unit)
├── tests/                        # Sketch pengujian bertahap sebelum integrasi
│   ├── t01_button_led/           # Uji tombol PTT, Vol+/Vol-, debounce, LED, & catu daya
│   ├── t02_mic_level/            # Uji INMP441 via Serial Plotter (RMS & peak)
│   ├── t03_speaker_tone/         # Uji MAX98357A + speaker (sinus 440 Hz, 1 kHz, sweep)
│   ├── t04_local_loopback/       # Uji jalur mic → speaker pada 1 board (tahan PTT)
│   ├── t05_espnow_ping/          # Benchmark ESP-NOW (1000 paket: PDR, RTT, RSSI)
│   └── t06_udp_ping/             # Benchmark Wi-Fi UDP (1000 paket: PDR, RTT, RSSI)
├── simulation/
│   └── wokwi/                    # Simulasi logika half-duplex PTT 2-ESP32 via UART
└── tools/
    ├── requirements.txt          # Dependensi Python (pyserial, matplotlib)
    ├── serial_logger.py          # Rekam output Serial CSV ke file log
    └── analyze_results.py        # Hitung metrik & buat grafik perbandingan
```

---

## Prasyarat Toolchain

- **Arduino IDE 2.x** (disarankan ≥ 2.3.x) dengan **VS Code** opsional sebagai editor.
- **Board Package:** `esp32` by **Espressif Systems** versi **3.x** (diuji kompatibel untuk 3.0.x – 3.3.x / ESP-IDF 5.x).
  - *Boards Manager URL:* `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
  - *Board:* `ESP32 Dev Module`
- **Python 3.9+** (opsional, untuk skrip logging & grafik di folder `tools/`):
  ```bash
  pip install -r tools/requirements.txt
  ```

---

## Ringkasan Pinout Final

Detail lengkap & catu daya baterai 18650 lihat [docs/pinout.md](docs/pinout.md).

| Modul | Pin | GPIO ESP32 | Catatan |
| :--- | :--- | :---: | :--- |
| **INMP441** (I2S0 RX) | SCK / WS / SD | `33` / `25` / `32` | `VDD` wajib `3V3`, `L/R` ke `GND` |
| **MAX98357A** (I2S1 TX) | BCLK / LRC / DIN | `27` / `26` / `14` | `GAIN` ke `VIN` (3 dB) untuk speaker 0,25 W |
| **Push Button PTT** | Kaki 1 / Kaki 2 | `13` / `GND` | `INPUT_PULLUP` (aktif LOW) |
| **Push Button Vol+** | Kaki 1 / Kaki 2 | `19` / `GND` | `INPUT_PULLUP` (aktif LOW), naik `+0,05` |
| **Push Button Vol-** | Kaki 1 / Kaki 2 | `21` / `GND` | `INPUT_PULLUP` (aktif LOW), turun `-0,05` |
| **LED TX (onboard)** | — | `2` | Menyala saat TX; kedip cepat saat channel sibuk |
| **LED RX (opsional)** | Anoda via 330 Ω | `4` | Set `-1` di `config.h` jika tidak dipasang |

---

## Urutan Pengujian yang Disarankan

1. **Rakit di breadboard** mengikuti [docs/pinout.md](docs/pinout.md).
2. **Uji komponen satu per satu** pada masing-masing board:
   - `tests/t01_button_led` → cek tombol PTT, Vol+/Vol-, & kestabilan baterai.
   - `tests/t02_mic_level` → cek grafik suara di *Serial Plotter* (115200 baud).
   - `tests/t03_speaker_tone` → cek suara speaker jernih tanpa distorsi.
   - `tests/t04_local_loopback` → tahan PTT dan bicara, pastikan suara keluar di speaker.
3. **Uji link nirkabel** menggunakan 2 board:
   - `tests/t05_espnow_ping` → kirim perintah `s` di Serial Monitor salah satu unit untuk menjalankan uji 1000 paket ESP-NOW.
   - `tests/t06_udp_ping` → samakan `WIFI_SSID` & `WIFI_PASS`, lalu kirim `s` di Serial Monitor untuk uji 1000 paket UDP.
4. **Upload firmware utama** (`firmware/walkie_talkie/walkie_talkie.ino`):
   - Uji awal pada 1 board: ubah sementara `DEFAULT_TRANSPORT` di `config.h` ke `TRANSPORT_LOOPBACK` (tahap t07).
   - Kembalikan ke `TRANSPORT_ESPNOW`, lalu upload ke **kedua unit** (kode identik, tidak perlu hard-code MAC/IP).
5. **Cara ganti mode di lapangan (tanpa upload ulang):**
   - Tekan dan **tahan tombol PTT selama 3 detik saat menyalakan/reset ESP32** (atau ketik `m` di Serial Monitor) untuk berpindah antara **ESP-NOW** dan **Wi-Fi UDP**. Pilihan tersimpan di memori NVS.

---

## Perintah Serial Monitor (Firmware Utama, 115200 baud)

| Perintah | Fungsi |
| :--- | :--- |
| `m` | Ganti mode transport (`ESPNOW` ↔ `UDP`) lalu restart |
| `l` | Masuk mode `LOOPBACK` sementara (uji 1 board) |
| `p` | Kirim 1 paket `PING` ke peer dan tampilkan RTT |
| `r` | Reset counter statistik |
| `?` | Tampilkan status mode, ID unit, status peer, dan bantuan |
