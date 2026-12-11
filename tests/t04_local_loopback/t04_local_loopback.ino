/*
 * t04_local_loopback.ino
 * Tahap Uji 4: Loopback lokal INMP441 (I2S0) -> MAX98357A (I2S1) pada 1 ESP32.
 *
 * Cara uji:
 * 1. Tahan tombol PTT (GPIO 13) sambil berbicara ke mikrofon INMP441.
 * 2. Suara langsung keluar di speaker MAX98357A (jauhkan mic & speaker agar tidak feedback).
 * 3. Lepas tombol PTT -> speaker langsung hening dan LED TX padam.
 * 4. Gunakan tombol Vol+ (GPIO 19) / Vol- (GPIO 21) atau Serial (115200 baud)
 *    untuk mencari parameter gain & volume terbaik:
 *      '[' / ']' : ubah MIC_SHIFT (makin kecil = mic makin keras)
 *      '-' / '+' : ubah PLAYBACK_VOLUME (atau tekan Vol-/Vol+)
 */

#include <Arduino.h>
#include <driver/i2s_std.h>

#define PIN_MIC_SCK   33
#define PIN_MIC_WS    25
#define PIN_MIC_SD    32
#define PIN_AMP_BCLK  27
#define PIN_AMP_LRC   26
#define PIN_AMP_DIN   14
#define PIN_PTT       13
#define PIN_VOL_UP    19
#define PIN_VOL_DOWN  21
#define PIN_LED_TX     2

#define SAMPLE_RATE         16000
#define SAMPLES_PER_PACKET  120
#define MIC_I2S_SLOT        I2S_STD_SLOT_LEFT

constexpr uint32_t DEBOUNCE_MS = 25;
constexpr float    MIN_VOLUME  = 0.05f;
constexpr float    MAX_VOLUME  = 0.60f;
constexpr float    VOLUME_STEP = 0.05f;

struct VolBtn {
  int      pin;
  bool     rawLast;
  bool     pressed;
  uint32_t lastEdgeMs;
};

static i2s_chan_handle_t rxChan = nullptr;
static i2s_chan_handle_t txChan = nullptr;

static int32_t rawBuf[SAMPLES_PER_PACKET];
static int16_t pcmBuf[SAMPLES_PER_PACKET];
static int16_t zeroBuf[SAMPLES_PER_PACKET] = {0};

static int micShift = 14;
static float volume = 0.35f;
static float prevX  = 0.0f;
static float prevY  = 0.0f;
static VolBtn btnVolUp   = { PIN_VOL_UP, HIGH, false, 0 };
static VolBtn btnVolDown = { PIN_VOL_DOWN, HIGH, false, 0 };

static void adjustVolume(float delta) {
  volume = constrain(volume + delta, MIN_VOLUME, MAX_VOLUME);
  Serial.printf("VOLUME=%.2f\n", volume);
}

static bool pollButtonPressed(VolBtn& b) {
  const uint32_t now = millis();
  const bool rawHigh = (digitalRead(b.pin) == HIGH);
  if (rawHigh != b.rawLast) {
    b.rawLast    = rawHigh;
    b.lastEdgeMs = now;
  }
  if ((now - b.lastEdgeMs) >= DEBOUNCE_MS) {
    const bool newPressed = !rawHigh;
    if (newPressed != b.pressed) {
      b.pressed = newPressed;
      return b.pressed;
    }
  }
  return false;
}

