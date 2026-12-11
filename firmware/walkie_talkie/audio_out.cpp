#include "audio_out.h"
#include <Arduino.h>

bool AudioOut::begin(JitterBuffer* jb, Stats* stats) {
  jb_    = jb;
  stats_ = stats;

  i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  chanCfg.dma_desc_num  = 6;
  chanCfg.dma_frame_num = 240;

  if (i2s_new_channel(&chanCfg, &txChan_, nullptr) != ESP_OK) {
    return false;
  }

  i2s_std_config_t stdCfg = {};
  stdCfg.clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
  stdCfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
      I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
  stdCfg.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;

  stdCfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  stdCfg.gpio_cfg.bclk = (gpio_num_t)PIN_AMP_BCLK;
  stdCfg.gpio_cfg.ws   = (gpio_num_t)PIN_AMP_LRC;
  stdCfg.gpio_cfg.dout = (gpio_num_t)PIN_AMP_DIN;
  stdCfg.gpio_cfg.din  = I2S_GPIO_UNUSED;
  stdCfg.gpio_cfg.invert_flags.mclk_inv = false;
  stdCfg.gpio_cfg.invert_flags.bclk_inv = false;
  stdCfg.gpio_cfg.invert_flags.ws_inv   = false;

  if (i2s_channel_init_std_mode(txChan_, &stdCfg) != ESP_OK) {
    return false;
  }
  if (i2s_channel_enable(txChan_) != ESP_OK) {
    return false;
  }

  BaseType_t ok = xTaskCreatePinnedToCore(
      playbackTaskThunk, "audio_play", 4096, this, 3, &task_, 1);
  return ok == pdPASS;
}

void AudioOut::setVolume(float vol) {
  if (vol < MIN_SAFE_VOLUME) vol = MIN_SAFE_VOLUME;
  if (vol > MAX_SAFE_VOLUME) vol = MAX_SAFE_VOLUME;
  volume_ = vol;
}

void AudioOut::playbackTaskThunk(void* arg) {
  static_cast<AudioOut*>(arg)->playbackLoop();
}

void AudioOut::playbackLoop() {
  size_t bytesWritten = 0;

  while (true) {
    if (muted_ || !jb_) {
      i2s_channel_write(txChan_, zeroBuf_, sizeof(zeroBuf_), &bytesWritten, 100);
      continue;
    }

    bool underrun = false;
    bool active = jb_->popFrame(pcmBuf_, SAMPLES_PER_PACKET, &underrun);
    if (underrun && stats_) {
      stats_->onUnderrun();
    }

    if (active && !underrun) {
      const float vol = volume_;
      for (int i = 0; i < SAMPLES_PER_PACKET; i++) {
        int32_t s = (int32_t)((float)pcmBuf_[i] * vol);
        pcmBuf_[i] = (int16_t)constrain(s, -32768, 32767);
      }
      i2s_channel_write(txChan_, pcmBuf_, sizeof(pcmBuf_), &bytesWritten, 100);
    } else {
      i2s_channel_write(txChan_, zeroBuf_, sizeof(zeroBuf_), &bytesWritten, 100);
    }
  }
}
