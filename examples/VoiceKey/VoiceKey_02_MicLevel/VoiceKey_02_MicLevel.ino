/*
  VoiceKey board - 02 Microphone level
  Plug a microphone into the jack. The two lights show how loud the sound is:
  green = quiet, yellow = speaking, red = too loud. The Serial Monitor prints the level.

  The board has no microphone of its own and no sound output.
  Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>

LBAudio audio(LB_S3_VOICEKEY);
int16_t buffer[2 * 320];                     // 20 ms at 16 kHz

void setup() {
  Serial.begin(115200);
  if (!audio.begin(16000)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setInputGain(18);                    // dB, 0..24
}

void loop() {
  size_t n = audio.read(buffer, 320);
  long peak = 0;
  for (size_t i = 0; i < 2 * n; i++) peak = max(peak, (long)abs(buffer[i]));

  int percent = peak * 100 / 32767;
  if (percent > 90) audio.lights(80, 0, 0);
  else if (percent > 10) audio.lights(60, 40, 0);
  else audio.lights(0, 8 + percent * 4, 0);

  static uint32_t last = 0;
  if (millis() - last > 200) {
    last = millis();
    Serial.printf("level %3d %%\n", percent);
  }
}
