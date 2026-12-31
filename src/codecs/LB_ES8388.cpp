#include "LB_ES8388.h"

bool LB_ES8388::writeReg(uint8_t reg, uint8_t value) {
  _wire->beginTransmission(_addr);
  _wire->write(reg);
  _wire->write(value);
  return _wire->endTransmission() == 0;
}

int LB_ES8388::readReg(uint8_t reg) {
  _wire->beginTransmission(_addr);
  _wire->write(reg);
  if (_wire->endTransmission(false) != 0) return -1;
  if (_wire->requestFrom(_addr, (uint8_t)1) != 1) return -1;
  return _wire->read();
}

bool LB_ES8388::begin(TwoWire &wire, uint8_t address) {
  _wire = &wire;
  _addr = address;
  _wire->beginTransmission(_addr);
  if (_wire->endTransmission() != 0) return false;

  // The codec keeps its power when the ESP32 resets: clear its registers and state
  // machines first, otherwise some starts record a distorted signal.
  writeReg(0, 0x80);
  delay(5);
  writeReg(0, 0x00);
  writeReg(2, 0xFF);
  delay(5);

  writeReg(25, 0x24);   // DAC muted while setting up
  writeReg(1, 0x50);    // analog, bias and reference on
  writeReg(2, 0x00);
  writeReg(8, 0x00);    // I2S slave
  writeReg(3, 0xFF);    // ADC off while setting up
  writeReg(4, 0xC0);    // DAC off while setting up
  writeReg(0, 0x16);    // ADC and DAC share one sample rate

  // ADC
  selectInput(1);
  writeReg(11, 0x02);   // stereo
  writeReg(12, 0x0C);   // standard I2S, 16-bit
  writeReg(13, 0x02);   // MCLK = 256 x Fs
  writeReg(15, 0x20);   // not muted, soft ramp
  writeReg(16, 0x00);   // digital volume 0 dB
  writeReg(17, 0x00);
  writeReg(18, 0x00);   // ALC off
  writeReg(22, 0x00);   // noise gate off

  // DAC
  writeReg(23, 0x18);   // standard I2S, 16-bit
  writeReg(24, 0x02);   // MCLK = 256 x Fs
  writeReg(26, 0x00);   // digital volume 0 dB
  writeReg(27, 0x00);
  writeReg(38, 0x00);
  writeReg(39, 0x90);   // left DAC to left mixer
  writeReg(42, 0x90);   // right DAC to right mixer
  writeReg(43, 0x80);   // ADC and DAC share LRCK
  writeReg(45, 0x00);
  setOutputStep(24);

  writeReg(3, 0x08);    // ADC and inputs on, chip microphone bias off (the boards have their own)
  writeReg(4, 0x30);    // DAC and OUT1 on, OUT2 off
  writeReg(2, 0xF0);    // restart the digital blocks with the final settings
  delay(5);
  writeReg(2, 0x00);
  return true;
}

void LB_ES8388::selectInput(uint8_t pair) {
  writeReg(9, (_gain << 4) | _gain);
  writeReg(10, pair == 2 ? 0x50 : 0x00);
}

void LB_ES8388::setInputGain(uint8_t dB) {
  _gain = dB / 3;
  if (_gain > 8) _gain = 8;
  writeReg(9, (_gain << 4) | _gain);
}

void LB_ES8388::setOutputStep(uint8_t step) {
  if (step > 33) step = 33;
  writeReg(46, step);
  writeReg(47, step);
}

void LB_ES8388::muteOutput(bool muted) { writeReg(25, muted ? 0x24 : 0x20); }

void LB_ES8388::enableOutput(bool on) { writeReg(4, on ? 0x30 : 0xC0); }

void LB_ES8388::monitorInput(bool on, uint8_t level) {
  if (level > 7) level = 7;
  if (!on) {
    writeReg(39, 0x90);
    writeReg(42, 0x90);
    return;
  }
  writeReg(38, 0x1B);                             // mixers take the selected input after its gain stage
  writeReg(39, 0xC0 | (level << 3));              // DAC + input to left mixer
  writeReg(42, 0xC0 | (level << 3));              // DAC + input to right mixer
}
