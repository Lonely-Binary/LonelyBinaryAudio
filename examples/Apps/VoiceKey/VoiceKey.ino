/*
  VoiceKey - a microphone and two keys for coding by voice with an AI agent in the terminal
  One USB cable, no driver. The computer sees a microphone, a keyboard and a serial port.

    hold KEY1    talk: holds the dictation key (factory: Space) - light 1 is red
    KEY2 click   Enter         (send / accept)
    KEY2 double  Esc           (interrupt / decline)
    KEY2 long    Shift+Tab     (next permission mode)
    light 2      what the agent is doing: blue = working, yellow blinking = it needs you,
                 green = finished. The computer sets it with tools/voicekey/voicekey-status
                 (see the README there for the hook settings of each agent).

  Set-up on the computer:
    1. Sound input: choose "TinyUSB UAC1" (that is this board) as the system microphone.
    2. Turn on voice dictation in your agent. If it listens while Space is held, you are done.
       If it starts and stops on a key press instead, type:  set 1 talk SPACE
    3. Optional: install the status light (tools/voicekey).

  Everything can be changed on the board's serial port (any serial monitor), no upload:
    show                         what the keys do, and the settings
    set 1 hold RIGHT_ALT         KEY1 holds a key while pressed
    set 1 talk CTRL+T            KEY1 sends the key when pressed and again when released
    set 2 click ENTER            gestures: hold, talk, click, double, long
    set 2 double TEXT:/clear     types a text
    clear 2 long                 remove one action
    gain 18                      microphone gain, 0..24 dB
    mute on | mute off           on: the microphone is silent unless KEY1 is held
    status working | waiting | done | idle      light 2 (this is what the hooks send)
    reset                        back to the factory settings
  Key names: letters, digits, ENTER ESC TAB SPACE BACKSPACE DELETE UP DOWN LEFT RIGHT HOME END
  PAGEUP PAGEDOWN F1..F24, with CTRL SHIFT ALT CMD (also WIN, OPTION, RIGHT_...) joined by +.

  Board: ESP32S3 Dev Module, USB Mode: USB-OTG (TinyUSB), USB CDC On Boot: Disabled.
  Plug the cable into the port marked USB (not UART). To upload again: hold BOOT, tap RESET.
*/
#define APP_VERSION "1.0.0"
#include <LonelyBinaryAudio.h>
#include <USB.h>
#include <USBHIDKeyboard.h>
#include <USBCDC.h>
#include <USBAudioCard.h>
#include <Preferences.h>

const uint32_t SAMPLE_RATE = 48000;
const uint32_t LONG_MS = 600;                // held this long: long press
const uint32_t DOUBLE_MS = 300;              // second click within this time: double click

LBAudio audio(LB_S3_VOICEKEY);
USBHIDKeyboard keyboard;
USBAudioCard usbMic(SAMPLE_RATE, UAC_BPS_16, UAC_SPK_NONE, UAC_MIC_MONO);
Preferences settings;
USBCDC usbSerial;                            // the serial port for the settings, on the same cable

enum Gesture { HOLD, TALK, CLICK, DOUBLE, LONG, GESTURES };
const char *GESTURE_NAMES[GESTURES] = {"hold", "talk", "click", "double", "long"};
const char *FACTORY[2][GESTURES] = {
  {"SPACE", "", "", "", ""},                 // KEY1: hold to talk
  {"", "", "ENTER", "ESC", "SHIFT+TAB"},     // KEY2: accept, interrupt, next mode
};
String action[2][GESTURES];
int micGain = 18;                            // dB
bool muteUnlessTalking = false;

enum Status { IDLE, WORKING, WAITING, DONE };
const char *STATUS_NAMES[] = {"idle", "working", "waiting", "done"};
volatile Status agent = IDLE;
uint32_t statusAt = 0;
volatile bool talking = false;

struct Name { const char *name; uint8_t code; };
const Name MODIFIERS[] = {
  {"CTRL", KEY_LEFT_CTRL}, {"SHIFT", KEY_LEFT_SHIFT}, {"ALT", KEY_LEFT_ALT}, {"OPTION", KEY_LEFT_ALT},
  {"CMD", KEY_LEFT_GUI}, {"WIN", KEY_LEFT_GUI}, {"GUI", KEY_LEFT_GUI},
  {"RIGHT_CTRL", KEY_RIGHT_CTRL}, {"RIGHT_SHIFT", KEY_RIGHT_SHIFT}, {"RIGHT_ALT", KEY_RIGHT_ALT},
  {"RIGHT_OPTION", KEY_RIGHT_ALT}, {"RIGHT_CMD", KEY_RIGHT_GUI}, {"RIGHT_WIN", KEY_RIGHT_GUI},
};
const Name KEYS[] = {
  {"ENTER", KEY_RETURN}, {"ESC", KEY_ESC}, {"TAB", KEY_TAB}, {"SPACE", ' '}, {"BACKSPACE", KEY_BACKSPACE},
  {"DELETE", KEY_DELETE}, {"UP", KEY_UP_ARROW}, {"DOWN", KEY_DOWN_ARROW}, {"LEFT", KEY_LEFT_ARROW},
  {"RIGHT", KEY_RIGHT_ARROW}, {"HOME", KEY_HOME}, {"END", KEY_END}, {"PAGEUP", KEY_PAGE_UP},
  {"PAGEDOWN", KEY_PAGE_DOWN},
};

