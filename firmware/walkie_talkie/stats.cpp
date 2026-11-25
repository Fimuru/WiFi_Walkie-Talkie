#include "stats.h"
#include <Arduino.h>

void Stats::reset() {
  portENTER_CRITICAL(&mux_);
  rxPkts_     = 0;
  lostPkts_   = 0;
  underruns_  = 0;
  txPkts_     = 0;
  txFail_     = 0;
  lastRssi_   = 0;
  lastSeq_    = 0;
  hasLastSeq_ = false;
  portEXIT_CRITICAL(&mux_);
}

void Stats::beginTalk(uint16_t startSeq) {
  portENTER_CRITICAL(&mux_);
  lastSeq_    = startSeq;
  hasLastSeq_ = false;
  portEXIT_CRITICAL(&mux_);
}

void Stats::onRxAudio(uint16_t seq, int8_t rssi) {
  portENTER_CRITICAL(&mux_);
  if (hasLastSeq_) {
    uint16_t diff = (uint16_t)(seq - lastSeq_);
    if (diff > 1 && diff < 32768) {
      lostPkts_ += (uint32_t)(diff - 1);
    }
  }
  lastSeq_    = seq;
  hasLastSeq_ = true;
  rxPkts_++;
  lastRssi_   = rssi;
  portEXIT_CRITICAL(&mux_);
}

void Stats::onUnderrun() {
  portENTER_CRITICAL(&mux_);
  underruns_++;
  portEXIT_CRITICAL(&mux_);
}

void Stats::onTxPacket(bool ok) {
  portENTER_CRITICAL(&mux_);
  txPkts_++;
  if (!ok) txFail_++;
  portEXIT_CRITICAL(&mux_);
}

void Stats::printCsvHeader() {
  Serial.println("STAT,ms,mode,state,rx_pkts,lost,underruns,rssi,tx_pkts,tx_fail");
}

void Stats::printCsvRow(const char* modeName, const char* stateName, uint32_t transportTxFail) {
  portENTER_CRITICAL(&mux_);
  const uint32_t rx   = rxPkts_;
  const uint32_t lost = lostPkts_;
  const uint32_t und  = underruns_;
  const int8_t   rssi = lastRssi_;
  const uint32_t tx   = txPkts_;
  const uint32_t fail = txFail_ + transportTxFail;
  portEXIT_CRITICAL(&mux_);

  Serial.printf("STAT,%lu,%s,%s,%lu,%lu,%lu,%d,%lu,%lu\n",
                (unsigned long)millis(),
                modeName,
                stateName,
                (unsigned long)rx,
                (unsigned long)lost,
                (unsigned long)und,
                (int)rssi,
                (unsigned long)tx,
                (unsigned long)fail);
}
