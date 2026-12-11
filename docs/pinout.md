# Panduan Pinout Final & Rangkaian Catu Daya

Dokumen ini menjadi acuan tunggal untuk **Schematic Diagram**, **Pictorial Diagram**, dan **Firmware** agar tidak ada perbedaan pin antar-dokumen.

Semua GPIO di bawah aman dipakai bersamaan dengan Wi-Fi dan ESP-NOW, tidak memakai pin flash internal (`GPIO 6–11`), tidak memakai *strapping pin* sensitif (`GPIO 0, 2, 5, 12, 15` kecuali LED on-board `GPIO 2` sebagai output), dan tersedia di board **ESP32-DevKitC (38-pin)** maupun **DOIT ESP32 DevKit V1 (30-pin)**.

---

## 1. Tabel Koneksi Pin ESP32

### A. Mikrofon I2S — INMP441 (`I2S_NUM_0`, RX)
| Pin INMP441 | Koneksi ke ESP32 | Keterangan |
| :--- | :--- | :--- |
| **VDD** | `3V3` | **Wajib 3,3 V** (batas maks. datasheet 3,6 V — jangan ke 5 V) |
| **GND** | `GND` | Ground bersama |
| **L/R** | `GND` | Memilih *Left Channel* (cocok dengan `I2S_STD_SLOT_LEFT`) |
| **SCK** | `GPIO 33` | Bit Clock (BCLK) |
| **WS** | `GPIO 25` | Word Select (LRCLK) |
| **SD** | `GPIO 32` | Serial Data dari mikrofon ke ESP32 |

> **Catatan slot mono ESP32:** Jika pada uji `t02_mic_level` pembacaan selalu `0` padahal wiring sudah benar, ubah `MIC_I2S_SLOT` di `config.h` dari `I2S_STD_SLOT_LEFT` ke `I2S_STD_SLOT_RIGHT` (atau pindahkan pin `L/R` INMP441 ke `3V3`).

### B. Amplifier I2S — MAX98357A (`I2S_NUM_1`, TX)
| Pin MAX98357A | Koneksi | Keterangan |
| :--- | :--- | :--- |
| **VIN / VDD** | `5V` (dari boost) | Mendukung 2,5–5,5 V; 5 V memberi ruang dinamis stabil |
| **GND** | `GND` | Ground bersama |
| **BCLK** | `GPIO 27` | Bit Clock |
| **LRC / LRCLK** | `GPIO 26` | Left/Right Clock |
| **DIN** | `GPIO 14` | Serial Data dari ESP32 ke amplifier |
| **GAIN** | Hubungkan ke `VIN` | Mengatur gain **3 dB** (paling aman untuk speaker 0,25 W 8 Ω; jika dibiarkan mengambang = 9 dB) |
| **SD** | Tidak disambung *(modul breakout)* | Modul breakout sudah memiliki pull-up internal. **Jika memakai IC mentah (`MAX98357AETE+T`) di skematik**, hubungkan `SD_MODE#` (pin 4) ke `VDD` melalui resistor pull-up |
| **OUT+ / OUT-** | Speaker `0,25 W 8 Ω` | Sambungkan langsung ke terminal `+` dan `-` speaker |

### C. Push Button (PTT, Vol+, Vol-) & Indikator LED
| Komponen | Koneksi | Keterangan |
| :--- | :--- | :--- |
| **Push Button PTT (kaki 1 / kaki 2)** | `GPIO 13` / `GND` | Internal `INPUT_PULLUP` (aktif `LOW`); tahan 3 dtk saat boot untuk ganti ESP-NOW ↔ UDP |
| **Push Button Vol+ (kaki 1 / kaki 2)** | `GPIO 19` / `GND` | Internal `INPUT_PULLUP` (aktif `LOW`); naikkan volume `+0,05` (maks. `0,60`) |
| **Push Button Vol- (kaki 1 / kaki 2)** | `GPIO 21` / `GND` | Internal `INPUT_PULLUP` (aktif `LOW`); turunkan volume `-0,05` (min. `0,05`) |
| **LED TX (on-board)** | `GPIO 2` | Menyala solid saat TX; berkedip cepat jika menekan PTT saat channel sibuk |
| **LED RX (opsional)** | `GPIO 4` → resistor `330 Ω` → LED → `GND` | Menyala saat menerima audio; atur `PIN_LED_RX -1` di `config.h` jika tidak dipasang |

---

## 2. Rangkaian Catu Daya Baterai 18650 (Revisi Wajib)

Jangan menghubungkan baterai Li-ion 18650 (`3,0–4,2 V`) langsung ke pin `5V`/`VIN` ESP32 DevKit karena regulator AMS1117-3.3 membutuhkan tegangan input minimal ~4,5 V. Suplai 3,7 V langsung sering memicu *brownout reset* ketika Wi-Fi/ESP-NOW memancar.

```text
[Baterai 18650 3,7 V]
        │
        ▼ (B+ / B-)
[Modul TP4056 + Proteksi DW01A]   ← Port USB untuk isi ulang baterai
        │
        ▼ (OUT+ / OUT-)
  [Saklar ON/OFF]
        │
        ▼ (IN+ / IN-)
[MT3608 Boost Converter]          ← Setel trimpot ke 5,0 V SEBELUM dipasang ke ESP32!
        │
        ├── Kapasitor elektrolit 470 µF / 10 V (paralel antara 5V dan GND, dekat ESP32)
        ├── Pin 5V (VIN) & GND ESP32
        └── Pin VIN & GND MAX98357A
```

### Checklist Sebelum Menyalakan Pertama Kali
1. Ukur output **MT3608** dengan multimeter dan putar trimpot sampai terbaca **5,00 V** sebelum kabel dihubungkan ke ESP32.
2. Pastikan **INMP441 `VDD`** masuk ke pin **`3V3`** ESP32, **bukan** ke rel `5V`.
3. Pastikan semua **GND** (baterai/boost, ESP32, INMP441, MAX98357A, push button) terhubung pada satu jalur ground bersama.
4. Saat memprogram lewat USB laptop, matikan saklar baterai terlebih dahulu agar suplai USB dan boost converter tidak saling bentrok.