// Turns one word such as "SHIFT", "ENTER", "F13" or "a" into a key code. 0 = unknown.
uint8_t keyCode(String word) {
  word.toUpperCase();
  for (const Name &m : MODIFIERS) if (word == m.name) return m.code;
  for (const Name &k : KEYS) if (word == k.name) return k.code;
  if (word.length() >= 2 && word[0] == 'F') {
    int n = word.substring(1).toInt();
    if (n >= 1 && n <= 12) return KEY_F1 + n - 1;
    if (n >= 13 && n <= 24) return KEY_F13 + n - 13;
  }
  if (word.length() == 1) return (uint8_t)tolower(word[0]);
  return 0;
}

// Presses every key of "CMD+SHIFT+A". Returns false if a word is not a key name.
bool pressCombo(const String &combo, bool reallyPress = true) {
  int from = 0;
  while (from <= (int)combo.length()) {
    int plus = combo.indexOf('+', from);
    if (plus < 0) plus = combo.length();
    String word = combo.substring(from, plus);
    uint8_t code = keyCode(word);
    if (code == 0) return false;
    if (reallyPress) keyboard.press(code);
    from = plus + 1;
  }
  return true;
}

bool valid(const String &a) {
  return a.startsWith("TEXT:") ? a.length() > 5 : pressCombo(a, false);
}

void run(const String &a) {                  // a click, double or long action
  if (a == "") return;
  if (a.startsWith("TEXT:")) { keyboard.print(a.substring(5)); return; }
  pressCombo(a);
  delay(40);
  keyboard.releaseAll();
}

void load() {
  for (int k = 0; k < 2; k++)
    for (int g = 0; g < GESTURES; g++) {
      String name = String(k + 1) + GESTURE_NAMES[g];
      action[k][g] = settings.getString(name.c_str(), FACTORY[k][g]);
    }
  micGain = settings.getInt("gain", 18);
  muteUnlessTalking = settings.getBool("mute", false);
  audio.setInputGain(micGain);
}

void show() {
  for (int k = 0; k < 2; k++) {
    usbSerial.printf("KEY%d:", k + 1);
    for (int g = 0; g < GESTURES; g++)
      if (action[k][g] != "") usbSerial.printf("  %s = %s", GESTURE_NAMES[g], action[k][g].c_str());
    usbSerial.println();
  }
  usbSerial.printf("gain %d   mute %s   status %s   VoiceKey %s\n", micGain, muteUnlessTalking ? "on" : "off", STATUS_NAMES[agent], APP_VERSION);
}

void command(String line) {
  line.trim();
  if (line == "show") { show(); return; }
  if (line == "reset") { settings.clear(); load(); show(); return; }
  if (line.startsWith("status ")) {          // sent by the computer: no answer, so nothing piles up unread
    for (int i = 0; i < 4; i++) if (line.substring(7) == STATUS_NAMES[i]) { agent = (Status)i; statusAt = millis(); }
    return;
  }
  if (line.startsWith("gain ")) {
    micGain = constrain(line.substring(5).toInt(), 0, 24);
    settings.putInt("gain", micGain);
    audio.setInputGain(micGain);
    show();
    return;
  }
  if (line == "mute on" || line == "mute off") {
    muteUnlessTalking = line == "mute on";
    settings.putBool("mute", muteUnlessTalking);
    show();
    return;
  }
  bool set = line.startsWith("set "), clear = line.startsWith("clear ");
  int key = set || clear ? line.substring(set ? 4 : 6, set ? 5 : 7).toInt() : 0;
  String rest = line.substring(set ? 6 : 8);
  int space = rest.indexOf(' ');
  String gestureName = space < 0 ? rest : rest.substring(0, space);
  String what = space < 0 ? "" : rest.substring(space + 1);
  what.trim();
  int g = -1;
  for (int i = 0; i < GESTURES; i++) if (gestureName == GESTURE_NAMES[i]) g = i;
  if ((!set && !clear) || key < 1 || key > 2 || g < 0 || (set && !valid(what)) || (set && g <= TALK && what.startsWith("TEXT:"))) {
    usbSerial.println("not understood. Examples:  show   set 1 hold SPACE   set 1 talk SPACE   set 2 click ENTER   clear 2 long   gain 18   mute on   reset");
    return;
  }
  if (!what.startsWith("TEXT:")) what.toUpperCase();
  action[key - 1][g] = set ? what : "";
  if (set && g <= TALK) {                    // a key is a hold key or a talk key, not both
    int other = g == HOLD ? TALK : HOLD;
    action[key - 1][other] = "";
    settings.putString((String(key) + GESTURE_NAMES[other]).c_str(), "");
  }
  settings.putString((String(key) + GESTURE_NAMES[g]).c_str(), action[key - 1][g]);
  show();
}

