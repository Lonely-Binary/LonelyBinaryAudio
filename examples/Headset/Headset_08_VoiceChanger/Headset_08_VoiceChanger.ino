/*
  Headset Audio board - 08 Voice changer
  Speak into the headset microphone and hear a changed voice in the earphones.
  CENTER on the remote, BOOT on the ESP32-S3, or a digit in the Serial Monitor picks the voice:

    0 normal      your own voice
    1 chipmunk    higher
    2 giant       lower
    3 robot       metallic
    4 cave        with an echo

  To record the changed voice, connect the earphone output to a recorder, or copy the
  process() function into the Headset_05_VoiceRecorder sketch.
  Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>

const uint32_t SAMPLE_RATE = 16000;
const int BOOT_BUTTON = 0;
const int BLOCK = 64;                        // 4 ms per round

LBAudio audio(LB_S3_HEADSET);
const char *NAMES[] = {"normal", "chipmunk", "giant", "robot", "cave"};
const int VOICES = 5;
int voice = 0;

// The last half second of the microphone. Higher and lower voices are made by
// reading this memory faster or slower than it is written.
const int PAST = 8192;
int16_t past[PAST];
int pastAt = 0;
const float WINDOW = 480;                    // 30 ms: the piece that is replayed
float lag = 0;                               // how far behind the first reader is
float robotPhase = 0;

inline float pastSample(float frames) {
  float at = pastAt - frames;
  while (at < 0) at += PAST;
  int i = (int)at;
  float f = at - i;
  return past[i] * (1 - f) + past[(i + 1) % PAST] * f;
}

// Two readers half a window apart, each faded in and out, so no click is heard
// when a reader jumps back to the start of its window.
float shifted(float speed) {
  lag += 1.0f - speed;                       // speed 1.5: the reader catches up, the voice is higher
  if (lag < 0) lag += WINDOW;
  if (lag >= WINDOW) lag -= WINDOW;
  float lag2 = lag + WINDOW / 2;
  if (lag2 >= WINDOW) lag2 -= WINDOW;
  float w1 = 1.0f - fabsf(2.0f * lag / WINDOW - 1.0f);   // loudest in the middle of the window
  float w2 = 1.0f - w1;
  return w1 * pastSample(lag + 2) + w2 * pastSample(lag2 + 2);
}

float process(float in) {
  past[pastAt] = (int16_t)in;
  float out = in;
  switch (voice) {
    case 1: out = shifted(1.6f); break;
    case 2: out = shifted(0.72f); break;
    case 3:
      robotPhase += 2 * PI * 70.0f / SAMPLE_RATE;
      if (robotPhase > 2 * PI) robotPhase -= 2 * PI;
      out = in * sinf(robotPhase) * 1.6f;
      break;
    case 4: {
      out = in + 0.5f * pastSample(0.18f * SAMPLE_RATE) + 0.3f * pastSample(0.37f * SAMPLE_RATE);
      past[pastAt] = (int16_t)constrain(in + 0.3f * pastSample(0.18f * SAMPLE_RATE), -32768.0f, 32767.0f);
      break;
    }
  }
  pastAt = (pastAt + 1) % PAST;
  return constrain(out, -32768.0f, 32767.0f);
}

void setVoice(int n) {
  voice = (n + VOICES) % VOICES;
  Serial.printf("voice %d: %s\n", voice, NAMES[voice]);
  for (int i = 0; i <= voice; i++) { audio.tone(900, 40); audio.silence(40); }   // beeps: which voice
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
  setVoice(1);
}

void loop() {
  static int16_t io[2 * BLOCK];
  static uint32_t rounds = 0;
  size_t n = audio.read(io, BLOCK);
  for (size_t i = 0; i < n; i++) {
    int16_t v = (int16_t)process(io[2 * i]);          // the microphone is on the left
    io[2 * i] = io[2 * i + 1] = v;
  }
  audio.write(io, n);

  if (++rounds % 12 == 0) {                           // look at the buttons 20 times a second
    bool next = audio.buttonPressed() == LB_BUTTON_CENTER;
    if (digitalRead(BOOT_BUTTON) == LOW) {
      while (digitalRead(BOOT_BUTTON) == LOW) delay(10);
      next = true;
    }
    if (next) { setVoice(voice + 1); audio.flushInput(); }
  }
  if (Serial.available()) {
    char c = Serial.read();
    if (c >= '0' && c < '0' + VOICES) setVoice(c - '0');
  }
}
