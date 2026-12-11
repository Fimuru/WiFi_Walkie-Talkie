/*
 * walkie_talkie.ino
 * Firmware Utama Walkie-Talkie Half-Duplex ESP32 (ESP-NOW & Wi-Fi UDP)
 * Kelompok 3 - 3A-TNK - D4 Teknik Telekomunikasi POLBAN
 *
 * Toolchain: Arduino IDE 2.x + esp32 core by Espressif v3.x (ESP-IDF 5.x)
 * Upload kode yang SAMA ke kedua unit ESP32 (auto-discovery peer via HELLO).
 *
 * Ganti mode ESP-NOW <-> UDP tanpa upload ulang:
 *   - Tahan tombol PTT selama 3 detik saat menyalakan/reset ESP32, ATAU
 *   - Ketik 'm' di Serial Monitor (115200 baud).
 */

#include <Arduino.h>
#include <esp_mac.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "config.h"
#include "audio_packet.h"
#include "audio_in.h"
#include "audio_out.h"
#include "jitter_buffer.h"
#include "transport.h"
#include "transport_espnow.h"
#include "transport_udp.h"
#include "transport_loopback.h"
#include "ptt.h"
#include "mode_store.h"
#include "stats.h"

enum DeviceState : uint8_t {
  STATE_IDLE = 0,
  STATE_TX   = 1,
  STATE_RX   = 2
};

static const char* stateName(DeviceState s) {
  switch (s) {
    case STATE_IDLE: return "IDLE";
    case STATE_TX:   return "TX";
    case STATE_RX:   return "RX";
    default:         return "?";
  }
}

static AudioIn           audioIn;
static JitterBuffer      jitterBuf;
static AudioOut          audioOut;
static PttButton         ptt;
static PttButton         btnVolUp;
static PttButton         btnVolDown;
static Stats             stats;

static TransportEspNow   trEspNow;
static TransportUdp      trUdp;
static TransportLoopback trLoopback;
static Transport*        transport = nullptr;

static TransportMode     activeMode = DEFAULT_TRANSPORT;
static uint16_t          myId       = 0;

static portMUX_TYPE      stateMux   = portMUX_INITIALIZER_UNLOCKED;
static volatile DeviceState devState = STATE_IDLE;
static volatile uint32_t lastRxMs    = 0;
static uint16_t          txSeq       = 0;
static uint32_t          lastStatMs  = 0;
static uint32_t          busyBlinkUntilMs = 0;

static void sendControlPacket(PacketType type, uint16_t seq, int repeatCount) {
  if (!transport) return;
  PacketHeader hdr = {};
  hdr.magic     = PKT_MAGIC;
  hdr.type      = (uint8_t)type;
  hdr.seq       = seq;
  hdr.sender_id = myId;
  hdr.len       = 0;
  for (int i = 0; i < repeatCount; i++) {
    transport->send((const uint8_t*)&hdr, sizeof(hdr));
    if (repeatCount > 1) delay(2);
  }
}

static void sendSinglePing() {
  if (!transport) return;
  struct __attribute__((packed)) {
    PacketHeader hdr;
    PingPayload  pl;
  } pkt = {};
  pkt.hdr.magic     = PKT_MAGIC;
  pkt.hdr.type      = PKT_PING;
  pkt.hdr.seq       = ++txSeq;
  pkt.hdr.sender_id = myId;
  pkt.hdr.len       = sizeof(PingPayload);
  pkt.pl.tx_us      = esp_timer_get_time();
  bool ok = transport->send((const uint8_t*)&pkt, sizeof(pkt));
  Serial.printf("[PING] dikirim seq=%u (%s)\n", pkt.hdr.seq, ok ? "OK" : "FAIL");
}

