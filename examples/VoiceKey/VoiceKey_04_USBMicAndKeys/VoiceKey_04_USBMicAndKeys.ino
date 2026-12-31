/*
  VoiceKey board - 04 USB microphone + two keys (voice typing for AI coding)
  One USB cable, no driver. The computer sees two things at once:

    a microphone  (listed as "TinyUSB UAC1") - whatever is plugged into the MIC / LINE jack
    a keyboard    with two keys:
        hold KEY1  -> holds your dictation shortcut; light 1 is red while you speak
        tap  KEY2  -> Enter (send)       hold KEY2 for a second -> Esc (cancel)

  Setup on the computer:
    1. Pick "TinyUSB UAC1" as the microphone in your dictation app or in the system.
       (The ESP32 core fixes this name; the USB device itself is "Lonely Binary VoiceKey".)
    2. Set the app's "hold to talk" shortcut to the key in TALK_KEY (default: Right Option).
  Then: hold KEY1, speak, let go, tap KEY2.

  MUTE_UNLESS_TALKING true: the microphone sends silence unless KEY1 is held, so nothing
  is heard by the computer between two dictations.
  Light 2 shows how loud the microphone is (green), so you can see it works.

  Board: ESP32S3 Dev Module, USB Mode: USB-OTG (TinyUSB), USB CDC On Boot: Disabled.
  Plug the cable into the port marked USB (not UART). To upload again: hold BOOT, tap RESET.
*/
#include <LonelyBinaryAudio.h>
#include <USB.h>
#include <USBHIDKeyboard.h>
#include <USBAudioCard.h>

const uint8_t TALK_KEY = KEY_RIGHT_ALT;      // Right Option on a Mac. Other choices: KEY_F13, KEY_RIGHT_CTRL ...
const bool MUTE_UNLESS_TALKING = false;
const uint8_t MIC_GAIN_DB = 18;              // 0..24. Lower it if the sound distorts.
const uint32_t SAMPLE_RATE = 48000;

LBAudio audio(LB_S3_VOICEKEY);
USBHIDKeyboard keyboard;
USBAudioCard usbMic(SAMPLE_RATE, UAC_BPS_16, UAC_SPK_NONE, UAC_MIC_MONO);

const int FRAMES = SAMPLE_RATE / 1000;       // 1 ms of sound per round
int16_t stereo[2 * 48];
int16_t mono[48];
volatile bool talking = false;
volatile int loudness = 0;                   // 0..255 for light 2

// The sound runs in its own task so that a key press never makes it stutter.
void micTask(void *) {
  int peak = 0, rounds = 0;
  while (true) {
    size_t n = audio.read(stereo, FRAMES);
    for (size_t i = 0; i < n; i++) {
      int v = stereo[2 * i] + stereo[2 * i + 1];        // a mono microphone plug feeds one side only
      v = constrain(v, -32768, 32767);
      if (MUTE_UNLESS_TALKING && !talking) v = 0;
      mono[i] = v;
      peak = max(peak, abs(v));
    }
    if (n) usbMic.write(mono, n * 2);
    if (++rounds == 30) {                               // update the level 33 times a second
      loudness = min(255, peak / 64);
      peak = 0;
      rounds = 0;
    }
  }
}

void setup() {
  bool ok = audio.begin(SAMPLE_RATE);
  audio.setInput(LB_INPUT_MIC);
  audio.setInputGain(MIC_GAIN_DB);

  USB.productName("Lonely Binary VoiceKey");
  USB.manufacturerName("Lonely Binary");
  keyboard.begin();
  usbMic.begin();
  USB.begin();

  if (!ok) {                                            // codec not found: blink red forever
    while (true) { audio.lights(60, 0, 0); delay(300); audio.lights(0, 0, 0); delay(300); }
  }
  xTaskCreatePinnedToCore(micTask, "mic", 4096, nullptr, 5, nullptr, 1);
}

void loop() {
  // KEY1: hold to talk
  bool k1 = audio.key(1);
  if (k1 && !talking) { keyboard.press(TALK_KEY); talking = true; }
  if (!k1 && talking) { keyboard.release(TALK_KEY); talking = false; }
  audio.light(1, talking ? 80 : 3, talking ? 0 : 3, talking ? 0 : 3);

  // KEY2: tap = Enter, hold 1 second = Esc
  static uint32_t downAt = 0, flashUntil = 0;
  static bool sentEsc = false;
  static uint8_t flash[3] = {0, 0, 0};
  bool k2 = audio.key(2);
  if (k2 && downAt == 0) { downAt = millis(); sentEsc = false; }
  if (k2 && !sentEsc && millis() - downAt > 1000) {
    keyboard.write(KEY_ESC);
    sentEsc = true;
    flash[0] = 80; flash[1] = 30; flash[2] = 0;         // orange: cancelled
    flashUntil = millis() + 300;
  }
  if (!k2 && downAt != 0) {
    if (!sentEsc && millis() - downAt > 20) {
      keyboard.write(KEY_RETURN);
      flash[0] = 0; flash[1] = 0; flash[2] = 80;        // blue: sent
      flashUntil = millis() + 150;
    }
    downAt = 0;
  }
  if (millis() < flashUntil) audio.light(2, flash[0], flash[1], flash[2]);
  else audio.light(2, 0, loudness / 3, 0);
  audio.showLights();
  delay(5);
}
