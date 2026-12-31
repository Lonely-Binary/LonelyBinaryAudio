/*
  Headset Audio board - 05 Voice recorder
  Records the headset microphone to the microSD card as /MEMO_0001.wav, /MEMO_0002.wav ...
  (16000 Hz, 16-bit mono: about 2 MB per minute).

    CENTER on the remote, or BOOT on the ESP32-S3:  start recording, press again to stop
    + on the remote:                                play the last recording

  A high beep means recording started, a low beep means it stopped.
  Card: FAT32. Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>
#include <SD_MMC.h>

const uint32_t SAMPLE_RATE = 16000;
const int BOOT_BUTTON = 0;

LBAudio audio(LB_S3_HEADSET);
int16_t stereo[2 * 512];
int16_t mono[512];
String lastFile;

// A WAV file is the samples with a 44-byte header in front.
void writeWavHeader(File &f, uint32_t dataBytes) {
  uint32_t u32;
  uint16_t u16;
  f.seek(0);
  f.write((const uint8_t *)"RIFF", 4);
  u32 = 36 + dataBytes;      f.write((uint8_t *)&u32, 4);
  f.write((const uint8_t *)"WAVEfmt ", 8);
  u32 = 16;                  f.write((uint8_t *)&u32, 4);
  u16 = 1;                   f.write((uint8_t *)&u16, 2);   // PCM
  u16 = 1;                   f.write((uint8_t *)&u16, 2);   // mono
  u32 = SAMPLE_RATE;         f.write((uint8_t *)&u32, 4);
  u32 = SAMPLE_RATE * 2;     f.write((uint8_t *)&u32, 4);   // bytes per second
  u16 = 2;                   f.write((uint8_t *)&u16, 2);   // bytes per sample
  u16 = 16;                  f.write((uint8_t *)&u16, 2);   // bits per sample
  f.write((const uint8_t *)"data", 4);
  f.write((uint8_t *)&dataBytes, 4);
}

// true once for every press of CENTER on the remote or of the BOOT button
bool startStopPressed() {
  static bool bootWasDown = false;
  bool bootDown = digitalRead(BOOT_BUTTON) == LOW;
  bool bootPress = bootDown && !bootWasDown;
  bootWasDown = bootDown;
  return bootPress || audio.buttonPressed() == LB_BUTTON_CENTER;
}

String nextFileName() {
  for (int n = 1; n < 10000; n++) {
    char name[20];
    snprintf(name, sizeof(name), "/MEMO_%04d.wav", n);
    if (!SD_MMC.exists(name)) return name;
  }
  return "/MEMO_9999.wav";
}

void record() {
  String name = nextFileName();
  File f = SD_MMC.open(name, FILE_WRITE);
  if (!f) { Serial.println("cannot create the file"); return; }
  writeWavHeader(f, 0);
  audio.tone(1200, 150);
  audio.flushInput();
  Serial.printf("recording to %s\n", name.c_str());

  uint32_t bytes = 0;
  while (!startStopPressed()) {
    size_t n = audio.read(stereo, 512);
    for (size_t i = 0; i < n; i++) mono[i] = stereo[2 * i];      // the microphone is on the left
    bytes += f.write((uint8_t *)mono, n * 2);
  }
  writeWavHeader(f, bytes);
  f.close();
  lastFile = name;
  audio.tone(600, 150);
  Serial.printf("saved %.1f seconds\n", bytes / 2.0 / SAMPLE_RATE);
}

void playLast() {
  if (lastFile == "") { Serial.println("nothing recorded yet"); return; }
  File f = SD_MMC.open(lastFile);
  if (!f) return;
  f.seek(44);
  Serial.printf("playing %s\n", lastFile.c_str());
  size_t got;
  while ((got = f.read((uint8_t *)mono, sizeof(mono))) > 0) {
    size_t n = got / 2;
    for (size_t i = 0; i < n; i++) stereo[2 * i] = stereo[2 * i + 1] = mono[i];
    audio.write(stereo, n);
  }
  audio.silence(100);
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  if (!audio.begin(SAMPLE_RATE)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setInputGain(18);
  audio.setVolume(60);
  // audio.setButtonLevels(930, 480, 760);     // the three limits from Headset_03_Buttons

  const LBAudioBoard &b = audio.board();
  SD_MMC.setPins(b.sdClk, b.sdCmd, b.sdD0);
  if (!SD_MMC.begin("/sdcard", true)) {
    Serial.println("No microSD card found (FAT32).");
    while (true) delay(1000);
  }
  Serial.println("Press CENTER or BOOT to record, + to play the last recording.");
}

void loop() {
  static bool bootWasDown = false;
  bool bootDown = digitalRead(BOOT_BUTTON) == LOW;
  bool bootPress = bootDown && !bootWasDown;
  bootWasDown = bootDown;
  LBButton b = audio.buttonPressed();
  if (bootPress || b == LB_BUTTON_CENTER) {
    while (digitalRead(BOOT_BUTTON) == LOW) delay(10);
    record();
  } else if (b == LB_BUTTON_PLUS) {
    playLast();
  }
  audio.silence(5);
}
