#include "ptt.h"
#include <Arduino.h>

void PttButton::begin(int pin, uint32_t debounceMs) {
  pin_        = pin;
  debounceMs_ = debounceMs;
  if (pin_ < 0) return;
  pinMode(pin_, INPUT_PULLUP);
  rawLast_    = (digitalRead(pin_) == HIGH);
  pressed_    = !rawLast_;
  lastEdgeMs_ = millis();
  if (pressed_) pressStartMs_ = lastEdgeMs_;
}

void PttButton::update() {
  justPressed_  = false;
  justReleased_ = false;
  if (pin_ < 0) return;

  const uint32_t now = millis();
  const bool rawHigh = (digitalRead(pin_) == HIGH);
  if (rawHigh != rawLast_) {
    rawLast_    = rawHigh;
    lastEdgeMs_ = now;
  }

  if ((now - lastEdgeMs_) >= debounceMs_) {
    const bool newPressed = !rawHigh;
    if (newPressed != pressed_) {
      pressed_ = newPressed;
      if (pressed_) {
        justPressed_  = true;
        pressStartMs_ = now;
      } else {
        justReleased_ = true;
      }
    }
  }
}

uint32_t PttButton::heldMs() const {
  return pressed_ ? (millis() - pressStartMs_) : 0;
}

bool PttButton::checkBootHold(uint32_t holdMs, int ledPin) {
  if (pin_ < 0 || digitalRead(pin_) != LOW) {
    return false;
  }

  const uint32_t start = millis();
  while ((millis() - start) < holdMs) {
    if (digitalRead(pin_) != LOW) {
      if (ledPin >= 0) digitalWrite(ledPin, LOW);
      return false;
    }
    if (ledPin >= 0) {
      digitalWrite(ledPin, ((millis() - start) / 150) % 2 == 0 ? HIGH : LOW);
    }
    delay(20);
  }

  if (ledPin >= 0) {
    for (int i = 0; i < 4; i++) {
      digitalWrite(ledPin, HIGH);
      delay(60);
      digitalWrite(ledPin, LOW);
      delay(60);
    }
  }
  return true;
}
