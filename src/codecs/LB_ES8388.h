// ES8388 stereo codec, used as an I2S slave: 16-bit, MCLK = 256 x sample rate.
#pragma once
#include <Arduino.h>
#include <Wire.h>

class LB_ES8388 {
public:
  // The I2S clocks must already be running. Returns false if the chip does not answer.
  bool begin(TwoWire &wire = Wire, uint8_t address = 0x10);
  void selectInput(uint8_t pair);        // 1 = LIN1/RIN1, 2 = LIN2/RIN2
  void setInputGain(uint8_t dB);         // 0..24 dB in 3 dB steps
  void setOutputStep(uint8_t step);      // OUT1: 0..33, 30 = 0 dB, 1.5 dB per step
  void muteOutput(bool muted);
  void enableOutput(bool on);            // power the DAC and OUT1
  // Mix the selected input straight into the output (no delay).
  // level 0 (loudest, +6 dB) .. 7 (-15 dB).
  void monitorInput(bool on, uint8_t level = 2);
  bool writeReg(uint8_t reg, uint8_t value);
  int readReg(uint8_t reg);              // -1 on error
private:
  TwoWire *_wire = nullptr;
  uint8_t _addr = 0x10;
  uint8_t _gain = 0;
};
