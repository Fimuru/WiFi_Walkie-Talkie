/*
 * t03_speaker_tone.ino
 * Tahap Uji 3: Amplifier I2S MAX98357A + Speaker 0.25W 8 Ohm (I2S_NUM_1, TX).
 *
 * Pin:
 *   BCLK -> GPIO 27 | LRC -> GPIO 26 | DIN -> GPIO 14 | GAIN -> VIN (3 dB) 
 *   Vol+ -> GPIO 19 (INPUT_PULLUP) | Vol- -> GPIO 21 (INPUT_PULLUP)
 *
 * Urutan nada uji:
 *   1) 440 Hz volume rendah (0.15) selama 1.5 detik
 *   2) 440 Hz volume kerja  (0.35) selama 1.5 detik
 *   3) 1000 Hz volume kerja (0.35) selama 1.5 detik
 *   4) Sweep 300 Hz -> 3400 Hz     selama 3.0 detik (rentang pita suara manusia)
 *   5) Hening 2.0 detik, lalu berulang.
 *
 * Kontrol volume (batas aman 0.05..0.60):
 *   Tombol fisik : Vol+ (GPIO 19) / Vol- (GPIO 21)
 *   Serial Monitor (115200 baud): '+' / '-' volume, 'm' mute/unmute
 */

#include <Arduino.h>
#include <driver/i2s_std.h>
#include <math.h>

#define PIN_AMP_BCLK  27
#define PIN_AMP_LRC   26
#define PIN_AMP_DIN   14
#define PIN_VOL_UP    19
#define PIN_VOL_DOWN  21

#define SAMPLE_RATE   16000
#define CHUNK_SAMPLES 160   // 10 ms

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

static i2s_chan_handle_t txChan = nullptr;
static int16_t outBuf[CHUNK_SAMPLES];
static float workVolume = 0.35f;
static bool muted = false;
static double phase = 0.0;
static VolBtn btnVolUp   = { PIN_VOL_UP, HIGH, false, 0 };
static VolBtn btnVolDown = { PIN_VOL_DOWN, HIGH, false, 0 };

static bool initAmpI2S() {
  i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  chanCfg.dma_desc_num  = 6;
  chanCfg.dma_frame_num = 240;

  if (i2s_new_channel(&chanCfg, &txChan, nullptr) != ESP_OK) {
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

  if (i2s_channel_init_std_mode(txChan, &stdCfg) != ESP_OK) {
    return false;
  }
  return i2s_channel_enable(txChan) == ESP_OK;
}

static void adjustVolume(float delta) {
  workVolume = constrain(workVolume + delta, MIN_VOLUME, MAX_VOLUME);
  Serial.printf("Volume kerja: %.2f\n", workVolume);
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

static void checkInputs() {
  if (pollButtonPressed(btnVolUp)) {
    adjustVolume(VOLUME_STEP);
  }
  if (pollButtonPressed(btnVolDown)) {
    adjustVolume(-VOLUME_STEP);
  }

  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '+') {
      adjustVolume(VOLUME_STEP);
    } else if (c == '-') {
      adjustVolume(-VOLUME_STEP);
    } else if (c == 'm' || c == 'M') {
      muted = !muted;
      Serial.printf("Mute: %s\n", muted ? "ON" : "OFF");
    }
  }
}

static void playTone(float freqStart, float freqEnd, uint32_t durationMs, bool capLow) {
  const uint32_t totalSamples = (uint32_t)((uint64_t)SAMPLE_RATE * durationMs / 1000ULL);
  uint32_t sent = 0;

  while (sent < totalSamples) {
    checkInputs();
    const uint32_t n = min((uint32_t)CHUNK_SAMPLES, totalSamples - sent);
    const float vol = capLow ? min(workVolume, 0.15f) : workVolume;
    const float amp = muted ? 0.0f : (30000.0f * vol);

    for (uint32_t i = 0; i < n; i++) {
      float t = (float)(sent + i) / (float)totalSamples;
      float freq = freqStart + (freqEnd - freqStart) * t;
      phase += 2.0 * M_PI * freq / (double)SAMPLE_RATE;
      if (phase >= 2.0 * M_PI) phase -= 2.0 * M_PI;
      outBuf[i] = (int16_t)(sin(phase) * amp);
    }

    size_t written = 0;
    i2s_channel_write(txChan, outBuf, n * sizeof(int16_t), &written, 200);
    sent += n;
  }
}

static void playSilence(uint32_t durationMs) {
  memset(outBuf, 0, sizeof(outBuf));
  const uint32_t chunks = durationMs / 10;
  for (uint32_t c = 0; c < chunks; c++) {
    checkInputs();
    size_t written = 0;
    i2s_channel_write(txChan, outBuf, sizeof(outBuf), &written, 200);
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PIN_VOL_UP, INPUT_PULLUP);
  pinMode(PIN_VOL_DOWN, INPUT_PULLUP);
  btnVolUp.rawLast   = (digitalRead(PIN_VOL_UP) == HIGH);
  btnVolUp.pressed   = !btnVolUp.rawLast;
  btnVolDown.rawLast = (digitalRead(PIN_VOL_DOWN) == HIGH);
  btnVolDown.pressed = !btnVolDown.rawLast;

  Serial.println("\n=== t03_speaker_tone: Uji MAX98357A & Speaker ===");
  if (!initAmpI2S()) {
    Serial.println("ERROR: Gagal inisialisasi I2S1 untuk MAX98357A!");
    while (true) {
      delay(1000);
    }
  }
  Serial.println("Tekan tombol Vol+/Vol- (GPIO 19/21) atau ketik '+' / '-' atur volume, 'm' mute.");
}

void loop() {
  Serial.printf("Nada 440 Hz (volume rendah 0.15)\n");
  playTone(440.0f, 440.0f, 1500, true);

  Serial.printf("Nada 440 Hz (volume %.2f)\n", workVolume);
  playTone(440.0f, 440.0f, 1500, false);

  Serial.printf("Nada 1000 Hz (volume %.2f)\n", workVolume);
  playTone(1000.0f, 1000.0f, 1500, false);

  Serial.printf("Sweep 300 Hz -> 3400 Hz (volume %.2f)\n", workVolume);
  playTone(300.0f, 3400.0f, 3000, false);

  Serial.println("Hening 2 detik...\n");
  playSilence(2000);
}
