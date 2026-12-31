// Lets the ESP8266Audio library (MP3, AAC, WAV decoders, web radio) play through a
// Lonely Binary audio board. Include it only in sketches that use ESP8266Audio:
//
//   #include <LonelyBinaryAudio.h>
//   #include <LB_PlayerOutput.h>
//   LBAudio audio(LB_S3_STEREO);
//   LBAudioPlayerOutput out(audio);      // give `out` to the decoder: mp3.begin(source, &out)
#pragma once
#include <AudioOutput.h>
#include "LonelyBinaryAudio.h"

class LBAudioPlayerOutput : public AudioOutput {
public:
  explicit LBAudioPlayerOutput(LBAudio &audio) : _a(audio) { hertz = 44100; channels = 2; gainF2P6 = 64; }
  bool begin() override { return true; }
  // The decoder tells us the sample rate of the file; the codec clocks follow it.
  bool SetRate(int hz) override {
    hertz = hz;
    if ((uint32_t)hz != _a.sampleRate()) { flush(); return _a.setSampleRate(hz); }
    return true;
  }
  // A decoder's loop() keeps handing over samples until one is refused. After every full
  // block (6 ms of sound) one sample is refused, so loop() returns and the sketch can look
  // at its buttons; the decoder offers the same sample again on the next loop().
  bool ConsumeSample(int16_t sample[2]) override {
    if (_pause) { _pause = false; return false; }
    int16_t s[2] = {sample[0], sample[1]};
    MakeSampleStereo16(s);
    _buf[2 * _n] = Amplify(s[0]);
    _buf[2 * _n + 1] = Amplify(s[1]);
    if (++_n == FRAMES) { flush(); _pause = true; }
    return true;
  }
  void flush() override {
    if (_n) _a.write(_buf, _n);
    frames += _n;
    _n = 0;
  }
  bool stop() override { flush(); return true; }
  uint32_t frames = 0;                 // frames played so far
private:
  static const int FRAMES = 256;
  LBAudio &_a;
  int16_t _buf[2 * FRAMES];
  int _n = 0;
  bool _pause = false;
};
