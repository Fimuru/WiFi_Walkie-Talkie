#pragma once

#include <stdint.h>
#include <driver/i2s_std.h>

// ---------- MODE TRANSPORT ----------
enum TransportMode : uint8_t {
  TRANSPORT_ESPNOW   = 0,
  TRANSPORT_UDP      = 1,
  TRANSPORT_LOOPBACK = 2
};

// ---------- PINOUT FINAL (ESP32 30-pin & 38-pin) ----------
#define PIN_MIC_SCK   33
#define PIN_MIC_WS    25
#define PIN_MIC_SD    32

#define PIN_AMP_BCLK  27
#define PIN_AMP_LRC   26
#define PIN_AMP_DIN   14

#define PIN_PTT       13
#define PIN_VOL_UP    19
#define PIN_VOL_DOWN  21
#define PIN_LED_TX     2
#define PIN_LED_RX     4   // Set -1 jika LED RX eksternal tidak dipasang

// ---------- AUDIO ----------
// Ganti ke 8000 jika ESP-NOW kewalahan di lingkungan ramai 2.4 GHz
#define SAMPLE_RATE         16000
#define SAMPLES_PER_PACKET  120      // 7.5 ms @ 16 kHz = 240 byte payload PCM 16-bit
#define MIC_I2S_SLOT        I2S_STD_SLOT_LEFT  // Ganti ke I2S_STD_SLOT_RIGHT jika mic membaca 0
#define MIC_SHIFT           14       // int32 -> int16 (makin kecil = makin keras)
#define PLAYBACK_VOLUME     0.35f    // Dibatasi agar aman untuk speaker 0.25 W 8 Ohm
#define MIN_SAFE_VOLUME     0.05f
#define MAX_SAFE_VOLUME     0.60f
#define VOLUME_STEP         0.05f
#define JITTER_PREBUFFER    3        // Jumlah paket tunggu sebelum mulai playback (22.5 ms)
#define JITTER_CAPACITY     16       // Kapasitas total jitter buffer (120 ms)

// ---------- JARINGAN ----------
#define ESPNOW_CHANNEL      1
#define WIFI_SSID           "WalkieNet"
#define WIFI_PASS           "walkie123"
#define UDP_PORT            4210
#define RX_TIMEOUT_MS       300
#define HELLO_INTERVAL_MS   1000

// ---------- PTT ----------
#define PTT_DEBOUNCE_MS     25
#define PTT_MODE_HOLD_MS    3000     // Tahan PTT 3 detik saat boot untuk ganti ESP-NOW <-> UDP

// ---------- DEBUG & DEFAULT ----------
#define STATS_INTERVAL_MS   1000
#define DEFAULT_TRANSPORT   TRANSPORT_ESPNOW
