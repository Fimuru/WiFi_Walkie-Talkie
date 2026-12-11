/*
 * t01_button_led.ino
 * Tahap Uji 1: Tombol PTT (GPIO 13), Vol+ (GPIO 19), Vol- (GPIO 21), LED TX (GPIO 2),
 *              LED RX opsional (GPIO 4), debounce tombol, deteksi tahan lama (3 detik),
 *              dan cek brownout baterai.
 *
 * Cara uji:
 * 1. Upload ke masing-masing ESP32, buka Serial Monitor (115200 baud).
 * 2. Pastikan "Reset reason" bukan BROWNOUT saat memakai baterai 18650 + boost 5V.
 * 3. Tekan & lepas PTT / VOL+ / VOL-: LED TX menyala saat ditekan, tidak ada event ganda (bouncing).
 * 4. Tahan PTT >= 3 detik: Serial menampilkan event LONG_PRESS.
 */

#include <Arduino.h>
#include <esp_system.h>

#define PIN_PTT       13
#define PIN_VOL_UP    19
#define PIN_VOL_DOWN  21
#define PIN_LED_TX     2
#define PIN_LED_RX     4   // Set -1 jika tidak memasang LED RX eksternal

constexpr uint32_t DEBOUNCE_MS   = 25;
constexpr uint32_t LONG_PRESS_MS = 3000;

struct ButtonTest {
  const char* name;
  int         pin;
  bool        trackLongPress;
  float       volDelta;
  bool        rawLast;
  bool        stableState;
  uint32_t    lastEdgeMs;
  uint32_t    pressStartMs;
  bool        longPressFired;
  uint32_t    bounceEdges;
  uint32_t    pressCount;
};

static ButtonTest buttons[] = {
  { "PTT",  PIN_PTT,      true,   0.0f,   HIGH, HIGH, 0, 0, false, 0, 0 },
  { "VOL+", PIN_VOL_UP,   false,  0.05f,  HIGH, HIGH, 0, 0, false, 0, 0 },
  { "VOL-", PIN_VOL_DOWN, false, -0.05f,  HIGH, HIGH, 0, 0, false, 0, 0 }
};

static float simVolume = 0.35f;

static const char* resetReasonToStr(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:  return "POWERON";
    case ESP_RST_SW:       return "SW_RESET";
    case ESP_RST_PANIC:    return "PANIC";
    case ESP_RST_INT_WDT:  return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT (CEK CATU DAYA!)";
    default:               return "OTHER";
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PIN_LED_TX, OUTPUT);
  digitalWrite(PIN_LED_TX, LOW);

  if (PIN_LED_RX >= 0) {
    pinMode(PIN_LED_RX, OUTPUT);
    digitalWrite(PIN_LED_RX, HIGH);
    delay(250);
    digitalWrite(PIN_LED_RX, LOW);
  }

  for (auto& b : buttons) {
    pinMode(b.pin, INPUT_PULLUP);
    b.rawLast     = digitalRead(b.pin);
    b.stableState = b.rawLast;
  }

  Serial.println("\n=== t01_button_led: Uji Tombol PTT, Vol+/Vol- & LED ===");
  Serial.printf("Reset reason : %s\n", resetReasonToStr(esp_reset_reason()));
  Serial.printf("Pin PTT=%d, VOL+=%d, VOL-=%d (INPUT_PULLUP), LED_TX=%d, LED_RX=%d\n",
                PIN_PTT, PIN_VOL_UP, PIN_VOL_DOWN, PIN_LED_TX, PIN_LED_RX);
  Serial.println("Tekan tombol PTT, VOL+, atau VOL- untuk menguji debounce & LED...\n");
}

void loop() {
  const uint32_t now = millis();
  bool anyPressed = false;

  for (auto& b : buttons) {
    const bool raw = digitalRead(b.pin);

    if (raw != b.rawLast) {
      b.rawLast = raw;
      b.lastEdgeMs = now;
      b.bounceEdges++;
    }

    if ((now - b.lastEdgeMs) >= DEBOUNCE_MS && raw != b.stableState) {
      b.stableState = raw;
      if (b.stableState == LOW) {
        b.pressCount++;
        b.pressStartMs = now;
        b.longPressFired = false;
        if (b.volDelta != 0.0f) {
          simVolume = constrain(simVolume + b.volDelta, 0.05f, 0.60f);
          Serial.printf("[%lu ms] %s PRESS #%lu (sim_vol=%.2f, raw edges: %lu)\n",
                        (unsigned long)now, b.name, (unsigned long)b.pressCount,
                        simVolume, (unsigned long)b.bounceEdges);
        } else {
          Serial.printf("[%lu ms] %s PRESS #%lu (raw edges selama transisi: %lu)\n",
                        (unsigned long)now, b.name, (unsigned long)b.pressCount,
                        (unsigned long)b.bounceEdges);
        }
        b.bounceEdges = 0;
      } else {
        const uint32_t heldMs = now - b.pressStartMs;
        Serial.printf("[%lu ms] %s RELEASE (durasi tahan: %lu ms, raw edges: %lu)\n",
                      (unsigned long)now, b.name, (unsigned long)heldMs,
                      (unsigned long)b.bounceEdges);
        b.bounceEdges = 0;
      }
    }

    if (b.trackLongPress && b.stableState == LOW && !b.longPressFired &&
        (now - b.pressStartMs) >= LONG_PRESS_MS) {
      b.longPressFired = true;
      Serial.printf("[%lu ms] %s LONG_PRESS terdeteksi (>= %lu ms)\n",
                    (unsigned long)now, b.name, (unsigned long)LONG_PRESS_MS);
      if (PIN_LED_RX >= 0) {
        digitalWrite(PIN_LED_RX, HIGH);
        delay(150);
        digitalWrite(PIN_LED_RX, LOW);
      }
    }

    if (b.stableState == LOW) {
      anyPressed = true;
    }
  }

  digitalWrite(PIN_LED_TX, anyPressed ? HIGH : LOW);
  delay(1);
}
