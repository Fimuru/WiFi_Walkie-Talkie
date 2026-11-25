#pragma once

#include <stdint.h>
#include <freertos/FreeRTOS.h>

class Stats {
public:
  void reset();
  void beginTalk(uint16_t startSeq);
  void onRxAudio(uint16_t seq, int8_t rssi);
  void onUnderrun();
  void onTxPacket(bool ok);

  void printCsvHeader();
  void printCsvRow(const char* modeName, const char* stateName, uint32_t transportTxFail);

private:
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  uint32_t rxPkts_     = 0;
  uint32_t lostPkts_   = 0;
  uint32_t underruns_  = 0;
  uint32_t txPkts_     = 0;
  uint32_t txFail_     = 0;
  int8_t   lastRssi_   = 0;
  uint16_t lastSeq_    = 0;
  bool     hasLastSeq_ = false;
};
