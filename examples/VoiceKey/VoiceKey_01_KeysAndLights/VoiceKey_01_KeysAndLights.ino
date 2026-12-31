/*
  VoiceKey board - 01 Keys and lights
  Each key has a light under it. Hold KEY1: its light turns red. Hold KEY2: green.
  Released keys glow dim white.

  Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>

LBAudio audio(LB_S3_VOICEKEY);

void setup() {
  Serial.begin(115200);
  if (!audio.begin(16000)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
}

void loop() {
  bool k1 = audio.key(1);
  bool k2 = audio.key(2);

  if (k1) audio.light(1, 80, 0, 0); else audio.light(1, 4, 4, 4);   // red, green, blue: 0..255
  if (k2) audio.light(2, 0, 80, 0); else audio.light(2, 4, 4, 4);
  audio.showLights();

  static bool was1 = false, was2 = false;
  if (k1 != was1) Serial.println(k1 ? "KEY1 down" : "KEY1 up");
  if (k2 != was2) Serial.println(k2 ? "KEY2 down" : "KEY2 up");
  was1 = k1;
  was2 = k2;
  delay(10);
}