static void onPacketReceived(const uint8_t* data, size_t len, int8_t rssi) {
  if (!data || len < sizeof(PacketHeader)) return;
  const PacketHeader* h = (const PacketHeader*)data;
  if (h->magic != PKT_MAGIC) return;
  if (activeMode != TRANSPORT_LOOPBACK && h->sender_id == myId) return;

  switch (h->type) {
    case PKT_HELLO:
      break;

    case PKT_PTT_START:
      // Abaikan RX jika sedang TX (kecuali mode loopback)
      if (devState == STATE_TX && activeMode != TRANSPORT_LOOPBACK) return;
      jitterBuf.reset();
      stats.beginTalk(h->seq);
      portENTER_CRITICAL(&stateMux);
      if (activeMode != TRANSPORT_LOOPBACK) {
        devState = STATE_RX;
      }
      lastRxMs = millis();
      portEXIT_CRITICAL(&stateMux);
      break;

    case PKT_AUDIO: {
      if (devState == STATE_TX && activeMode != TRANSPORT_LOOPBACK) return;
      const size_t payloadLen = h->len;
      if (payloadLen == 0 || sizeof(PacketHeader) + payloadLen > len) return;

      stats.onRxAudio(h->seq, rssi);
      jitterBuf.push(data + sizeof(PacketHeader), payloadLen);
      portENTER_CRITICAL(&stateMux);
      if (activeMode != TRANSPORT_LOOPBACK) {
        devState = STATE_RX;
      }
      lastRxMs = millis();
      portEXIT_CRITICAL(&stateMux);
      break;
    }

    case PKT_PTT_END:
      jitterBuf.markEnd();
      break;

    case PKT_PING:
      if (len >= sizeof(PacketHeader) + sizeof(PingPayload) && transport) {
        struct __attribute__((packed)) {
          PacketHeader hdr;
          PingPayload  pl;
        } pong;
        memcpy(&pong, data, sizeof(pong));
        pong.hdr.type      = PKT_PONG;
        pong.hdr.sender_id = myId;
        transport->send((const uint8_t*)&pong, sizeof(pong));
      }
      break;

    case PKT_PONG:
      if (len >= sizeof(PacketHeader) + sizeof(PingPayload)) {
        PingPayload pl;
        memcpy(&pl, data + sizeof(PacketHeader), sizeof(pl));
        float rttMs = (float)(esp_timer_get_time() - pl.tx_us) / 1000.0f;
        Serial.printf("[PONG] seq=%u RTT=%.2f ms RSSI=%d dBm\n",
                      h->seq, rttMs, (int)rssi);
      }
      break;

    default:
      break;
  }
}

static void txTaskFunc(void* arg) {
  (void)arg;
  AudioPacket pkt;
  int16_t samples[SAMPLES_PER_PACKET];

  while (true) {
    if (devState != STATE_TX || !transport) {
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }

    if (!audioIn.readFrame(samples, SAMPLES_PER_PACKET)) {
      continue;
    }

    if (devState != STATE_TX) {
      continue;
    }

    pkt.hdr.magic     = PKT_MAGIC;
    pkt.hdr.type      = PKT_AUDIO;
    pkt.hdr.seq       = ++txSeq;
    pkt.hdr.sender_id = myId;
    pkt.hdr.len       = sizeof(samples);
    memcpy(pkt.payload, samples, sizeof(samples));

    bool ok = transport->send((const uint8_t*)&pkt, sizeof(PacketHeader) + pkt.hdr.len);
    stats.onTxPacket(ok);
  }
}

static void updateLeds() {
  const uint32_t now = millis();
  if (now < busyBlinkUntilMs) {
    digitalWrite(PIN_LED_TX, ((now / 70) % 2 == 0) ? HIGH : LOW);
  } else {
    digitalWrite(PIN_LED_TX, (devState == STATE_TX) ? HIGH : LOW);
  }

  if (PIN_LED_RX >= 0) {
    const bool rxActive = (devState == STATE_RX) ||
                          (activeMode == TRANSPORT_LOOPBACK && devState == STATE_TX);
    digitalWrite(PIN_LED_RX, rxActive ? HIGH : LOW);
  }
}

