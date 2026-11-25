/*
 * t01_button_led.ino
 * Tahap Uji 1: Tombol PTT (GPIO 13), LED TX (GPIO 2), LED RX opsional (GPIO 4),
 *              debounce tombol, deteksi tahan lama (3 detik), dan cek brownout baterai.
 *
 * Cara uji:
 * 1. Upload ke masing-masing ESP32, buka Serial Monitor (115200 baud).
 * 2. Pastikan "Reset reason" bukan BROWNOUT saat memakai baterai 18650 + boost 5V.
 * 3. Tekan & lepas PTT: LED TX menyala saat ditekan, tidak ada event ganda (bouncing).
 * 4. Tahan PTT >= 3 detik: Serial menampilkan event LONG_PRESS.
 */

#include <Arduino.h>
#include <esp_system.h>

#define PIN_PTT       13
#define PIN_LED_TX     2
#define PIN_LED_RX     4   // Set -1 jika tidak memasang LED RX eksternal

constexpr uint32_t DEBOUNCE_MS   = 25;
constexpr uint32_t LONG_PRESS_MS = 3000;

static bool rawLast       = HIGH;
static bool stableState   = HIGH;
static uint32_t lastEdgeMs = 0;
static uint32_t pressStartMs = 0;
static bool longPressFired = false;
static uint32_t bounceEdges = 0;
static uint32_t pressCount  = 0;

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

  pinMode(PIN_PTT, INPUT_PULLUP);
  pinMode(PIN_LED_TX, OUTPUT);
  digitalWrite(PIN_LED_TX, LOW);

  if (PIN_LED_RX >= 0) {
    pinMode(PIN_LED_RX, OUTPUT);
    digitalWrite(PIN_LED_RX, HIGH);
    delay(250);
    digitalWrite(PIN_LED_RX, LOW);
  }

  rawLast     = digitalRead(PIN_PTT);
  stableState = rawLast;

  Serial.println("\n=== t01_button_led: Uji Tombol PTT & LED ===");
  Serial.printf("Reset reason : %s\n", resetReasonToStr(esp_reset_reason()));
  Serial.printf("Pin PTT=%d (INPUT_PULLUP), LED_TX=%d, LED_RX=%d\n",
                PIN_PTT, PIN_LED_TX, PIN_LED_RX);
  Serial.println("Tekan tombol PTT untuk menguji debounce & LED...\n");
}

void loop() {
  const uint32_t now = millis();
  const bool raw = digitalRead(PIN_PTT);

  if (raw != rawLast) {
    rawLast = raw;
    lastEdgeMs = now;
    bounceEdges++;
  }

  if ((now - lastEdgeMs) >= DEBOUNCE_MS && raw != stableState) {
    stableState = raw;
    if (stableState == LOW) {
      pressCount++;
      pressStartMs = now;
      longPressFired = false;
      digitalWrite(PIN_LED_TX, HIGH);
      Serial.printf("[%lu ms] PRESS #%lu (raw edges selama transisi: %lu)\n",
                    (unsigned long)now, (unsigned long)pressCount,
                    (unsigned long)bounceEdges);
      bounceEdges = 0;
    } else {
      const uint32_t heldMs = now - pressStartMs;
      digitalWrite(PIN_LED_TX, LOW);
      Serial.printf("[%lu ms] RELEASE (durasi tahan: %lu ms, raw edges: %lu)\n",
                    (unsigned long)now, (unsigned long)heldMs,
                    (unsigned long)bounceEdges);
      bounceEdges = 0;
    }
  }

  if (stableState == LOW && !longPressFired && (now - pressStartMs) >= LONG_PRESS_MS) {
    longPressFired = true;
    Serial.printf("[%lu ms] LONG_PRESS terdeteksi (>= %lu ms)\n",
                  (unsigned long)now, (unsigned long)LONG_PRESS_MS);
    if (PIN_LED_RX >= 0) {
      digitalWrite(PIN_LED_RX, HIGH);
      delay(150);
      digitalWrite(PIN_LED_RX, LOW);
    }
  }

  delay(1);
}
