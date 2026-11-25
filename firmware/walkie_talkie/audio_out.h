#pragma once

#include <stdint.h>
#include <driver/i2s_std.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "config.h"
#include "jitter_buffer.h"
#include "stats.h"

class AudioOut {
public:
  bool begin(JitterBuffer* jb, Stats* stats);

  void  setMuted(bool muted) { muted_ = muted; }
  bool  isMuted() const { return muted_; }

  void  setVolume(float vol);
  float getVolume() const { return volume_; }

private:
  static void playbackTaskThunk(void* arg);
  void playbackLoop();

  i2s_chan_handle_t txChan_ = nullptr;
  TaskHandle_t      task_   = nullptr;
  JitterBuffer*     jb_     = nullptr;
  Stats*            stats_  = nullptr;

  int16_t pcmBuf_[SAMPLES_PER_PACKET]  = {0};
  int16_t zeroBuf_[SAMPLES_PER_PACKET] = {0};

  volatile bool  muted_  = false;
  volatile float volume_ = PLAYBACK_VOLUME;
};
