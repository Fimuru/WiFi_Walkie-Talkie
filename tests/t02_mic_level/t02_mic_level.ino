/*
 * t02_mic_level.ino
 * Tahap Uji 2: Mikrofon I2S INMP441 (I2S_NUM_0, RX).
 *
 * Pin:
 *   SCK -> GPIO 33 | WS -> GPIO 25 | SD -> GPIO 32 | L/R -> GND | VDD -> 3V3
 *
 * Cara uji:
 * 1. Upload, lalu buka Tools -> Serial Plotter (115200 baud).
 * 2. Saat diam: grafik rms harus rendah & stabil.
 * 3. Saat bicara/tepuk tangan: grafik rms & peak naik jelas.
 * 4. Jika semua nilai selalu 0: ubah MIC_I2S_SLOT ke I2S_STD_SLOT_RIGHT atau cek wiring.
 * 5. Kirim '[' atau ']' lewat Serial Monitor untuk mengatur MIC_SHIFT (gain).
 */

#include <Arduino.h>
#include <driver/i2s_std.h>
#include <math.h>

#define PIN_MIC_SCK   33
#define PIN_MIC_WS    25
#define PIN_MIC_SD    32

#define SAMPLE_RATE   16000
#define BLOCK_SAMPLES 800   // 50 ms pada 16 kHz

// Ubah ke I2S_STD_SLOT_RIGHT jika pembacaan selalu 0 saat L/R = GND
#define MIC_I2S_SLOT  I2S_STD_SLOT_LEFT

static i2s_chan_handle_t rxChan = nullptr;
static int32_t rawBuf[BLOCK_SAMPLES];
static int micShift = 14;   // makin kecil = makin keras (rentang wajar 11..16)
static float prevX = 0.0f;
static float prevY = 0.0f;

static bool initMicI2S() {
  i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chanCfg.dma_desc_num  = 6;
  chanCfg.dma_frame_num = 240;

  if (i2s_new_channel(&chanCfg, nullptr, &rxChan) != ESP_OK) {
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

  if (i2s_channel_init_std_mode(rxChan, &stdCfg) != ESP_OK) {
    return false;
  }
  return i2s_channel_enable(rxChan) == ESP_OK;
}

void setup() {
  Serial.begin(115200);
  delay(300);

  if (!initMicI2S()) {
    Serial.println("ERROR: Gagal inisialisasi I2S0 untuk INMP441!");
    while (true) {
      delay(1000);
    }
  }
}

void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '[' && micShift > 10) micShift--;
    if (c == ']' && micShift < 18) micShift++;
  }

  size_t bytesRead = 0;
  esp_err_t err = i2s_channel_read(
      rxChan, rawBuf, sizeof(rawBuf), &bytesRead, 200);
  if (err != ESP_OK || bytesRead == 0) {
    Serial.println("rms:0,peak:0,zeros:800");
    return;
  }

  const size_t count = bytesRead / sizeof(int32_t);
  double sumSq = 0.0;
  int32_t peak = 0;
  size_t zeroCount = 0;

  for (size_t i = 0; i < count; i++) {
    if (rawBuf[i] == 0) zeroCount++;
    float x = (float)(rawBuf[i] >> micShift);
    float y = x - prevX + 0.995f * prevY;
    prevX = x;
    prevY = y;

    int32_t s = constrain((int32_t)y, -32768, 32767);
    int32_t a = abs(s);
    if (a > peak) peak = a;
    sumSq += (double)s * (double)s;
  }

  int32_t rms = (int32_t)sqrt(sumSq / (double)count);
  // Format kompatibel Arduino IDE Serial Plotter
  Serial.printf("rms:%ld,peak:%ld,zeros:%u,shift:%d\n",
                (long)rms, (long)peak, (unsigned)zeroCount, micShift);
}
