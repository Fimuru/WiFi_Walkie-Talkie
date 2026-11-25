#include "audio_in.h"
#include <Arduino.h>

bool AudioIn::begin() {
  i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chanCfg.dma_desc_num  = 6;
  chanCfg.dma_frame_num = 240;

  if (i2s_new_channel(&chanCfg, nullptr, &rxChan_) != ESP_OK) {
    return false;
  }

  i2s_std_config_t stdCfg = {};
  stdCfg.clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
  stdCfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
      I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO);
  stdCfg.slot_cfg.slot_mask = MIC_I2S_SLOT;

  stdCfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  stdCfg.gpio_cfg.bclk = (gpio_num_t)PIN_MIC_SCK;
  stdCfg.gpio_cfg.ws   = (gpio_num_t)PIN_MIC_WS;
  stdCfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
  stdCfg.gpio_cfg.din  = (gpio_num_t)PIN_MIC_SD;
  stdCfg.gpio_cfg.invert_flags.mclk_inv = false;
  stdCfg.gpio_cfg.invert_flags.bclk_inv = false;
  stdCfg.gpio_cfg.invert_flags.ws_inv   = false;

  if (i2s_channel_init_std_mode(rxChan_, &stdCfg) != ESP_OK) {
    return false;
  }
  resetFilter();
  return i2s_channel_enable(rxChan_) == ESP_OK;
}

void AudioIn::resetFilter() {
  prevX_ = 0.0f;
  prevY_ = 0.0f;
}

void AudioIn::setShift(int shift) {
  micShift_ = constrain(shift, 10, 18);
}

bool AudioIn::readFrame(int16_t* outSamples, size_t sampleCount) {
  if (!rxChan_ || !outSamples || sampleCount > SAMPLES_PER_PACKET) {
    return false;
  }

  size_t bytesRead = 0;
  const size_t wantedBytes = sampleCount * sizeof(int32_t);
  esp_err_t err = i2s_channel_read(rxChan_, rawBuf_, wantedBytes, &bytesRead, 100);
  if (err != ESP_OK || bytesRead < wantedBytes) {
    return false;
  }

  // INMP441 mengeluarkan data 24-bit rata kiri pada slot 32-bit.
  // High-pass filter sederhana (a=0.995) membuang DC offset.
  for (size_t i = 0; i < sampleCount; i++) {
    float x = (float)(rawBuf_[i] >> micShift_);
    float y = x - prevX_ + 0.995f * prevY_;
    prevX_ = x;
    prevY_ = y;
    outSamples[i] = (int16_t)constrain((int32_t)y, -32768, 32767);
  }
  return true;
}
