/*
  Speech to text - for any of the three audio boards
  Hold the button, speak, let go: the words you said are printed on the Serial Monitor.

    Stereo and Headset: hold BOOT on the ESP32-S3
    VoiceKey:           hold KEY1 (or BOOT)

  The recording (up to 20 seconds) is sent over Wi-Fi to a speech-to-text service.
  Any service that follows the OpenAI "audio/transcriptions" format works: put its
  address, your key and the model name below.
  Needs one more library: "ArduinoJson" (Library Manager).
  Board: ESP32S3 Dev Module, PSRAM: OPI PSRAM.
*/
#include <LonelyBinaryAudio.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

const LBAudioBoard BOARD = LB_S3_HEADSET;    // LB_S3_STEREO, LB_S3_HEADSET or LB_S3_VOICEKEY
#ifndef WIFI_SSID
#define WIFI_SSID "your-wifi-name"
#define WIFI_PASSWORD "your-wifi-password"
#endif
#ifndef SPEECH_API_KEY
#define SPEECH_API_KEY "your-speech-service-key"
#endif
const char *SPEECH_TO_TEXT_URL = "https://api.openai.com/v1/audio/transcriptions";
const char *SPEECH_TO_TEXT_MODEL = "whisper-1";

const uint32_t SAMPLE_RATE = 16000;          // enough for speech, and small to upload
const int MAX_SECONDS = 20;
const int BOOT_BUTTON = 0;
const int HEAD_ROOM = 400;                   // bytes in front of the sound for the upload form

LBAudio audio(BOARD);
uint8_t *upload;                             // form text + WAV header + sound, in PSRAM
int16_t stereo[2 * 512];

bool talkHeld() {
  return digitalRead(BOOT_BUTTON) == LOW || audio.key(1);
}

void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
void put16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }

// Records mono sound while the button is held. Returns the number of samples.
uint32_t record(int16_t *mono) {
  uint32_t count = 0, limit = MAX_SECONDS * SAMPLE_RATE;
  audio.flushInput();
  while (talkHeld() && count < limit) {
    size_t n = audio.read(stereo, min<uint32_t>(512, limit - count));
    for (size_t i = 0; i < n; i++) mono[count++] = BOARD.monoMic ? stereo[2 * i] : (stereo[2 * i] + stereo[2 * i + 1]) / 2;
  }
  return count;
}

// Sends the recording as a WAV file in a web form. Returns the text, or "" on an error.
String speechToText(uint32_t samples) {
  const char *formEnd = "\r\n--lonelybinary--\r\n";
  String form = "--lonelybinary\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n";
  form += SPEECH_TO_TEXT_MODEL;
  form += "\r\n--lonelybinary\r\nContent-Disposition: form-data; name=\"file\"; filename=\"speech.wav\"\r\n"
          "Content-Type: audio/wav\r\n\r\n";
  uint32_t bytes = samples * 2;
  uint8_t *sound = upload + HEAD_ROOM;       // record() wrote the samples here
  uint8_t *h = sound - 44;                   // WAV header right in front of the sound
  uint8_t *start = h - form.length();        // form text right in front of the header
  memcpy(start, form.c_str(), form.length());
  memcpy(h, "RIFF", 4);         put32(h + 4, 36 + bytes);
  memcpy(h + 8, "WAVEfmt ", 8); put32(h + 16, 16);
  put16(h + 20, 1);             put16(h + 22, 1);
  put32(h + 24, SAMPLE_RATE);   put32(h + 28, SAMPLE_RATE * 2);
  put16(h + 32, 2);             put16(h + 34, 16);
  memcpy(h + 36, "data", 4);    put32(h + 40, bytes);
  memcpy(sound + bytes, formEnd, strlen(formEnd));
  size_t total = form.length() + 44 + bytes + strlen(formEnd);

  WiFiClientSecure net;
  net.setInsecure();                         // no certificate check: simple, fine for a demo
  HTTPClient http;
  http.setTimeout(60000);
  http.begin(net, SPEECH_TO_TEXT_URL);
  http.addHeader("Authorization", String("Bearer ") + SPEECH_API_KEY);
  http.addHeader("Content-Type", "multipart/form-data; boundary=lonelybinary");
  int code = http.POST(start, total);
  String body = http.getString();
  http.end();
  if (code != 200) { Serial.printf("speech service error %d: %s\n", code, body.c_str()); return ""; }
  JsonDocument doc;
  if (deserializeJson(doc, body)) { Serial.println("could not read the answer"); return ""; }
  return doc["text"] | "";
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  upload = (uint8_t *)ps_malloc(HEAD_ROOM + MAX_SECONDS * SAMPLE_RATE * 2 + 64);
  if (!audio.begin(SAMPLE_RATE) || !upload) {
    Serial.println(upload ? audio.error() : "No PSRAM: set PSRAM to OPI PSRAM.");
    while (true) delay(1000);
  }
  audio.setInputGain(18);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println(" connected\nHold the button and speak.");
}

void loop() {
  if (!talkHeld()) { delay(10); return; }
  audio.lights(60, 0, 0);                    // VoiceKey: red while listening
  uint32_t samples = record((int16_t *)(upload + HEAD_ROOM));
  audio.lights(0, 0, 40);                    // blue while waiting for the text
  if (samples < SAMPLE_RATE / 3) { Serial.println("(too short)"); audio.lights(0, 0, 0); return; }
  Serial.printf("%.1f s recorded, sending...\n", samples / (float)SAMPLE_RATE);
  String text = speechToText(samples);
  if (text != "") Serial.printf("You said: %s\n", text.c_str());
  audio.lights(0, 0, 0);
}
