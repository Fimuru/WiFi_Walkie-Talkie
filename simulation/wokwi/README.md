# Simulasi Logika Walkie-Talkie di Wokwi

Folder ini berisi simulasi **state machine half-duplex PTT**, format header paket `8 B + 240 B`, penolakan transmisi saat channel sibuk (*busy*), dan pergantian mode `ESPNOW ↔ UDP` menggunakan **Wokwi**.

## Cara Menjalankan di Wokwi Web (Gratis)
1. Buka [wokwi.com/projects/new/esp32](https://wokwi.com/projects/new/esp32).
2. Salin isi `sketch.ino` ke tab `sketch.ino` di Wokwi.
3. Salin isi `diagram.json` ke tab `diagram.json` di Wokwi.
4. Klik tombol **Play (Start Simulation)**.

## Skenario Uji di Simulasi
1. **Tekan & tahan tombol MERAH (PTT Lokal, GPIO 13):** LED merah menyala, Serial menampilkan pengiriman `PKT_PTT_START`, `PKT_AUDIO` (240 B), lalu `PKT_PTT_END x3` saat dilepas.
2. **Tekan & tahan tombol BIRU (Simulasi Peer TX, GPIO 18):** LED hijau menyala (mode `RX`), Serial menerima paket audio dari peer.
3. **Uji Half-Duplex (Anti-Tabrakan):** Tahan tombol BIRU, lalu coba tekan tombol MERAH → LED merah berkedip cepat, buzzer berbunyi rendah, dan Serial mencetak `Channel sibuk (RX)! PTT ditolak.`
4. **Ganti Mode:** Ketik `m` di Serial Monitor Wokwi untuk berpindah antara `ESPNOW` dan `UDP`.

> Untuk pengujian mikrofon **INMP441**, amplifier **MAX98357A**, dan radio **ESP-NOW / Wi-Fi UDP** secara nyata, lanjutkan ke sketch `tests/t02` – `tests/t06` di perangkat keras ESP32 asli.
