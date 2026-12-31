/*
  Headset Audio board - 04 Pocket MP3 player
  Plays the .mp3 files in the root of the microSD card in the earphones.
  Headset remote:  CENTER = pause / play     + = louder     - = quieter
  BOOT button on the ESP32-S3: next track.

  If the buttons answer wrong, run Headset_03_Buttons and copy its three limits below.
  Needs one more library: "ESP8266Audio" by Earle F. Philhower (Library Manager).
  Card: FAT32. Board: ESP32S3 Dev Module, Partition Scheme: Huge APP.
*/
#include <LonelyBinaryAudio.h>
#include <LB_PlayerOutput.h>
#include <SD_MMC.h>
#include <AudioFileSourceFS.h>
#include <AudioFileSourceID3.h>
#include <AudioGeneratorMP3.h>
#include <vector>

const int BOOT_BUTTON = 0;

LBAudio audio(LB_S3_HEADSET);
LBAudioPlayerOutput out(audio);
AudioGeneratorMP3 *mp3 = nullptr;
AudioFileSourceFS *file = nullptr;
AudioFileSourceID3 *id3 = nullptr;
std::vector<String> tracks;
size_t current = 0;
int volume = 50;
bool paused = false;

void stopTrack() {
  if (mp3) { mp3->stop(); delete mp3; mp3 = nullptr; }
  if (id3) { delete id3; id3 = nullptr; }
  if (file) { delete file; file = nullptr; }
}

void startTrack(size_t index) {
  stopTrack();
  current = index % tracks.size();
  Serial.printf("playing %s\n", tracks[current].c_str());
  file = new AudioFileSourceFS(SD_MMC, tracks[current].c_str());
  id3 = new AudioFileSourceID3(file);
  mp3 = new AudioGeneratorMP3();
  if (!mp3->begin(id3, &out)) { Serial.println("cannot play this file"); stopTrack(); }
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  if (!audio.begin(44100)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setVolume(volume);
  // audio.setButtonLevels(930, 480, 760);     // the three limits from Headset_03_Buttons

  const LBAudioBoard &b = audio.board();
  SD_MMC.setPins(b.sdClk, b.sdCmd, b.sdD0);
  if (!SD_MMC.begin("/sdcard", true)) {
    Serial.println("No microSD card found (FAT32).");
    while (true) delay(1000);
  }
  File root = SD_MMC.open("/");
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    String name = f.name();
    String lower = name;
    lower.toLowerCase();
    if (!f.isDirectory() && !name.startsWith(".") && lower.endsWith(".mp3")) tracks.push_back("/" + name);
  }
  Serial.printf("%u MP3 files\n", (unsigned)tracks.size());
  if (tracks.empty()) while (true) delay(1000);
  startTrack(0);
}

void loop() {
  if (!paused) {
    if (!mp3 || !mp3->isRunning() || !mp3->loop()) startTrack(current + 1);
  } else {
    audio.silence(10);
  }

  switch (audio.buttonPressed()) {
    case LB_BUTTON_CENTER:
      paused = !paused;
      Serial.println(paused ? "paused" : "playing");
      break;
    case LB_BUTTON_PLUS:
      volume = min(100, volume + 5);
      audio.setVolume(volume);
      Serial.printf("volume %d\n", volume);
      break;
    case LB_BUTTON_MINUS:
      volume = max(0, volume - 5);
      audio.setVolume(volume);
      Serial.printf("volume %d\n", volume);
      break;
    default: break;
  }
  if (digitalRead(BOOT_BUTTON) == LOW) {
    while (digitalRead(BOOT_BUTTON) == LOW) delay(10);
    paused = false;
    startTrack(current + 1);
  }
}
