# Template Laporan Pengujian Lapangan Walkie-Talkie ESP32

Gunakan template ini untuk mencatat hasil uji `t05_espnow_ping`, `t06_udp_ping`, dan firmware utama (`t08` ESP-NOW & `t09` Wi-Fi UDP).

---

## 1. Informasi Sesi Uji

- **Tanggal / Waktu:**
- **Lokasi LOS (Ruang Terbuka):**
- **Lokasi NLOS (Terhalang Tembok/Gedung):**
- **Versi Core Arduino ESP32:** `3.x.x`
- **Konfigurasi Audio:** `16 kHz`, `16-bit PCM mono`, `120 sampel/paket` (`240 B payload`, `8 B header`)
- **Sumber Wi-Fi Mode UDP:** *(Hotspot HP / Router + posisi: di tengah / menempel di Unit A)*
- **Tegangan Baterai Awal:** Unit A = `___ V`, Unit B = `___ V`

---

## 2. Checklist Pengujian Tahap Awal (Hardware)

| Tahap | Sketch | Unit A | Unit B | Catatan |
| :---: | :--- | :---: | :---: | :--- |
| t01 | `t01_button_led` | [ ] Lulus | [ ] Lulus | |
| t02 | `t02_mic_level` | [ ] Lulus | [ ] Lulus | Nilai `MIC_SHIFT` = `___`, slot = `LEFT/RIGHT` |
| t03 | `t03_speaker_tone` | [ ] Lulus | [ ] Lulus | `PLAYBACK_VOLUME` aman = `___` |
| t04 | `t04_local_loopback` | [ ] Lulus | [ ] Lulus | |
| t07 | Firmware mode `LOOPBACK` | [ ] Lulus | [ ] Lulus | |

---

## 3. Data Benchmark Link & Kualitas Audio

### A. Kondisi LOS (Line of Sight / Ruang Terbuka)

| Jarak (m) | Mode | PDR (%) | RTT Avg (ms) | RTT p95 (ms) | RSSI Avg (dBm) | Audio Loss (%) | Underrun | MOS (1–5) | Keterangan |
| :---: | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| 1 | ESP-NOW | | | | | | | | |
| 1 | UDP | | | | | | | | |
| 5 | ESP-NOW | | | | | | | | |
| 5 | UDP | | | | | | | | |
| 10 | ESP-NOW | | | | | | | | |
| 10 | UDP | | | | | | | | |
| 20 | ESP-NOW | | | | | | | | |
| 20 | UDP | | | | | | | | |
| 30 | ESP-NOW | | | | | | | | |
| 30 | UDP | | | | | | | | |
| 50 | ESP-NOW | | | | | | | | |
| 50 | UDP | | | | | | | | |
| 75 | ESP-NOW | | | | | | | | |
| 75 | UDP | | | | | | | | |
| 100 | ESP-NOW | | | | | | | | |
| 100 | UDP | | | | | | | | |

### B. Kondisi NLOS (Non-Line of Sight / Terhalang Dinding)

| Jarak / Hambatan | Mode | PDR (%) | RTT Avg (ms) | RTT p95 (ms) | RSSI Avg (dBm) | Audio Loss (%) | Underrun | MOS (1–5) | Keterangan |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| 5 m (1 tembok) | ESP-NOW | | | | | | | | |
| 5 m (1 tembok) | UDP | | | | | | | | |
| 10 m (1 tembok) | ESP-NOW | | | | | | | | |
| 10 m (1 tembok) | UDP | | | | | | | | |
| 20 m (2 tembok) | ESP-NOW | | | | | | | | |
| 20 m (2 tembok) | UDP | | | | | | | | |
| 30 m (2+ tembok) | ESP-NOW | | | | | | | | |
| 30 m (2+ tembok) | UDP | | | | | | | | |

---

## 4. Validasi Latensi End-to-End (Uji Tepuk Tangan)

- **Estimasi teoritis:** `RTT/2 + (JITTER_PREBUFFER × 7,5 ms) + buffering DMA`
- **Pengukuran Audacity (selisih puncak tepuk tangan langsung vs keluar di speaker):**
  - Mode ESP-NOW (jarak 5 m): `___ ms`
  - Mode Wi-Fi UDP (jarak 5 m): `___ ms`

---

## 5. Penilaian MOS (Mean Opinion Score)

Skala penilaian subjektif oleh 5 pendengar dengan 10 kalimat uji standar:
- **5 — Excellent:** Suara sangat jernih, tanpa gangguan.
- **4 — Good:** Jelas dipahami, ada sedikit noise/artefak ringan.
- **3 — Fair:** Masih dapat dipahami, terdengar putus-putus ringan atau agak serak.
- **2 — Poor:** Sulit dipahami, banyak bagian hilang.
- **1 — Bad:** Tidak dapat dipahami / putus total.

| Jarak & Kondisi | Mode | P1 | P2 | P3 | P4 | P5 | Rata-rata MOS |
| :--- | :--- | :-: | :-: | :-: | :-: | :-: | :-: |
| 10 m LOS | ESP-NOW | | | | | | |
| 10 m LOS | UDP | | | | | | |
| 30 m LOS | ESP-NOW | | | | | | |
| 30 m LOS | UDP | | | | | | |
| 10 m NLOS | ESP-NOW | | | | | | |
| 10 m NLOS | UDP | | | | | | |

---

## 6. Perintah Rekam & Analisis Otomatis

```bash
# 1. Rekam sesi uji ping atau firmware utama dari Serial port (ganti COM3 sesuai PC)
python tools/serial_logger.py --port COM3 --mode ESPNOW --distance 10 --condition LOS --out logs/espnow_10m_los.csv

# 2. Analisis semua CSV di folder logs/ dan buat grafik perbandingan
python tools/analyze_results.py --input-dir logs --output-dir results
```