static bool initAudio() {
  // RX: I2S0 (INMP441)
  i2s_chan_config_t rxChCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  rxChCfg.dma_desc_num  = 6;
  rxChCfg.dma_frame_num = 240;
  if (i2s_new_channel(&rxChCfg, nullptr, &rxChan) != ESP_OK) return false;

  i2s_std_config_t rxStd = {};
  rxStd.clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
  rxStd.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
      I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO);
  rxStd.slot_cfg.slot_mask = MIC_I2S_SLOT;
  rxStd.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  rxStd.gpio_cfg.bclk = (gpio_num_t)PIN_MIC_SCK;
  rxStd.gpio_cfg.ws   = (gpio_num_t)PIN_MIC_WS;
  rxStd.gpio_cfg.dout = I2S_GPIO_UNUSED;
  rxStd.gpio_cfg.din  = (gpio_num_t)PIN_MIC_SD;

  if (i2s_channel_init_std_mode(rxChan, &rxStd) != ESP_OK) return false;
  if (i2s_channel_enable(rxChan) != ESP_OK) return false;

  // TX: I2S1 (MAX98357A)
  i2s_chan_config_t txChCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  txChCfg.dma_desc_num  = 6;
  txChCfg.dma_frame_num = 240;
  if (i2s_new_channel(&txChCfg, &txChan, nullptr) != ESP_OK) return false;

  i2s_std_config_t txStd = {};
  txStd.clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
  txStd.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
      I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
  txStd.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
  txStd.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  txStd.gpio_cfg.bclk = (gpio_num_t)PIN_AMP_BCLK;
  txStd.gpio_cfg.ws   = (gpio_num_t)PIN_AMP_LRC;
  txStd.gpio_cfg.dout = (gpio_num_t)PIN_AMP_DIN;
  txStd.gpio_cfg.din  = I2S_GPIO_UNUSED;

  if (i2s_channel_init_std_mode(txChan, &txStd) != ESP_OK) return false;
  return i2s_channel_enable(txChan) == ESP_OK;
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PIN_PTT, INPUT_PULLUP);
  pinMode(PIN_VOL_UP, INPUT_PULLUP);
  pinMode(PIN_VOL_DOWN, INPUT_PULLUP);
  btnVolUp.rawLast   = (digitalRead(PIN_VOL_UP) == HIGH);
  btnVolUp.pressed   = !btnVolUp.rawLast;
  btnVolDown.rawLast = (digitalRead(PIN_VOL_DOWN) == HIGH);
  btnVolDown.pressed = !btnVolDown.rawLast;
  pinMode(PIN_LED_TX, OUTPUT);
  digitalWrite(PIN_LED_TX, LOW);

  Serial.println("\n=== t04_local_loopback: Mic -> Speaker (1 Board) ===");
  if (!initAudio()) {
    Serial.println("ERROR: Gagal inisialisasi I2S0/I2S1!");
    while (true) delay(1000);
  }
  Serial.println("Tahan PTT untuk loopback. '['/']' atur MIC_SHIFT, '-'/'+' atau Vol-/+ (GPIO 21/19) atur volume.");
}

void loop() {
  if (pollButtonPressed(btnVolUp)) {
    adjustVolume(VOLUME_STEP);
  }
  if (pollButtonPressed(btnVolDown)) {
    adjustVolume(-VOLUME_STEP);
  }

  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '[' && micShift > 10) {
      micShift--;
      Serial.printf("MIC_SHIFT=%d\n", micShift);
    } else if (c == ']' && micShift < 18) {
      micShift++;
      Serial.printf("MIC_SHIFT=%d\n", micShift);
    } else if (c == '+') {
      adjustVolume(VOLUME_STEP);
    } else if (c == '-') {
      adjustVolume(-VOLUME_STEP);
    }
  }

  size_t bytesRead = 0;
  size_t bytesWritten = 0;
  i2s_channel_read(rxChan, rawBuf, sizeof(rawBuf), &bytesRead, 100);

  const bool pttPressed = (digitalRead(PIN_PTT) == LOW);
  digitalWrite(PIN_LED_TX, pttPressed ? HIGH : LOW);

  if (pttPressed && bytesRead == sizeof(rawBuf)) {
    for (int i = 0; i < SAMPLES_PER_PACKET; i++) {
      float x = (float)(rawBuf[i] >> micShift);
      float y = x - prevX + 0.995f * prevY;
      prevX = x;
      prevY = y;
      int32_t s = (int32_t)(y * volume);
      pcmBuf[i] = (int16_t)constrain(s, -32768, 32767);
    }
    i2s_channel_write(txChan, pcmBuf, sizeof(pcmBuf), &bytesWritten, 100);
  } else {
    i2s_channel_write(txChan, zeroBuf, sizeof(zeroBuf), &bytesWritten, 100);
  }
}
