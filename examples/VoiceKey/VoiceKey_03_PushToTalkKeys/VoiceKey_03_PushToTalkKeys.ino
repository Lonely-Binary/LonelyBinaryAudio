/*
  VoiceKey board - 03 Push-to-talk keys for dictation
  The computer sees the board as a USB keyboard:
    hold KEY1  -> holds your dictation shortcut (light turns red while you speak)
    tap  KEY2  -> Enter         hold KEY2 for a second -> Esc

  Set TALK_KEY to the "hold to talk" shortcut of your dictation app
  (the default here is Right Option, used by several Mac dictation tools).
  This sketch sends keys only. The sound still comes from your computer's own microphone.

  Board: ESP32S3 Dev Module, USB Mode: USB-OTG (TinyUSB). Plug the cable into the
  USB port marked USB (not UART). To upload again later: hold BOOT, tap RESET.
*/
#include <LonelyBinaryAudio.h>
#include <USB.h>
#include <USBHIDKeyboard.h>

const uint8_t TALK_KEY = KEY_RIGHT_ALT;      // Right Option on a Mac

LBAudio audio(LB_S3_VOICEKEY);
USBHIDKeyboard keyboard;

void setup() {
  keyboard.begin();
  USB.begin();
  audio.begin(16000);
  audio.lights(4, 4, 4);
}

void loop() {
  static bool talking = false;
  bool k1 = audio.key(1);
  if (k1 && !talking) { keyboard.press(TALK_KEY); talking = true; }
  if (!k1 && talking) { keyboard.release(TALK_KEY); talking = false; }
  audio.light(1, talking ? 80 : 4, talking ? 0 : 4, talking ? 0 : 4);

  static uint32_t downAt = 0;
  static bool sentEsc = false;
  bool k2 = audio.key(2);
  if (k2 && downAt == 0) { downAt = millis(); sentEsc = false; }
  if (k2 && !sentEsc && millis() - downAt > 1000) {       // long hold: Esc
    keyboard.write(KEY_ESC);
    sentEsc = true;
    audio.light(2, 80, 30, 0);
  }
  if (!k2 && downAt != 0) {
    if (!sentEsc && millis() - downAt > 20) {             // short tap: Enter
      keyboard.write(KEY_RETURN);
      audio.light(2, 0, 80, 0);
      audio.showLights();
      delay(120);
    }
    downAt = 0;
    audio.light(2, 4, 4, 4);
  }
  audio.showLights();
  delay(5);
}
