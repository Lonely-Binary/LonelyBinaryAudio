/*
  Stereo Audio board - 10 Live effects box
  Sound goes in at LINE IN (or MIC IN), through an effect, and out at LINE OUT,
  about 6 ms later. Press BOOT, or send a digit in the Serial Monitor, to change the effect:

    0 clean       the sound as it is
    1 echo        one repeat after 0.3 s, fading away
    2 chorus      a second, slightly wobbling voice: thicker sound
    3 tremolo     the volume pulses 5 times a second
    4 robot       ring modulator: metallic, robot-like voice
    5 fuzz        soft clipping: guitar distortion
    6 telephone   only the middle tones, like an old phone line

  The Serial Monitor also shows how much of the time the chip needs for the effect.
  Board: ESP32S3 Dev Module, PSRAM: OPI PSRAM.
*/
#include <LonelyBinaryAudio.h>

const LBAudioInput INPUT_JACK = LB_INPUT_LINE;   // or LB_INPUT_MIC
const uint32_t SAMPLE_RATE = 44100;
const int BOOT_BUTTON = 0;
const int BLOCK = 128;                           // frames per round: 3 ms

LBAudio audio(LB_S3_STEREO);
const char *NAMES[] = {"clean", "echo", "chorus", "tremolo", "robot", "fuzz", "telephone"};
const int EFFECTS = 7;
int effect = 0;

// One second of past sound, left and right, for echo and chorus.
const int DELAY_FRAMES = 44100;
int16_t *past;
int pastAt = 0;
float phase = 0;                                 // slow wave for chorus, tremolo and robot
float lowL = 0, lowR = 0, highL = 0, highR = 0;  // telephone filter memory

inline int16_t clip(float v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)v; }

// The sound from `frames` ago (may be a fraction: the two neighbours are mixed).
inline float pastSample(float frames, int side) {
  float at = pastAt - frames;
  while (at < 0) at += DELAY_FRAMES;
  int i = (int)at;
  float f = at - i;
  int j = (i + 1) % DELAY_FRAMES;
  return past[2 * i + side] * (1 - f) + past[2 * j + side] * f;
}

void process(int16_t *io, int count) {
  for (int n = 0; n < count; n++) {
    float l = io[2 * n], r = io[2 * n + 1];
    float outL = l, outR = r;
    switch (effect) {
      case 1: {                                  // echo: add the sound from 0.3 s ago
        float dl = pastSample(0.30f * SAMPLE_RATE, 0), dr = pastSample(0.30f * SAMPLE_RATE, 1);
        outL = l + 0.5f * dl;
        outR = r + 0.5f * dr;
        l = outL; r = outR;                      // feed the echo back so it repeats
        break;
      }
      case 2: {                                  // chorus: a copy 15..25 ms late, moving slowly
        phase += 2 * PI * 0.8f / SAMPLE_RATE;
        float late = (0.020f + 0.005f * sinf(phase)) * SAMPLE_RATE;
        outL = 0.7f * l + 0.7f * pastSample(late, 0);
        outR = 0.7f * r + 0.7f * pastSample(late + 80, 1);
        break;
      }
      case 3: {                                  // tremolo: volume goes up and down
        phase += 2 * PI * 5.0f / SAMPLE_RATE;
        float gain = 0.55f + 0.45f * sinf(phase);
        outL = l * gain; outR = r * gain;
        break;
      }
      case 4: {                                  // robot: multiply by a 60 Hz tone
        phase += 2 * PI * 60.0f / SAMPLE_RATE;
        float m = sinf(phase);
        outL = l * m * 1.5f; outR = r * m * 1.5f;
        break;
      }
      case 5: {                                  // fuzz: amplify a lot, then round off the peaks
        outL = 12000.0f * tanhf(l * 8.0f / 32768.0f);
        outR = 12000.0f * tanhf(r * 8.0f / 32768.0f);
        break;
      }
      case 6: {                                  // telephone: cut the low and the high tones
        lowL += 0.35f * (l - lowL);   lowR += 0.35f * (r - lowR);        // keeps below about 3 kHz
        highL += 0.05f * (lowL - highL); highR += 0.05f * (lowR - highR); // the part below 350 Hz
        outL = (lowL - highL) * 1.5f; outR = (lowR - highR) * 1.5f;
        break;
      }
    }
    if (phase > 2 * PI) phase -= 2 * PI;
    past[2 * pastAt] = clip(l);
    past[2 * pastAt + 1] = clip(r);
    pastAt = (pastAt + 1) % DELAY_FRAMES;
    io[2 * n] = clip(outL);
    io[2 * n + 1] = clip(outR);
  }
}

void setEffect(int n) {
  effect = (n + EFFECTS) % EFFECTS;
  memset(past, 0, DELAY_FRAMES * 2 * sizeof(int16_t));
  Serial.printf("effect %d: %s\n", effect, NAMES[effect]);
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  past = (int16_t *)ps_calloc(DELAY_FRAMES * 2, sizeof(int16_t));
  if (!audio.begin(SAMPLE_RATE) || !past) {
    Serial.println(past ? audio.error() : "No PSRAM: set PSRAM to OPI PSRAM.");
    while (true) delay(1000);
  }
  audio.setInput(INPUT_JACK);
  audio.setInputGain(INPUT_JACK == LB_INPUT_MIC ? 12 : 0);
  audio.setVolume(80);
  setEffect(0);
}

void loop() {
  static int16_t io[2 * BLOCK];
  static uint32_t busy = 0, rounds = 0, reportAt = 0;

  size_t n = audio.read(io, BLOCK);
  uint32_t t = micros();
  process(io, n);
  busy += micros() - t;
  audio.write(io, n);

  if (++rounds == 2000) {                        // about every 6 seconds
    Serial.printf("%s: the effect uses %.0f %% of the time\n", NAMES[effect],
                  busy / 10000.0f / (2000.0f * BLOCK / SAMPLE_RATE) );
    busy = 0; rounds = 0;
  }
  if (digitalRead(BOOT_BUTTON) == LOW) {
    while (digitalRead(BOOT_BUTTON) == LOW) delay(10);
    setEffect(effect + 1);
  }
  if (Serial.available()) {
    char c = Serial.read();
    if (c >= '0' && c < '0' + EFFECTS) setEffect(c - '0');
  }
}
