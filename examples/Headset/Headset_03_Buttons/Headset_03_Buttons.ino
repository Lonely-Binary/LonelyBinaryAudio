/*
  Headset Audio board - 03 Remote buttons
  Shows which button of the headset remote you pressed: CENTER, + or -.

  The three buttons give three different voltages on one pin, and headsets differ.
  This sketch prints the measured value for every press. If a button is reported wrong,
  press each button a few times, note the values, and put limits between them below.
  The same three numbers go into audio.setButtonLevels() in your own sketches.
  Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>

const int RELEASED = 930;                    // at or above this: nothing pressed
const int CENTER_BELOW = 480;                // below this: CENTER
const int PLUS_BELOW = 760;                  // below this: +, otherwise -

LBAudio audio(LB_S3_HEADSET);

void setup() {
  Serial.begin(115200);
  if (!audio.begin(16000)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setVolume(50);
  audio.setButtonLevels(RELEASED, CENTER_BELOW, PLUS_BELOW);
  Serial.printf("Nothing pressed reads %d. Press a button on the headset remote...\n", audio.readKeyAdc());
}

void loop() {
  LBButton b = audio.buttonPressed();
  if (b == LB_BUTTON_NONE) { delay(5); return; }
  int value = audio.readKeyAdc();
  const char *name = b == LB_BUTTON_CENTER ? "CENTER" : b == LB_BUTTON_PLUS ? "+" : "-";
  Serial.printf("%s pressed   value = %d\n", name, value);
  audio.tone(b == LB_BUTTON_CENTER ? 880 : b == LB_BUTTON_PLUS ? 1175 : 660, 80);
}
