/*
  Stereo Audio board - 03 Record to the microSD card
  Press BOOT: beep and start recording LINE IN to /REC_0001.wav (stereo, 16-bit).
  Press BOOT again: stop. The next recording gets the next number.

  Card: FAT32. Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>
#include <SD_MMC.h>

const LBAudioInput INPUT_JACK = LB_INPUT_LINE;   // or LB_INPUT_MIC
const uint32_t SAMPLE_RATE = 44100;
const int BOOT_BUTTON = 0;

LBAudio audio(LB_S3_STEREO);
int16_t buffer[2 * 1024];

bool pressed() {
  if (digitalRead(BOOT_BUTTON) != LOW) return false;
  delay(30);
  if (digitalRead(BOOT_BUTTON) != LOW) return false;
  while (digitalRead(BOOT_BUTTON) == LOW) delay(10);
  return true;
}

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
  u16 = 2;                   f.write((uint8_t *)&u16, 2);   // stereo
  u32 = SAMPLE_RATE;         f.write((uint8_t *)&u32, 4);
  u32 = SAMPLE_RATE * 4;     f.write((uint8_t *)&u32, 4);   // bytes per second
  u16 = 4;                   f.write((uint8_t *)&u16, 2);   // bytes per frame
  u16 = 16;                  f.write((uint8_t *)&u16, 2);   // bits per sample
  f.write((const uint8_t *)"data", 4);
  f.write((uint8_t *)&dataBytes, 4);
}

String nextFileName() {
  for (int n = 1; n < 10000; n++) {
    char name[20];
    snprintf(name, sizeof(name), "/REC_%04d.wav", n);
    if (!SD_MMC.exists(name)) return name;
  }
  return "/REC_9999.wav";
}

void record() {
  String name = nextFileName();
  File f = SD_MMC.open(name, FILE_WRITE);
  if (!f) { Serial.println("cannot create the file"); return; }
  writeWavHeader(f, 0);

  audio.tone(1000, 200);
  audio.flushInput();
  Serial.printf("recording to %s - press BOOT to stop\n", name.c_str());

  uint32_t bytes = 0;
  while (!pressed()) {
    size_t n = audio.read(buffer, 1024);
    bytes += f.write((uint8_t *)buffer, n * 4);
  }
  writeWavHeader(f, bytes);
  f.close();
  audio.tone(700, 200);
  Serial.printf("saved %.1f seconds\n", bytes / 4.0 / SAMPLE_RATE);
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);

  if (!audio.begin(SAMPLE_RATE)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setInput(INPUT_JACK);
  audio.setInputGain(INPUT_JACK == LB_INPUT_MIC ? 6 : 0);
  audio.setVolume(80);

  const LBAudioBoard &b = audio.board();
  SD_MMC.setPins(b.sdClk, b.sdCmd, b.sdD0);
  if (!SD_MMC.begin("/sdcard", true)) {        // true = 1-bit mode
    Serial.println("No microSD card found (FAT32).");
    while (true) delay(1000);
  }
  Serial.println("Press BOOT to record.");
}

void loop() {
  if (pressed()) record();
  delay(10);
}
