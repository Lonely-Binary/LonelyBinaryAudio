// Pin presets for the Lonely Binary audio boards.
// Each board plugs straight onto the ESP32-S3 dev board, so these pins are fixed.
#pragma once
#include <stdint.h>

enum LBAudioCodec : uint8_t { LB_CODEC_ES8388 = 0 };

struct LBAudioBoard {
  const char *name;
  LBAudioCodec codec;
  // codec control (I2C) and audio data (I2S)
  int8_t sda, scl;
  int8_t mclk, bclk, lrck;
  int8_t dout;            // ESP32 -> codec (playback), -1 if the board cannot play
  int8_t din;             // codec -> ESP32 (recording)
  // microSD card in 1-bit SD_MMC mode, -1 if the board has no card slot
  int8_t sdClk, sdCmd, sdD0;
  int8_t keyAdc;          // headset remote buttons (analog), -1 if none
  int8_t key1, key2;      // mechanical keys, HIGH when pressed, -1 if none
  int8_t rgb;             // data pin of the RGB lights, -1 if none
  uint8_t rgbCount;
  bool hasOutput;         // has a line or headphone output
  bool hasLineIn;         // has a line input next to the microphone input
  bool monoMic;           // microphone is on the left channel only
};

// Stereo Audio: LINE OUT, MIC IN, LINE IN, microSD.
constexpr LBAudioBoard LB_S3_STEREO = {
  "S3 Stereo Audio", LB_CODEC_ES8388,
  2, 1,          // SDA, SCL
  15, 7, 5,      // MCLK, BCLK, LRCK
  6, 4,          // DOUT (to codec), DIN (from codec)
  41, 40, 42,    // SD CLK, CMD, D0
  -1, -1, -1, -1, 0,
  true, true, false
};

// Headset Audio: one 4-pole headset jack (earphones + mic + remote buttons), microSD, battery charger.
constexpr LBAudioBoard LB_S3_HEADSET = {
  "S3 Headset Audio", LB_CODEC_ES8388,
  42, 1,         // SDA, SCL
  15, 7, 5,
  6, 4,
  39, 41, 40,    // SD CLK, CMD, D0
  2,             // remote buttons
  -1, -1, -1, 0,
  true, false, true
};

// VoiceKey: microphone / line input only, two mechanical keys, two RGB lights, battery charger.
constexpr LBAudioBoard LB_S3_VOICEKEY = {
  "S3 VoiceKey", LB_CODEC_ES8388,
  1, 2,          // SDA, SCL
  4, 5, 7,       // MCLK, BCLK, LRCK
  6, 15,         // DOUT is wired but the board has no output jack
  -1, -1, -1,
  -1,
  42, 41,        // KEY1, KEY2
  40, 2,         // RGB data, 2 lights
  false, false, false
};
