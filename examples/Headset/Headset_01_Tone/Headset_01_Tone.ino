/*
  Headset Audio board - 01 Tone
  Plays the scale do re mi ... in the earphones.

  Plug in a phone headset (4-pole plug). No sound? Move the CTIA/OMTP switch to the other side.
  Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>

LBAudio audio(LB_S3_HEADSET);

const float NOTES[] = {523.25, 587.33, 659.25, 698.46, 783.99, 880.00, 987.77, 1046.50};

void setup() {
  Serial.begin(115200);
  if (!audio.begin(24000)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setVolume(50);                       // earphones are loud: start low
}

void loop() {
  for (float hz : NOTES) {
    audio.tone(hz, 300);
    audio.silence(50);
  }
  audio.silence(1000);
}
