#pragma once

#include <stddef.h>
#include <stdint.h>
#include <driver/i2s_std.h>
#include "config.h"

class AudioIn {
public:
  bool begin();
  bool readFrame(int16_t* outSamples, size_t sampleCount);
  void resetFilter();

  void setShift(int shift);
  int  getShift() const { return micShift_; }

private:
  i2s_chan_handle_t rxChan_ = nullptr;
  int32_t rawBuf_[SAMPLES_PER_PACKET] = {0};
  int     micShift_ = MIC_SHIFT;
  float   prevX_    = 0.0f;
  float   prevY_    = 0.0f;
};
