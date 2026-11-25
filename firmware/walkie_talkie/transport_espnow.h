#pragma once

#include "transport.h"
#include <esp_now.h>
#include <esp_idf_version.h>
#include <freertos/FreeRTOS.h>

class TransportEspNow : public Transport {
public:
  bool begin(uint16_t myId, RxHandler handler) override;
  bool send(const uint8_t* data, size_t len) override;
  bool hasPeer() const override;
  void loop() override;
  const char* name() const override { return "ESPNOW"; }
  uint32_t txFailCount() const override;
  void resetTxFailCount() override;

private:
  void registerPeer(const uint8_t* mac);
  void handleRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len);
  void handleSent(esp_now_send_status_t status);

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
  static void onSentStatic(const wifi_tx_info_t* info, esp_now_send_status_t status);
#else
  static void onSentStatic(const uint8_t* mac, esp_now_send_status_t status);
#endif
  static void onRecvStatic(const esp_now_recv_info_t* info, const uint8_t* data, int len);

  static TransportEspNow* instance_;

  uint16_t  myId_        = 0;
  RxHandler rxHandler_   = nullptr;
  mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;

  bool     peerKnown_    = false;
  bool     peerLogged_   = false;
  uint8_t  peerMac_[6]   = {0};
  uint32_t txCbFail_     = 0;
  uint32_t lastHelloMs_  = 0;
};
