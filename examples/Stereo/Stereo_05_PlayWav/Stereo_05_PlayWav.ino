/*
  Stereo Audio board - 05 Play WAV files from the microSD card
  Plays every .wav file in the root of the card, one after the other, through LINE OUT.
  BOOT: skip to the next file.

  Files: 16-bit PCM, mono or stereo, any usual sample rate (8000 to 48000 Hz).
  The recordings made by Stereo_03_RecordToSD play as they are.
  Card: FAT32. Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>
#include <SD_MMC.h>

const int BOOT_BUTTON = 0;

LBAudio audio(LB_S3_STEREO);
int16_t buffer[2 * 1024];

struct WavInfo { uint32_t rate; uint16_t channels; uint32_t dataBytes; };

uint32_t read32(File &f) { uint32_t v = 0; f.read((uint8_t *)&v, 4); return v; }
uint16_t read16(File &f) { uint16_t v = 0; f.read((uint8_t *)&v, 2); return v; }

// Walks the chunks of the file and leaves it at the first sample. false: not a WAV we can play.
bool openWav(File &f, WavInfo &w) {
  char id[4];
  if (f.read((uint8_t *)id, 4) != 4 || memcmp(id, "RIFF", 4)) return false;
  read32(f);
  if (f.read((uint8_t *)id, 4) != 4 || memcmp(id, "WAVE", 4)) return false;
  bool haveFormat = false;
  while (f.read((uint8_t *)id, 4) == 4) {
    uint32_t size = read32(f);
    if (!memcmp(id, "fmt ", 4)) {
      uint16_t format = read16(f);
      w.channels = read16(f);
      w.rate = read32(f);
      read32(f); read16(f);
      uint16_t bits = read16(f);
      if (format != 1 || bits != 16 || w.channels < 1 || w.channels > 2) return false;
      f.seek(f.position() + size - 16);
      haveFormat = true;
    } else if (!memcmp(id, "data", 4)) {
      w.dataBytes = size ? size : f.size() - f.position();
      return haveFormat;
    } else {
      f.seek(f.position() + size + (size & 1));      // skip a chunk we do not need
    }
  }
  return false;
}

void play(const char *path) {
  File f = SD_MMC.open(path);
  WavInfo w;
  if (!f || !openWav(f, w)) { Serial.printf("%s: skipped (need 16-bit PCM)\n", path); return; }
  Serial.printf("%s  %lu Hz, %s, %.1f s\n", path, (unsigned long)w.rate, w.channels == 2 ? "stereo" : "mono",
                w.dataBytes / (float)(w.rate * w.channels * 2));
  audio.setSampleRate(w.rate);

  uint32_t left = w.dataBytes;
  while (left > 0 && digitalRead(BOOT_BUTTON) == HIGH) {
    size_t frames;
    if (w.channels == 2) {
      size_t got = f.read((uint8_t *)buffer, min<uint32_t>(left, sizeof(buffer)));
      if (got == 0) break;
      left -= got;
      frames = got / 4;
    } else {                                          // mono: copy each sample to both sides
      static int16_t mono[1024];
      size_t got = f.read((uint8_t *)mono, min<uint32_t>(left, sizeof(mono)));
      if (got == 0) break;
      left -= got;
      frames = got / 2;
      for (size_t i = 0; i < frames; i++) buffer[2 * i] = buffer[2 * i + 1] = mono[i];
    }
    audio.write(buffer, frames);
  }
  audio.silence(100);
  while (digitalRead(BOOT_BUTTON) == LOW) delay(10);
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  if (!audio.begin(44100)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setVolume(80);

  const LBAudioBoard &b = audio.board();
  SD_MMC.setPins(b.sdClk, b.sdCmd, b.sdD0);
  if (!SD_MMC.begin("/sdcard", true)) {              // true = 1-bit mode
    Serial.println("No microSD card found (FAT32).");
    while (true) delay(1000);
  }
}

void loop() {
  File root = SD_MMC.open("/");
  int played = 0;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    String name = f.name();
    bool isWav = !f.isDirectory() && !name.startsWith(".") && (name.endsWith(".wav") || name.endsWith(".WAV"));
    f.close();
    if (isWav) { play(("/" + name).c_str()); played++; }
  }
  if (played == 0) { Serial.println("No .wav files on the card."); delay(3000); }
}
