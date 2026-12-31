/*
  VoiceKey board - 05 Mute key for video meetings
  One USB cable: the computer gets a microphone and a two-key keyboard.

    tap  KEY1  -> mute / unmute in the meeting app.   Light 1: red = muted, green = live
    tap  KEY2  -> raise or lower your hand
    hold KEY2  -> camera on / off (hold for a second)

  Pick your meeting app and your computer below. The keys send the app's own shortcuts,
  so the meeting window must be the active window.
  The light follows the key, not the app: if you mute with the mouse, tap KEY1 twice
  to bring the light back in step. START_MUTED says how you join meetings.
  With MUTE_SOUND_TOO the microphone itself goes silent while muted, whatever the app does.

  Board: ESP32S3 Dev Module, USB Mode: USB-OTG (TinyUSB), USB CDC On Boot: Disabled.
  Plug the cable into the port marked USB (not UART). To upload again: hold BOOT, tap RESET.
*/
#include <LonelyBinaryAudio.h>
#include <USB.h>
#include <USBHIDKeyboard.h>
#include <USBAudioCard.h>

enum App { ZOOM, TEAMS, MEET };
const App APP = ZOOM;
const bool MAC = true;                       // false for Windows and Linux
const bool START_MUTED = true;
const bool MUTE_SOUND_TOO = true;
const uint8_t MIC_GAIN_DB = 18;
const uint32_t SAMPLE_RATE = 48000;

// A shortcut: up to two modifier keys and one key. 0 = not used.
struct Shortcut { uint8_t mod1, mod2, key; };
//                         mute                        hand                         camera
const Shortcut MAC_KEYS[3][3] = {
  /* Zoom  */ {{KEY_LEFT_GUI, KEY_LEFT_SHIFT, 'a'}, {KEY_LEFT_ALT, 0, 'y'},            {KEY_LEFT_GUI, KEY_LEFT_SHIFT, 'v'}},
  /* Teams */ {{KEY_LEFT_GUI, KEY_LEFT_SHIFT, 'm'}, {KEY_LEFT_GUI, KEY_LEFT_SHIFT, 'k'}, {KEY_LEFT_GUI, KEY_LEFT_SHIFT, 'o'}},
  /* Meet  */ {{KEY_LEFT_GUI, 0, 'd'},              {KEY_LEFT_CTRL, KEY_LEFT_GUI, 'h'}, {KEY_LEFT_GUI, 0, 'e'}},
};
const Shortcut PC_KEYS[3][3] = {
  /* Zoom  */ {{KEY_LEFT_ALT, 0, 'a'},               {KEY_LEFT_ALT, 0, 'y'},              {KEY_LEFT_ALT, 0, 'v'}},
  /* Teams */ {{KEY_LEFT_CTRL, KEY_LEFT_SHIFT, 'm'}, {KEY_LEFT_CTRL, KEY_LEFT_SHIFT, 'k'}, {KEY_LEFT_CTRL, KEY_LEFT_SHIFT, 'o'}},
  /* Meet  */ {{KEY_LEFT_CTRL, 0, 'd'},              {KEY_LEFT_CTRL, KEY_LEFT_ALT, 'h'},  {KEY_LEFT_CTRL, 0, 'e'}},
};

LBAudio audio(LB_S3_VOICEKEY);
USBHIDKeyboard keyboard;
USBAudioCard usbMic(SAMPLE_RATE, UAC_BPS_16, UAC_SPK_NONE, UAC_MIC_MONO);
volatile bool muted = START_MUTED;

void send(int which) {                       // 0 mute, 1 hand, 2 camera
  const Shortcut &s = MAC ? MAC_KEYS[APP][which] : PC_KEYS[APP][which];
  if (s.mod1) keyboard.press(s.mod1);
  if (s.mod2) keyboard.press(s.mod2);
  keyboard.press(s.key);
  delay(40);
  keyboard.releaseAll();
}

// The sound runs in its own task so that a key press never makes it stutter.
void micTask(void *) {
  static int16_t stereo[2 * 48], mono[48];
  while (true) {
    size_t n = audio.read(stereo, 48);       // 1 ms
    for (size_t i = 0; i < n; i++) {
      int v = constrain(stereo[2 * i] + stereo[2 * i + 1], -32768, 32767);
      mono[i] = (MUTE_SOUND_TOO && muted) ? 0 : v;
    }
    if (n) usbMic.write(mono, n * 2);
  }
}

void setup() {
  bool ok = audio.begin(SAMPLE_RATE);
  audio.setInputGain(MIC_GAIN_DB);
  USB.productName("Lonely Binary VoiceKey");
  USB.manufacturerName("Lonely Binary");
  keyboard.begin();
  usbMic.begin();
  USB.begin();
  if (!ok) while (true) { audio.lights(60, 0, 0); delay(300); audio.lights(0, 0, 0); delay(300); }
  xTaskCreatePinnedToCore(micTask, "mic", 4096, nullptr, 5, nullptr, 1);
}

void loop() {
  static bool k1Was = false;
  static uint32_t k2DownAt = 0, flashUntil = 0;
  static bool k2Held = false;

  bool k1 = audio.key(1);
  if (k1 && !k1Was) { muted = !muted; send(0); }
  k1Was = k1;

  bool k2 = audio.key(2);
  if (k2 && k2DownAt == 0) { k2DownAt = millis(); k2Held = false; }
  if (k2 && !k2Held && millis() - k2DownAt > 1000) { send(2); k2Held = true; flashUntil = millis() + 300; }
  if (!k2 && k2DownAt != 0) {
    if (!k2Held && millis() - k2DownAt > 20) { send(1); flashUntil = millis() + 300; }
    k2DownAt = 0;
  }

  audio.light(1, muted ? 60 : 0, muted ? 0 : 40, 0);
  audio.light(2, 0, 0, millis() < flashUntil ? 80 : 2);
  audio.showLights();
  delay(10);
}
