/*
  Board check - for any of the three audio boards
  Tests everything on the board and prints PASS or FAIL for each part on the Serial Monitor.
  Use it when a board does not behave, or to check a new board.

  1. Pick your board in the BOARD line below.
  2. Stereo and Headset: put a FAT32 microSD card in the slot.
  3. Upload, open the Serial Monitor at 115200 and follow the text.
  Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>
#include <SD_MMC.h>

const LBAudioBoard BOARD = LB_S3_VOICEKEY;   // LB_S3_STEREO, LB_S3_HEADSET or LB_S3_VOICEKEY

LBAudio audio(BOARD);
int16_t buffer[2 * 1600];
int failed = 0;

void result(const char *what, bool ok, const char *note = "") {
  Serial.printf("%-4s %s %s\n", ok ? "PASS" : "FAIL", what, note);
  if (!ok) failed++;
}

// How loud the input is, 0..32767, left and right.
void level(int &left, int &right) {
  size_t n = audio.read(buffer, 1600);
  double l = 0, r = 0;
  for (size_t i = 0; i < n; i++) {
    l += (double)buffer[2 * i] * buffer[2 * i];
    r += (double)buffer[2 * i + 1] * buffer[2 * i + 1];
  }
  left = n ? (int)sqrt(l / n) : -1;
  right = n ? (int)sqrt(r / n) : -1;
}

bool waitKey(uint8_t n, uint32_t ms) {
  for (uint32_t t = millis(); millis() - t < ms;) {
    if (audio.key(n)) return true;
    delay(5);
  }
  return false;
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.printf("\nBoard check: %s\n", BOARD.name);
  char note[80];

  // 1. Codec chip
  bool ok = audio.begin(16000);
  result("codec chip answers", ok, ok ? "" : audio.error());
  if (!ok) { Serial.println("Stopped: nothing else can work without the codec."); return; }
  int r23 = audio.codec().readReg(23), r12 = audio.codec().readReg(12);
  snprintf(note, sizeof(note), "(reg 23 = 0x%02X, reg 12 = 0x%02X)", r23, r12);
  result("codec settings read back", r23 == 0x18 && r12 == 0x0C, note);

  // 2. Recording path: samples must arrive, and must not be stuck at one value
  audio.setInput(LB_INPUT_MIC);
  audio.setInputGain(12);
  audio.flushInput();
  size_t got = audio.read(buffer, 1600);
  result("recording data arrives", got == 1600);
  int l, r;
  level(l, r);
  level(l, r);
  snprintf(note, sizeof(note), "(level left %d, right %d of 32767)", l, r);
  result("input is quiet with nothing plugged in or silence", l >= 0 && l < 2000 && r < 2000, note);

  // 3. microSD card
  if (BOARD.sdClk >= 0) {
    SD_MMC.setPins(BOARD.sdClk, BOARD.sdCmd, BOARD.sdD0);
    ok = SD_MMC.begin("/sdcard", true);
    snprintf(note, sizeof(note), ok ? "(%llu MB)" : "(no card, or not FAT32)", ok ? SD_MMC.cardSize() >> 20 : 0ULL);
    result("microSD card", ok, note);
    if (ok) {
      File f = SD_MMC.open("/lb_check.txt", FILE_WRITE);
      bool wrote = f && f.print("lonely binary") == 13;
      f.close();
      f = SD_MMC.open("/lb_check.txt");
      String back = f ? f.readString() : "";
      f.close();
      SD_MMC.remove("/lb_check.txt");
      result("microSD write and read back", wrote && back == "lonely binary");
    }
  }

  // 4. Output
  if (BOARD.hasOutput) {
    audio.setVolume(60);
    Serial.println("LISTEN: three rising beeps should play now, on both sides.");
    audio.tone(523, 250); audio.tone(659, 250); audio.tone(784, 400);
  }

  // 5. Headset remote
  if (BOARD.keyAdc >= 0) {
    int v = audio.readKeyAdc();
    snprintf(note, sizeof(note), "(reads %d; about 3500 with no headset, about 1000 with one)", v);
    result("remote-button input", v > 800, note);
  }

  // 6. Keys and lights
  if (BOARD.key1 >= 0) {
    result("keys are not stuck", !audio.key(1) && !audio.key(2));
    Serial.println("PRESS KEY1 (10 seconds)...");
    result("KEY1", waitKey(1, 10000));
    Serial.println("PRESS KEY2 (10 seconds)...");
    result("KEY2", waitKey(2, 10000));
  }
  if (BOARD.rgb >= 0) {
    Serial.println("LOOK: both lights go red, green, blue, then light 1 white and light 2 off.");
    audio.lights(60, 0, 0); delay(1000);
    audio.lights(0, 60, 0); delay(1000);
    audio.lights(0, 0, 60); delay(1000);
    audio.light(1, 40, 40, 40); audio.light(2, 0, 0, 0); audio.showLights(); delay(1500);
    audio.lights(0, 0, 0);
  }

  Serial.printf("\n%s\n", failed ? "RESULT: FAILED - see the FAIL lines above." : "RESULT: all automatic checks passed.");
  Serial.println("Now printing the live input level. Make a sound into the microphone or line input.");
}

void loop() {
  int l, r;
  level(l, r);
  Serial.printf("level left %5d right %5d", l, r);
  if (BOARD.keyAdc >= 0) Serial.printf("   remote %4d", audio.readKeyAdc());
  if (BOARD.key1 >= 0) {
    Serial.printf("   KEY1 %d KEY2 %d", audio.key(1), audio.key(2));
    audio.light(1, audio.key(1) ? 60 : 0, 0, 0);
    audio.light(2, 0, audio.key(2) ? 60 : 0, 0);
    audio.showLights();
  }
  Serial.println();
  delay(200);
}
