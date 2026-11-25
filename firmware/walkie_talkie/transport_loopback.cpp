#include "transport_loopback.h"
#include <Arduino.h>

bool TransportLoopback::begin(uint16_t myId, RxHandler handler) {
  (void)myId;
  rxHandler_ = handler;
  Serial.println("[LOOPBACK] Mode uji 1 board aktif (mic -> paket -> jitter buffer -> speaker).");
  return true;
}

bool TransportLoopback::send(const uint8_t* data, size_t len) {
  if (!rxHandler_ || !data || len == 0) return false;
  rxHandler_(data, len, -30);
  return true;
}
