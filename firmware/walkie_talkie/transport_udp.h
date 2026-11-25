#pragma once

#include "transport.h"
#include <IPAddress.h>
#include <AsyncUDP.h>
#include <freertos/FreeRTOS.h>

class TransportUdp : public Transport {
public:
  bool begin(uint16_t myId, RxHandler handler) override;
  bool send(const uint8_t* data, size_t len) override;
  bool hasPeer() const override;
  void loop() override;
  const char* name() const override { return "UDP"; }
  uint32_t txFailCount() const override;
  void resetTxFailCount() override;

private:
  void startUdpListener();
  IPAddress broadcastIp() const;
  void handlePacket(AsyncUDPPacket& packet);

  uint16_t  myId_       = 0;
  RxHandler rxHandler_  = nullptr;
  AsyncUDP  udp_;
  bool      listening_  = false;

  mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  bool      peerKnown_      = false;
  bool      peerLogged_     = false;
  IPAddress peerIp_;
  uint32_t  txFail_         = 0;

  uint32_t  lastHelloMs_    = 0;
  uint32_t  lastRetryMs_    = 0;
};
