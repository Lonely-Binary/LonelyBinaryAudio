/*
  Stereo Audio board - 04 Hear the microphone live
  Mixes MIC IN into LINE OUT inside the codec, so there is no delay.
  Play music into LINE IN at the same time and you have a karaoke mixer:
  set PASS_LINE_IN to true to hear LINE IN instead of the microphone.

  Serial Monitor: ] louder, [ quieter.
  Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>

const bool PASS_LINE_IN = false;

LBAudio audio(LB_S3_STEREO);
int level = 2;                               // 0 = loudest ... 7 = quietest

void setup() {
  Serial.begin(115200);
  if (!audio.begin(48000)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setInput(PASS_LINE_IN ? LB_INPUT_LINE : LB_INPUT_MIC);
  audio.setInputGain(PASS_LINE_IN ? 0 : 12);
  audio.setVolume(80);
  audio.monitor(true, level);
  Serial.println("] louder, [ quieter");
}

void loop() {
  audio.silence(20);                         // keeps the output running
  if (Serial.available()) {
    char c = Serial.read();
    if (c == ']' && level > 0) level--;
    if (c == '[' && level < 7) level++;
    audio.monitor(true, level);
    Serial.printf("level %d\n", level);
  }
}
