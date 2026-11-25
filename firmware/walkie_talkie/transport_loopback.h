#pragma once

#include "transport.h"

// Transport uji 1 board: setiap paket yang dikirim langsung masuk ke callback RX sendiri.
class TransportLoopback : public Transport {
public:
  bool begin(uint16_t myId, RxHandler handler) override;
  bool send(const uint8_t* data, size_t len) override;
  bool hasPeer() const override { return true; }
  void loop() override {}
  const char* name() const override { return "LOOPBACK"; }
  uint32_t txFailCount() const override { return 0; }
  void resetTxFailCount() override {}

private:
  RxHandler rxHandler_ = nullptr;
};
