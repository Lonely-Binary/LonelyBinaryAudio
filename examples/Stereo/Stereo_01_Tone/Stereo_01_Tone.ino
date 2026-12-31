/*
  Stereo Audio board - 01 Tone
  Plays the scale do re mi ... on LINE OUT, again and again.

  Plug powered speakers (or an amplifier) into LINE OUT. Earphones work but are quiet.
  Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>

LBAudio audio(LB_S3_STEREO);

const float NOTES[] = {523.25, 587.33, 659.25, 698.46, 783.99, 880.00, 987.77, 1046.50};   // C5 .. C6

void setup() {
  Serial.begin(115200);
  if (!audio.begin(24000)) {                 // 24 kHz sample rate
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setVolume(70);                       // 0..100, start low
}

void loop() {
  for (float hz : NOTES) {
    audio.tone(hz, 300);                     // frequency in Hz, length in ms
    audio.silence(50);
  }
  audio.silence(1000);
}
