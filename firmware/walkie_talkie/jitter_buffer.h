#pragma once

#include <stddef.h>
#include <stdint.h>
#include <freertos/FreeRTOS.h>
#include <freertos/stream_buffer.h>
#include "config.h"

class JitterBuffer {
public:
  bool begin();
  void reset();

  // Dipanggil dari callback RX (non-blocking)
  size_t push(const uint8_t* data, size_t len);
  void   markEnd();

  // Dipanggil dari task playback (mengisi silence jika belum siap / underrun)
  bool popFrame(int16_t* outSamples, size_t sampleCount, bool* wasUnderrun);

  size_t availableBytes() const;
  bool   isPlaying() const;

private:
  StreamBufferHandle_t sb_ = nullptr;
  mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  bool playing_   = false;
  bool endMarked_ = false;
};
