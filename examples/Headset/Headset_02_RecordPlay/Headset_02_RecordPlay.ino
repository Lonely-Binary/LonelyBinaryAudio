/*
  Headset Audio board - 02 Record and play back
  Press the BOOT button: beep, speak into the headset microphone for 5 seconds,
  then hear it in the earphones.

  Board: ESP32S3 Dev Module, PSRAM: OPI PSRAM.
*/
#include <LonelyBinaryAudio.h>

const uint32_t SAMPLE_RATE = 16000;
const int SECONDS = 5;
const int BOOT_BUTTON = 0;

LBAudio audio(LB_S3_HEADSET);
int16_t *recording;
const size_t FRAMES = SAMPLE_RATE * SECONDS;

void recordAndPlay() {
  audio.tone(1000, 200);
  audio.flushInput();

  Serial.println("recording...");
  size_t got = 0;
  while (got < FRAMES) {
    size_t n = audio.read(recording + 2 * got, min((size_t)1024, FRAMES - got));
    if (n == 0) break;
    got += n;
  }

  long peak = 0;
  for (size_t i = 0; i < 2 * got; i++) peak = max(peak, (long)abs(recording[i]));
  Serial.printf("recorded %u frames, peak %ld of 32767\n", (unsigned)got, peak);

  Serial.println("playing...");
  for (size_t done = 0; done < got; done += 1024)
    audio.write(recording + 2 * done, min((size_t)1024, got - done));
  audio.silence(200);
  Serial.println("done. Press BOOT to record again.");
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);

  recording = (int16_t *)ps_malloc(FRAMES * 2 * sizeof(int16_t));
  if (!recording) {
    Serial.println("No PSRAM: set Tools > PSRAM > OPI PSRAM");
    while (true) delay(1000);
  }
  if (!audio.begin(SAMPLE_RATE)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setInputGain(12);                    // dB
  audio.setVolume(60);
  Serial.println("Press BOOT to record.");
}

void loop() {
  if (digitalRead(BOOT_BUTTON) == LOW) {
    recordAndPlay();
    while (digitalRead(BOOT_BUTTON) == LOW) delay(10);
  }
  delay(10);
}
