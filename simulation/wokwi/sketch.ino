/*
 * simulation/wokwi/sketch.ino
 * Simulasi logika Half-Duplex PTT, framing paket 8B+240B, deteksi tabrakan
 * channel (busy), dan pergantian mode ESP-NOW <-> UDP di Wokwi.
 *
 * Catatan: Wokwi tidak mengemulasi radio ESP-NOW antar-board dan audio mic asli,
 * sehingga tombol biru (GPIO 18) menyimulasikan datangnya transmisi dari peer.
 */

#include <Arduino.h>

#define PIN_PTT       13
#define PIN_PEER_SIM  18
#define PIN_LED_TX     2
#define PIN_LED_RX     4
#define PIN_BUZZER    14

constexpr uint32_t DEBOUNCE_MS    = 25;
constexpr uint32_t PACKET_MS      = 75;   // Diperlambat 10x agar mudah dibaca di Serial Wokwi
constexpr uint32_t RX_TIMEOUT_MS  = 300;
constexpr uint8_t  PKT_MAGIC      = 0x57;

enum State : uint8_t { STATE_IDLE, STATE_TX, STATE_RX };
enum Mode  : uint8_t { MODE_ESPNOW, MODE_UDP };

struct __attribute__((packed)) PacketHeader {
  uint8_t  magic;
  uint8_t  type;
  uint16_t seq;
  uint16_t sender_id;
  uint16_t len;
};

static State    state        = STATE_IDLE;
static Mode     mode         = MODE_ESPNOW;
static uint16_t txSeq        = 0;
static uint16_t rxSeq        = 0;
static uint32_t lastPktMs    = 0;
static uint32_t lastRxMs     = 0;
static uint32_t busyUntilMs  = 0;

static bool pttRawLast = HIGH, pttPressed = false;
static uint32_t pttEdgeMs = 0;

static bool peerRawLast = HIGH, peerPressed = false;
static uint32_t peerEdgeMs = 0;

static void beep(int freq, int ms) {
  tone(PIN_BUZZER, freq, ms);
}

static bool updateButton(int pin, bool& rawLast, bool& pressed, uint32_t& edgeMs,
                         bool& justPressed, bool& justReleased) {
  justPressed = false;
  justReleased = false;
  uint32_t now = millis();
  bool raw = digitalRead(pin);
  if (raw != rawLast) {
    rawLast = raw;
    edgeMs = now;
  }
  if (now - edgeMs >= DEBOUNCE_MS) {
    bool newPressed = (raw == LOW);
    if (newPressed != pressed) {
      pressed = newPressed;
      justPressed  = pressed;
      justReleased = !pressed;
    }
  }
  return pressed;
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_PTT, INPUT_PULLUP);
  pinMode(PIN_PEER_SIM, INPUT_PULLUP);
  pinMode(PIN_LED_TX, OUTPUT);
  pinMode(PIN_LED_RX, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);

  Serial.println("\n=== WOKWI SIMULASI HALF-DUPLEX WALKIE-TALKIE ===");
  Serial.println("Tombol MERAH (GPIO13) : PTT Lokal (TX)");
  Serial.println("Tombol BIRU  (GPIO18) : Simulasi Peer Mengirim (RX)");
  Serial.println("Ketik 'm' di Serial   : Ganti mode ESPNOW <-> UDP\n");
}

void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == 'm' || c == 'M') {
      mode = (mode == MODE_ESPNOW) ? MODE_UDP : MODE_ESPNOW;
      Serial.printf("[MODE] Beralih ke %s\n", mode == MODE_ESPNOW ? "ESPNOW" : "UDP");
      beep(mode == MODE_ESPNOW ? 1000 : 1400, 100);
    }
  }

  bool pttDown, pttUp, peerDown, peerUp;
  updateButton(PIN_PTT, pttRawLast, pttPressed, pttEdgeMs, pttDown, pttUp);
  updateButton(PIN_PEER_SIM, peerRawLast, peerPressed, peerEdgeMs, peerDown, peerUp);

  const uint32_t now = millis();

  // Simulasi peer mulai/berhenti mengirim
  if (peerDown && state != STATE_TX) {
    state = STATE_RX;
    lastRxMs = now;
    Serial.printf("[%lu ms] RX <- PKT_PTT_START (mode=%s)\n",
                  (unsigned long)now, mode == MODE_ESPNOW ? "ESPNOW" : "UDP");
    beep(880, 50);
  }
  if (peerPressed && state == STATE_RX && (now - lastPktMs >= PACKET_MS)) {
    lastPktMs = now;
    lastRxMs  = now;
    rxSeq++;
    Serial.printf("[%lu ms] RX <- PKT_AUDIO seq=%u len=240B\n",
                  (unsigned long)now, rxSeq);
  }
  if (peerUp && state == STATE_RX) {
    Serial.printf("[%lu ms] RX <- PKT_PTT_END -> IDLE\n", (unsigned long)now);
    state = STATE_IDLE;
  }

  // Timeout RX
  if (state == STATE_RX && !peerPressed && (now - lastRxMs > RX_TIMEOUT_MS)) {
    state = STATE_IDLE;
    Serial.printf("[%lu ms] RX timeout -> IDLE\n", (unsigned long)now);
  }

  // Tombol PTT lokal
  if (pttDown) {
    if (state == STATE_IDLE) {
      state = STATE_TX;
      Serial.printf("[%lu ms] TX -> PKT_PTT_START (mode=%s, playback MUTED)\n",
                    (unsigned long)now, mode == MODE_ESPNOW ? "ESPNOW" : "UDP");
      beep(1200, 60);
    } else if (state == STATE_RX) {
      busyUntilMs = now + 400;
      Serial.printf("[%lu ms] [HALF-DUPLEX] Channel sibuk (RX)! PTT ditolak.\n",
                    (unsigned long)now);
      beep(350, 120);
    }
  }

  if (state == STATE_TX && (now - lastPktMs >= PACKET_MS)) {
    lastPktMs = now;
    PacketHeader hdr = { PKT_MAGIC, 3, ++txSeq, 0xA001, 240 };
    Serial.printf("[%lu ms] TX -> PKT_AUDIO magic=0x%02X seq=%u len=%uB\n",
                  (unsigned long)now, hdr.magic, hdr.seq, hdr.len);
  }

  if (pttUp && state == STATE_TX) {
    Serial.printf("[%lu ms] TX -> PKT_PTT_END x3 -> IDLE (playback UNMUTED)\n",
                  (unsigned long)now);
    state = STATE_IDLE;
    beep(600, 50);
  }

  // Update LED
  if (now < busyUntilMs) {
    digitalWrite(PIN_LED_TX, ((now / 70) % 2 == 0) ? HIGH : LOW);
  } else {
    digitalWrite(PIN_LED_TX, state == STATE_TX ? HIGH : LOW);
  }
  digitalWrite(PIN_LED_RX, state == STATE_RX ? HIGH : LOW);

  delay(2);
}
