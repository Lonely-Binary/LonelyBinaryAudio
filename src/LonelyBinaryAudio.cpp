#include "LonelyBinaryAudio.h"

bool LBAudio::startI2S(uint32_t fs) {
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = 16;
  cc.dma_frame_num = 480;
  cc.auto_clear = true;
  if (i2s_new_channel(&cc, &_tx, &_rx) != ESP_OK) return false;
  i2s_std_config_t sc = {};
  sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(fs);
  sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  sc.gpio_cfg.mclk = (gpio_num_t)_b.mclk;
  sc.gpio_cfg.bclk = (gpio_num_t)_b.bclk;
  sc.gpio_cfg.ws = (gpio_num_t)_b.lrck;
  sc.gpio_cfg.dout = _b.dout < 0 ? I2S_GPIO_UNUSED : (gpio_num_t)_b.dout;
  sc.gpio_cfg.din = (gpio_num_t)_b.din;
  if (i2s_channel_init_std_mode(_tx, &sc) != ESP_OK) return false;
  if (i2s_channel_init_std_mode(_rx, &sc) != ESP_OK) return false;
  if (i2s_channel_enable(_tx) != ESP_OK) return false;
  if (i2s_channel_enable(_rx) != ESP_OK) return false;
  _fs = fs;
  return true;
}

void LBAudio::stopI2S() {
  if (_tx) { i2s_channel_disable(_tx); i2s_del_channel(_tx); _tx = nullptr; }
  if (_rx) { i2s_channel_disable(_rx); i2s_del_channel(_rx); _rx = nullptr; }
}

bool LBAudio::begin(uint32_t sampleRate) {
  _err = "";
  // Clocks first: the codec needs MCLK, BCLK and LRCK before it is set up.
  if (!startI2S(sampleRate)) { _err = "I2S start failed"; stopI2S(); return false; }
  Wire.begin(_b.sda, _b.scl, 100000);
  delay(50);
  if (!_es.begin(Wire)) { _err = "codec not found on I2C (is the board plugged on the right pins?)"; return false; }
  if (!_b.hasOutput) _es.enableOutput(false);
  if (_b.key1 >= 0) pinMode(_b.key1, INPUT);     // the boards have their own pull-down resistors
  if (_b.key2 >= 0) pinMode(_b.key2, INPUT);
  if (_b.keyAdc >= 0) {
    analogReadResolution(12);
    analogSetPinAttenuation(_b.keyAdc, ADC_11db);
  }
  if (_b.rgb >= 0) lights(0, 0, 0);
  silence(300);                                   // let the clocks settle, then unmute
  _es.muteOutput(false);
  return true;
}

void LBAudio::end() {
  _es.muteOutput(true);
  stopI2S();
}

bool LBAudio::setSampleRate(uint32_t sampleRate) {
  if (sampleRate == _fs) return true;
  _es.muteOutput(true);
  stopI2S();
  if (!startI2S(sampleRate)) { _err = "I2S start failed"; return false; }
  silence(200);
  _es.muteOutput(false);
  return true;
}

void LBAudio::setInput(LBAudioInput input) {
  if (input == LB_INPUT_LINE && !_b.hasLineIn) input = LB_INPUT_MIC;
  _input = input;
  _es.selectInput(input == LB_INPUT_LINE ? 2 : 1);
}

void LBAudio::setInputGain(uint8_t dB) { _es.setInputGain(dB); }

size_t LBAudio::read(int16_t *frames, size_t count, uint32_t timeoutMs) {
  size_t got = 0;
  i2s_channel_read(_rx, frames, count * 4, &got, timeoutMs);
  got /= 4;
  if (_b.monoMic && _input == LB_INPUT_MIC)
    for (size_t i = 0; i < got; i++) frames[2 * i + 1] = frames[2 * i];
  return got;
}

void LBAudio::flushInput() {
  int16_t tmp[256];
  size_t got = 0;
  for (int i = 0; i < 64; i++) {
    if (i2s_channel_read(_rx, tmp, sizeof(tmp), &got, 0) != ESP_OK || got == 0) break;
  }
}

void LBAudio::setVolume(uint8_t percent) {
  if (percent > 100) percent = 100;
  _es.setOutputStep((uint8_t)((percent * 33 + 50) / 100));
}

void LBAudio::mute(bool muted) { _es.muteOutput(muted); }

size_t LBAudio::write(const int16_t *frames, size_t count, uint32_t timeoutMs) {
  size_t done = 0;
  i2s_channel_write(_tx, frames, count * 4, &done, timeoutMs);
  return done / 4;
}