static void printStatus() {
  Serial.println("\n--- STATUS WALKIE-TALKIE ---");
  Serial.printf("Mode      : %s\n", ModeStore::modeName(activeMode));
  Serial.printf("Unit ID   : 0x%04X\n", myId);
  Serial.printf("State     : %s\n", stateName(devState));
  Serial.printf("Peer      : %s\n", (transport && transport->hasPeer()) ? "TERDETEKSI" : "MENCARI...");
  Serial.printf("Audio     : %d Hz, %d sampel/paket, MIC_SHIFT=%d, VOL=%.2f\n",
                SAMPLE_RATE, SAMPLES_PER_PACKET, audioIn.getShift(), audioOut.getVolume());
  Serial.println("Perintah  : [m] ganti ESPNOW/UDP & restart | [l] mode loopback | [p] ping | [r] reset stats");
  Serial.println("            ['[' / ']'] gain mic | ['-' / '+'] / Vol-/+ (GPIO 21/19) volume | [?] status\n");
}

static void adjustVolume(float delta) {
  audioOut.setVolume(audioOut.getVolume() + delta);
  Serial.printf("VOLUME=%.2f\n", audioOut.getVolume());
}

static void handleSerialCommands() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    switch (c) {
      case 'm':
      case 'M': {
        TransportMode next = ModeStore::toggleWireless(activeMode);
        ModeStore::save(next);
        Serial.printf("Mode diubah ke %s, me-restart...\n", ModeStore::modeName(next));
        delay(200);
        ESP.restart();
        break;
      }
      case 'l':
      case 'L':
        if (devState == STATE_IDLE) {
          activeMode = TRANSPORT_LOOPBACK;
          transport  = &trLoopback;
          trLoopback.begin(myId, onPacketReceived);
          stats.reset();
        } else {
          Serial.println("Tunggu sampai IDLE sebelum masuk mode LOOPBACK.");
        }
        break;
      case 'p':
      case 'P':
        sendSinglePing();
        break;
      case 'r':
      case 'R':
        stats.reset();
        if (transport) transport->resetTxFailCount();
        Serial.println("Statistik direset.");
        break;
      case '[':
        audioIn.setShift(audioIn.getShift() - 1);
        Serial.printf("MIC_SHIFT=%d\n", audioIn.getShift());
        break;
      case ']':
        audioIn.setShift(audioIn.getShift() + 1);
        Serial.printf("MIC_SHIFT=%d\n", audioIn.getShift());
        break;
      case '+':
        adjustVolume(VOLUME_STEP);
        break;
      case '-':
        adjustVolume(-VOLUME_STEP);
        break;
      case '?':
        printStatus();
        break;
      default:
        break;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(250);

  pinMode(PIN_LED_TX, OUTPUT);
  digitalWrite(PIN_LED_TX, LOW);
  if (PIN_LED_RX >= 0) {
    pinMode(PIN_LED_RX, OUTPUT);
    digitalWrite(PIN_LED_RX, LOW);
  }

  ptt.begin(PIN_PTT, PTT_DEBOUNCE_MS);
  btnVolUp.begin(PIN_VOL_UP, PTT_DEBOUNCE_MS);
  btnVolDown.begin(PIN_VOL_DOWN, PTT_DEBOUNCE_MS);

  // Ambil ID unik 16-bit dari MAC pabrik ESP32
  uint8_t baseMac[6] = {0};
  esp_efuse_mac_get_default(baseMac);
  myId = ((uint16_t)baseMac[4] << 8) | baseMac[5];

  Serial.println("\n==========================================");
  Serial.println("  WALKIE-TALKIE ESP32 (ESP-NOW & UDP)");
  Serial.println("==========================================");

  // Tentukan mode transport:
  // Jika DEFAULT_TRANSPORT diset TRANSPORT_LOOPBACK di config.h, langsung pakai loopback (uji t07).
  if (DEFAULT_TRANSPORT == TRANSPORT_LOOPBACK) {
    activeMode = TRANSPORT_LOOPBACK;
  } else {
    activeMode = ModeStore::load(DEFAULT_TRANSPORT);
    if (ptt.checkBootHold(PTT_MODE_HOLD_MS, PIN_LED_TX)) {
      activeMode = ModeStore::toggleWireless(activeMode);
      ModeStore::save(activeMode);
      Serial.printf("[BOOT] PTT ditahan 3 dtk -> mode diganti ke %s\n",
                    ModeStore::modeName(activeMode));
    }
  }

  // Inisialisasi audio & jitter buffer
  if (!jitterBuf.begin()) {
    Serial.println("ERROR: Gagal membuat jitter buffer!");
    while (true) delay(1000);
  }
  if (!audioIn.begin()) {
    Serial.println("ERROR: Gagal inisialisasi INMP441 (I2S0)!");
    while (true) delay(1000);
  }
  if (!audioOut.begin(&jitterBuf, &stats)) {
    Serial.println("ERROR: Gagal inisialisasi MAX98357A (I2S1)!");
    while (true) delay(1000);
  }

  // Inisialisasi transport terpilih
  switch (activeMode) {
    case TRANSPORT_ESPNOW:   transport = &trEspNow;   break;
    case TRANSPORT_UDP:      transport = &trUdp;      break;
    case TRANSPORT_LOOPBACK: transport = &trLoopback; break;
  }

  if (!transport->begin(myId, onPacketReceived)) {
    Serial.printf("ERROR: Gagal inisialisasi transport %s!\n", transport->name());
    while (true) delay(1000);
  }

  // Task TX audio pada Core 1 (Core 0 khusus Wi-Fi/ESP-NOW)
  xTaskCreatePinnedToCore(txTaskFunc, "audio_tx", 4096, nullptr, 4, nullptr, 1);

  printStatus();
  stats.printCsvHeader();
  lastStatMs = millis();
}

