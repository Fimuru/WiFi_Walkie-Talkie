#pragma once

#include <stddef.h>
#include <stdint.h>

class Transport {
public:
  using RxHandler = void (*)(const uint8_t* data, size_t len, int8_t rssi);

  virtual ~Transport() = default;
  virtual bool begin(uint16_t myId, RxHandler handler) = 0;
  virtual bool send(const uint8_t* data, size_t len) = 0;
  virtual bool hasPeer() const = 0;
  virtual void loop() = 0;
  virtual const char* name() const = 0;
  virtual uint32_t txFailCount() const = 0;
  virtual void resetTxFailCount() = 0;
};
