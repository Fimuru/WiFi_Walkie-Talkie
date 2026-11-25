#include "jitter_buffer.h"
#include <string.h>

bool JitterBuffer::begin() {
  const size_t capBytes =
      (size_t)JITTER_CAPACITY * SAMPLES_PER_PACKET * sizeof(int16_t);
  sb_ = xStreamBufferCreate(capBytes, 1);
  if (!sb_) return false;
  reset();
  return true;
}

void JitterBuffer::reset() {
  portENTER_CRITICAL(&mux_);
  playing_   = false;
  endMarked_ = false;
  portEXIT_CRITICAL(&mux_);
  if (sb_) {
    xStreamBufferReset(sb_);
  }
}

size_t JitterBuffer::push(const uint8_t* data, size_t len) {
  if (!sb_ || !data || len == 0) return 0;
  // Non-blocking: jika penuh, paket berlebih dibuang daripada memblokir task Wi-Fi
  return xStreamBufferSend(sb_, data, len, 0);
}

void JitterBuffer::markEnd() {
  portENTER_CRITICAL(&mux_);
  endMarked_ = true;
  portEXIT_CRITICAL(&mux_);
}

size_t JitterBuffer::availableBytes() const {
  if (!sb_) return 0;
  return xStreamBufferBytesAvailable(sb_);
}

bool JitterBuffer::isPlaying() const {
  portENTER_CRITICAL(&mux_);
  bool p = playing_;
  portEXIT_CRITICAL(&mux_);
  return p;
}

bool JitterBuffer::popFrame(int16_t* outSamples, size_t sampleCount, bool* wasUnderrun) {
  const size_t frameBytes = sampleCount * sizeof(int16_t);
  if (wasUnderrun) *wasUnderrun = false;

  if (!sb_ || !outSamples) {
    if (outSamples) memset(outSamples, 0, frameBytes);
    return false;
  }

  const size_t avail = xStreamBufferBytesAvailable(sb_);
  const size_t prebufferBytes = (size_t)JITTER_PREBUFFER * frameBytes;

  portENTER_CRITICAL(&mux_);
  bool playing   = playing_;
  bool endMarked = endMarked_;
  if (!playing) {
    if (avail >= prebufferBytes || (endMarked && avail > 0)) {
      playing_ = true;
      playing  = true;
    }
  }
  portEXIT_CRITICAL(&mux_);

  if (!playing) {
    memset(outSamples, 0, frameBytes);
    return false;
  }

  if (avail >= frameBytes) {
    size_t got = xStreamBufferReceive(sb_, outSamples, frameBytes, 0);
    if (got < frameBytes) {
      memset(((uint8_t*)outSamples) + got, 0, frameBytes - got);
    }
    return true;
  }

  // Buffer kurang dari 1 frame
  if (endMarked) {
    if (avail > 0) {
      size_t got = xStreamBufferReceive(sb_, outSamples, avail, 0);
      memset(((uint8_t*)outSamples) + got, 0, frameBytes - got);
    } else {
      memset(outSamples, 0, frameBytes);
    }
    portENTER_CRITICAL(&mux_);
    playing_   = false;
    endMarked_ = false;
    portEXIT_CRITICAL(&mux_);
    return false;
  }

  // Underrun saat talk-burst masih berlangsung -> keluarkan silence
  memset(outSamples, 0, frameBytes);
  if (wasUnderrun) *wasUnderrun = true;
  return true;
}
