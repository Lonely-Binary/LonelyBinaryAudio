/*
  Stereo Audio board - 09 Tape and record digitizer
  Connect a cassette deck, a record player preamp or a radio to LINE IN and press play.
  Every song becomes its own WAV file on the microSD card, with no button to press:

    sound starts           -> a new file /TAPE_001.wav, /TAPE_002.wav ... is opened
    2 seconds of silence   -> the file is closed (the silence is cut off the end)

  44100 Hz, 16-bit stereo: about 10 MB per minute. The half second before the sound
  started is kept, so the first note is not cut.
  If quiet passages split a song, raise GAP_SECONDS; if hiss never counts as silence,
  raise SILENCE_LEVEL (the Serial Monitor prints the level it hears).
  Card: FAT32. Board: ESP32S3 Dev Module, PSRAM: OPI PSRAM.
*/
#include <LonelyBinaryAudio.h>
#include <SD_MMC.h>

const uint32_t SAMPLE_RATE = 44100;
const int SILENCE_LEVEL = 150;               // below this (of 32767) it is silence
const float GAP_SECONDS = 2.0;               // this much silence ends a song
const float MIN_SONG_SECONDS = 5.0;          // shorter pieces (a click, a pop) are deleted

LBAudio audio(LB_S3_STEREO);

const int BLOCK = 1024;                      // frames handled at a time (23 ms)
const int KEEP_BLOCKS = 22;                  // about half a second kept from before the sound
int16_t *history;                            // ring of the last KEEP_BLOCKS blocks
int historyAt = 0, historyFilled = 0;
int16_t block[2 * BLOCK];

File song;
String songName;
uint32_t songBytes = 0;
uint32_t bytesAtLastSound = 0;
int songNumber = 0;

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
  u32 = SAMPLE_RATE * 4;     f.write((uint8_t *)&u32, 4);
  u16 = 4;                   f.write((uint8_t *)&u16, 2);
  u16 = 16;                  f.write((uint8_t *)&u16, 2);
  f.write((const uint8_t *)"data", 4);
  f.write((uint8_t *)&dataBytes, 4);
}

// Loudest sample of a block, 0..32767.
int peakOf(const int16_t *frames, int count) {
  int peak = 0;
  for (int i = 0; i < 2 * count; i++) peak = max(peak, abs((int)frames[i]));
  return peak;
}

void startSong() {
  do {
    char name[20];
    snprintf(name, sizeof(name), "/TAPE_%03d.wav", ++songNumber);
    songName = name;
  } while (SD_MMC.exists(songName));
  song = SD_MMC.open(songName, FILE_WRITE);
  if (!song) { Serial.println("cannot create a file - is the card full?"); return; }
  writeWavHeader(song, 0);
  songBytes = 0;
  // first the half second from before the sound started, oldest block first
  for (int i = 0; i < historyFilled; i++) {
    int at = (historyAt - historyFilled + i + KEEP_BLOCKS) % KEEP_BLOCKS;
    songBytes += song.write((uint8_t *)(history + at * 2 * BLOCK), BLOCK * 4);
  }
  bytesAtLastSound = songBytes;
  Serial.printf("sound: recording %s\n", songName.c_str());
}

void endSong() {
  // cut the silence off the end, but leave a quarter of a second
  uint32_t keep = min(songBytes, bytesAtLastSound + SAMPLE_RATE);      // SAMPLE_RATE bytes = 0.25 s
  float seconds = keep / 4.0 / SAMPLE_RATE;
  writeWavHeader(song, keep);
  song.close();
  if (seconds < MIN_SONG_SECONDS) {
    SD_MMC.remove(songName);
    songNumber--;
    Serial.printf("too short (%.1f s), deleted\n", seconds);
  } else {
    Serial.printf("silence: saved %s, %d:%02d\n", songName.c_str(), (int)seconds / 60, (int)seconds % 60);
  }
}

void setup() {
  Serial.begin(115200);
  history = (int16_t *)ps_malloc(KEEP_BLOCKS * 2 * BLOCK * sizeof(int16_t));
  if (!audio.begin(SAMPLE_RATE) || !history) {
    Serial.println(history ? audio.error() : "No PSRAM: set PSRAM to OPI PSRAM.");
    while (true) delay(1000);
  }
  audio.setInput(LB_INPUT_LINE);
  audio.setInputGain(0);
  audio.setVolume(80);
  audio.monitor(true, 2);                    // hear the tape on LINE OUT while it records

  const LBAudioBoard &b = audio.board();
  SD_MMC.setPins(b.sdClk, b.sdCmd, b.sdD0);
  if (!SD_MMC.begin("/sdcard", true)) {
    Serial.println("No microSD card found (FAT32).");
    while (true) delay(1000);
  }
  for (int i = 0; i < 40; i++) audio.read(block, BLOCK);   // skip the switch-on click (1 second)
  Serial.println("Waiting for sound on LINE IN...");
}

void loop() {
  static uint32_t printedAt = 0;
  size_t n = audio.read(block, BLOCK);
  if (n != BLOCK) return;
  int peak = peakOf(block, BLOCK);

  if (!song) {
    memcpy(history + historyAt * 2 * BLOCK, block, sizeof(block));
    historyAt = (historyAt + 1) % KEEP_BLOCKS;
    historyFilled = min(historyFilled + 1, KEEP_BLOCKS);
    if (peak > SILENCE_LEVEL) { startSong(); historyFilled = 0; }
    if (millis() - printedAt > 2000) { printedAt = millis(); Serial.printf("waiting, level %d\n", peak); }
    return;
  }

  songBytes += song.write((uint8_t *)block, sizeof(block));
  if (peak > SILENCE_LEVEL) bytesAtLastSound = songBytes;
  if (songBytes - bytesAtLastSound > (uint32_t)(GAP_SECONDS * SAMPLE_RATE * 4)) endSong();
}