// Watches one key and reports its gestures.
struct KeyWatch {
  bool down = false, longSent = false, holding = false;
  uint32_t downAt = 0, upAt = 0;
  int clicks = 0;
  void update(int k, bool pressed) {
    uint32_t now = millis();
    if (action[k][HOLD] != "") {             // hold key: just follows the finger
      if (pressed && !holding) { pressCombo(action[k][HOLD]); holding = true; }
      if (!pressed && holding) { keyboard.releaseAll(); holding = false; }
      return;
    }
    if (action[k][TALK] != "") {             // talk key: one press to start, one more to stop
      if (pressed && !holding && now - upAt > 150) { run(action[k][TALK]); holding = true; downAt = now; }
      if (!pressed && holding && now - downAt > 150) { run(action[k][TALK]); holding = false; upAt = now; }
      return;
    }
    if (pressed && !down) { down = true; downAt = now; longSent = false; }
    if (down && pressed && !longSent && now - downAt > LONG_MS) { run(action[k][LONG]); longSent = true; clicks = 0; }
    if (!pressed && down) {
      down = false;
      if (!longSent && now - downAt > 20) { clicks++; upAt = now; }
    }
    if (clicks == 2) { run(action[k][DOUBLE]); clicks = 0; }
    // one click: wait to see if a second one follows, unless there is no double action
    if (clicks == 1 && !down && (action[k][DOUBLE] == "" || now - upAt > DOUBLE_MS)) { run(action[k][CLICK]); clicks = 0; }
  }
};
KeyWatch watch[2];

void micTask(void *) {
  static int16_t stereo[2 * 48], mono[48];
  while (true) {
    size_t n = audio.read(stereo, 48);       // 1 ms
    bool silent = muteUnlessTalking && !talking;
    for (size_t i = 0; i < n; i++) mono[i] = silent ? 0 : constrain(stereo[2 * i] + stereo[2 * i + 1], -32768, 32767);
    if (n) usbMic.write(mono, n * 2);
  }
}

void setup() {
  settings.begin("voicekey");
  bool ok = audio.begin(SAMPLE_RATE);
  load();
  audio.setInput(LB_INPUT_MIC);
  audio.setInputGain(micGain);
  USB.serialNumber("VOICEKEY");              // gives the serial port a fixed name, which the status tool looks for
  USB.productName("Lonely Binary VoiceKey");
  USB.manufacturerName("Lonely Binary");
  keyboard.begin();
  usbMic.begin();
  usbSerial.begin();
  USB.begin();
  if (!ok) while (true) { audio.lights(60, 0, 0); delay(300); audio.lights(0, 0, 0); delay(300); }
  xTaskCreatePinnedToCore(micTask, "mic", 4096, nullptr, 5, nullptr, 1);
}

void loop() {
  static String line;
  while (usbSerial.available()) {
    char c = usbSerial.read();
    if (c == '\n' || c == '\r') { if (line != "") command(line); line = ""; }
    else if (line.length() < 80) line += c;
  }
  bool k1 = audio.key(1), k2 = audio.key(2);
  watch[0].update(0, k1);
  watch[1].update(1, k2);
  talking = watch[0].holding;

  // light 1: red while talking
  audio.light(1, talking ? 80 : 2, talking ? 0 : 2, talking ? 0 : 2);

  // light 2: the agent
  uint32_t now = millis(), since = now - statusAt;
  if (agent == DONE && since > 60000) agent = IDLE;      // green fades after a minute
  if (agent == WORKING && since > 30 * 60000) agent = IDLE;   // no news for half an hour: the session is gone
  int wave = abs((int)(now % 2000) - 1000) * 60 / 1000;  // 0..60..0 every 2 seconds
  switch (agent) {
    case WORKING: audio.light(2, 0, 0, 10 + wave); break;                       // blue, breathing
    case WAITING: (now / 300) % 2 ? audio.light(2, 90, 60, 0) : audio.light(2, 0, 0, 0); break;   // yellow, blinking
    case DONE:    audio.light(2, 0, 60, 0); break;                              // green
    default:      audio.light(2, k2 ? 20 : 0, k2 ? 20 : 0, k2 ? 20 : 0);
  }
  audio.showLights();
  delay(5);
}