void LBAudio::silence(uint32_t ms) {
  int16_t zero[2 * 240] = {0};
  for (uint32_t left = (uint32_t)((uint64_t)_fs * ms / 1000); left > 0;) {
    uint32_t n = left > 240 ? 240 : left;
    write(zero, n);
    left -= n;
  }
}

void LBAudio::tone(float hz, uint32_t ms, float level) {
  int16_t buf[2 * 240];
  const uint32_t total = (uint32_t)((uint64_t)_fs * ms / 1000);
  const uint32_t fade = _fs / 200;                // 5 ms fade in and out: no clicks
  float phase = 0, step = 2.0f * PI * hz / _fs;
  for (uint32_t done = 0; done < total;) {
    uint32_t n = total - done > 240 ? 240 : total - done;
    for (uint32_t i = 0; i < n; i++, done++) {
      float env = 1.0f;
      if (done < fade) env = (float)done / fade;
      else if (total - done < fade) env = (float)(total - done) / fade;
      int16_t v = (int16_t)(32767.0f * level * env * sinf(phase));
      buf[2 * i] = buf[2 * i + 1] = v;
      phase += step;
      if (phase > 2.0f * PI) phase -= 2.0f * PI;
    }
    write(buf, n);
  }
}

void LBAudio::monitor(bool on, uint8_t level) {
  _es.monitorInput(on, level);
}

bool LBAudio::key(uint8_t n) {
  int8_t pin = n == 2 ? _b.key2 : _b.key1;
  return pin >= 0 && digitalRead(pin) == HIGH;
}

void LBAudio::light(uint8_t n, uint8_t r, uint8_t g, uint8_t b) {
  if (n < 1 || n > 2) return;
  _rgb[n - 1][0] = r; _rgb[n - 1][1] = g; _rgb[n - 1][2] = b;
}

void LBAudio::lights(uint8_t r, uint8_t g, uint8_t b) {
  light(1, r, g, b);
  light(2, r, g, b);
  showLights();
}

// WS2812-type lights: 24 bits each, green first, 800 kHz. Sent with the RMT peripheral.
void LBAudio::showLights() {
  if (_b.rgb < 0 || _b.rgbCount == 0) return;
  if (!_rmtReady) {
    if (!rmtInit(_b.rgb, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000)) return;   // 0.1 us per tick
    _rmtReady = true;
  }
  rmt_data_t sym[2 * 24];
  int k = 0;
  for (uint8_t led = 0; led < _b.rgbCount && led < 2; led++) {
    const uint8_t grb[3] = {_rgb[led][1], _rgb[led][0], _rgb[led][2]};
    for (int c = 0; c < 3; c++)
      for (int bit = 7; bit >= 0; bit--) {
        bool one = grb[c] & (1 << bit);
        sym[k].level0 = 1; sym[k].duration0 = one ? 8 : 4;
        sym[k].level1 = 0; sym[k].duration1 = one ? 4 : 8;
        k++;
      }
  }
  rmtWrite(_b.rgb, sym, k, 100);
}

int LBAudio::readKeyAdc() {
  if (_b.keyAdc < 0) return -1;
  int sum = 0;
  for (int i = 0; i < 10; i++) sum += analogRead(_b.keyAdc);
  return sum / 10;
}

void LBAudio::setButtonLevels(int released, int centerBelow, int plusBelow) {
  _btnReleased = released; _btnCenter = centerBelow; _btnPlus = plusBelow;
}

// Just after a press the value is still falling, so wait until 4 readings in a row agree.
LBButton LBAudio::button() {
  if (_b.keyAdc < 0) return LB_BUTTON_NONE;
  int last = readKeyAdc();
  if (last >= _btnReleased) return LB_BUTTON_NONE;
  int same = 0;
  for (int i = 0; i < 40; i++) {
    delay(4);
    int now = readKeyAdc();
    if (now >= _btnReleased) return LB_BUTTON_NONE;
    same = abs(now - last) < 60 ? same + 1 : 0;
    last = now;
    if (same >= 4) return now < _btnCenter ? LB_BUTTON_CENTER : now < _btnPlus ? LB_BUTTON_PLUS : LB_BUTTON_MINUS;
  }
  return LB_BUTTON_NONE;
}

LBButton LBAudio::buttonPressed() {
  if (_b.keyAdc < 0) return LB_BUTTON_NONE;
  if (_btnDown) {                                  // wait for the release with one quick reading
    if (readKeyAdc() >= _btnReleased) _btnDown = false;
    return LB_BUTTON_NONE;
  }
  LBButton b = button();
  if (b != LB_BUTTON_NONE) _btnDown = true;
  return b;
}
