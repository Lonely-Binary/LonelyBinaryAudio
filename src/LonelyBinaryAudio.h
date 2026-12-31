// Lonely Binary Audio: one class for the Lonely Binary audio boards on the ESP32-S3.
//
//   #include <LonelyBinaryAudio.h>
//   LBAudio audio(LB_S3_STEREO);        // or LB_S3_HEADSET, LB_S3_VOICEKEY
//   audio.begin(16000);                 // sample rate in Hz
//
// Samples are 16-bit stereo, interleaved left, right. One "frame" is one left + one right sample.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "driver/i2s_std.h"
#include "LB_Audio_Boards.h"
#include "codecs/LB_ES8388.h"

enum LBAudioInput : uint8_t { LB_INPUT_MIC = 1, LB_INPUT_LINE = 2 };
enum LBButton : uint8_t { LB_BUTTON_NONE = 0, LB_BUTTON_CENTER, LB_BUTTON_PLUS, LB_BUTTON_MINUS };

class LBAudio {
public:
  explicit LBAudio(const LBAudioBoard &board) : _b(board) {}

  // Start the clocks and the codec. Returns false and sets error() if something is missing.
  bool begin(uint32_t sampleRate = 16000);
  void end();
  // Change the sample rate while running (output is muted during the change).
  bool setSampleRate(uint32_t sampleRate);
  uint32_t sampleRate() const { return _fs; }
  const char *error() const { return _err; }

  // Recording
  void setInput(LBAudioInput input);             // LB_INPUT_LINE only on boards with a line input
  void setInputGain(uint8_t dB);                 // 0..24 dB
  size_t read(int16_t *frames, size_t count, uint32_t timeoutMs = 1000);   // returns frames read
  void flushInput();                             // drop what was recorded so far

  // Playback (boards with an output)
  void setVolume(uint8_t percent);               // 0..100
  void mute(bool muted);
  size_t write(const int16_t *frames, size_t count, uint32_t timeoutMs = 1000);   // returns frames written
  void silence(uint32_t ms);
  void tone(float hz, uint32_t ms, float level = 0.25f);   // blocking sine beep

  // Hear the input in the output with no delay (mixed inside the codec). false turns it off.
  void monitor(bool on, uint8_t level = 2);

  // VoiceKey: the two keys and the RGB lights
  bool key(uint8_t n);                           // n = 1 or 2, true while pressed
  void light(uint8_t n, uint8_t r, uint8_t g, uint8_t b);   // n = 1 or 2; call showLights() to send
  void showLights();
  void lights(uint8_t r, uint8_t g, uint8_t b);  // both lights, sent at once

  // Headset: raw value of the remote-button input, 0..4095
  int readKeyAdc();
  // Headset: which remote button is held right now (waits a few ms for a steady reading).
  LBButton button();
  // The same, but reports each press only once: call it again and again in loop().
  LBButton buttonPressed();
  // The three limits button() uses. Headsets differ: see the example Headset_03_Buttons.
  void setButtonLevels(int released, int centerBelow, int plusBelow);

  const LBAudioBoard &board() const { return _b; }
  LB_ES8388 &codec() { return _es; }

private:
  bool startI2S(uint32_t fs);
  void stopI2S();
  LBAudioBoard _b;
  LB_ES8388 _es;
  i2s_chan_handle_t _tx = nullptr, _rx = nullptr;
  uint32_t _fs = 0;
  const char *_err = "";
  LBAudioInput _input = LB_INPUT_MIC;
  uint8_t _rgb[2][3] = {{0, 0, 0}, {0, 0, 0}};
  bool _rmtReady = false, _btnDown = false;
  int _btnReleased = 930, _btnCenter = 480, _btnPlus = 760;
};