void loop() {
  ptt.update();
  btnVolUp.update();
  btnVolDown.update();
  if (transport) {
    transport->loop();
  }
  handleSerialCommands();
  if (btnVolUp.justPressed()) {
    adjustVolume(VOLUME_STEP);
  }
  if (btnVolDown.justPressed()) {
    adjustVolume(-VOLUME_STEP);
  }

  const uint32_t now = millis();

  // Timeout RX -> kembali ke IDLE jika tidak ada paket selama RX_TIMEOUT_MS
  if (devState == STATE_RX) {
    portENTER_CRITICAL(&stateMux);
    const uint32_t elapsed = now - lastRxMs;
    portEXIT_CRITICAL(&stateMux);
    if (elapsed > RX_TIMEOUT_MS && !jitterBuf.isPlaying()) {
      portENTER_CRITICAL(&stateMux);
      devState = STATE_IDLE;
      portEXIT_CRITICAL(&stateMux);
    } else if (elapsed > RX_TIMEOUT_MS * 2) {
      jitterBuf.markEnd();
      portENTER_CRITICAL(&stateMux);
      devState = STATE_IDLE;
      portEXIT_CRITICAL(&stateMux);
    }
  }

  // State machine half-duplex PTT
  if (ptt.justPressed()) {
    if (devState == STATE_IDLE) {
      audioIn.resetFilter();
      if (activeMode != TRANSPORT_LOOPBACK) {
        audioOut.setMuted(true);
      } else {
        audioOut.setMuted(false);
      }
      sendControlPacket(PKT_PTT_START, ++txSeq, 2);
      portENTER_CRITICAL(&stateMux);
      devState = STATE_TX;
      portEXIT_CRITICAL(&stateMux);
    } else if (devState == STATE_RX) {
      // Channel sibuk -> abaikan PTT & beri kedipan peringatan di LED TX
      busyBlinkUntilMs = now + 350;
      Serial.println("[HALF-DUPLEX] Channel sedang dipakai peer (RX), tunggu selesai.");
    }
  }

  if (ptt.justReleased() && devState == STATE_TX) {
    portENTER_CRITICAL(&stateMux);
    devState = STATE_IDLE;
    portEXIT_CRITICAL(&stateMux);
    delay(10);  // Beri waktu txTask berhenti mengirim paket terakhir
    sendControlPacket(PKT_PTT_END, ++txSeq, 3);
    audioOut.setMuted(false);
  }

  updateLeds();

  // Cetak statistik CSV periodik
  if (now - lastStatMs >= STATS_INTERVAL_MS) {
    lastStatMs = now;
    stats.printCsvRow(
        transport ? transport->name() : "NONE",
        stateName(devState),
        transport ? transport->txFailCount() : 0);
  }

  delay(2);
}
