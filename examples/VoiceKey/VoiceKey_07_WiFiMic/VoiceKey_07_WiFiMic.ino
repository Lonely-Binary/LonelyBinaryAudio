/*
  VoiceKey board - 07 Wireless microphone over Wi-Fi
  No USB cable to the computer: the board joins your Wi-Fi and sends the microphone
  and the two keys over the network. Power it from any USB charger or a battery.

  Listen with anything that plays a web stream:
    http://voicekey.local/           a small page with a player (or use the address
    http://voicekey.local/mic.wav    printed on the Serial Monitor instead of voicekey.local)

  To use it as the microphone of your computer, run the helper on the computer:
    python3 extras/wifi_mic.py voicekey.local
  It plays the stream into a sound device of your choice (a virtual cable such as
  BlackHole or VB-Cable makes it appear as a microphone) and can turn KEY1 / KEY2 into
  key presses. See the top of that file.

  Sound: 16000 Hz, 16-bit mono, about 32 kB per second, a fraction of a second late.
  One listener at a time. Light 1: green = someone is listening, red = KEY1 held.
  With MUTE_UNLESS_TALKING the stream is silent unless KEY1 is held.

  Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>
#include <WiFi.h>
#include <ESPmDNS.h>

const LBAudioBoard BOARD = LB_S3_VOICEKEY;   // works on the other two boards as well
#ifndef WIFI_SSID
#define WIFI_SSID "your-wifi-name"
#define WIFI_PASSWORD "your-wifi-password"
#endif
const char *NAME = "voicekey";               // http://voicekey.local
const bool MUTE_UNLESS_TALKING = false;
const uint8_t MIC_GAIN_DB = 18;
const uint32_t SAMPLE_RATE = 16000;
const int CHUNK = 320;                       // 20 ms per network packet

LBAudio audio(BOARD);
WiFiServer soundServer(80);
WiFiServer keyServer(8081);
WiFiClient listener, keyListener;

const char PAGE[] =
  "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
  "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
  "<title>VoiceKey</title><body style='font:18px system-ui;margin:3em auto;max-width:24em'>"
  "<h2>VoiceKey microphone</h2><audio controls autoplay src='/mic.wav'></audio>"
  "<p>Stream: <a href='/mic.wav'>/mic.wav</a></p>";

// A WAV header with "endless" as its length: players keep reading as long as data comes.
void sendStreamHeader(WiFiClient &c) {
  c.print("HTTP/1.1 200 OK\r\nContent-Type: audio/wav\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n");
  uint8_t h[44];
  uint32_t u32;
  uint16_t u16;
  memcpy(h, "RIFF", 4);          u32 = 0xFFFFFFFF;       memcpy(h + 4, &u32, 4);
  memcpy(h + 8, "WAVEfmt ", 8);  u32 = 16;               memcpy(h + 16, &u32, 4);
  u16 = 1; memcpy(h + 20, &u16, 2);                      memcpy(h + 22, &u16, 2);    // PCM, mono
  u32 = SAMPLE_RATE;             memcpy(h + 24, &u32, 4);
  u32 = SAMPLE_RATE * 2;         memcpy(h + 28, &u32, 4);
  u16 = 2; memcpy(h + 32, &u16, 2); u16 = 16;            memcpy(h + 34, &u16, 2);
  memcpy(h + 36, "data", 4);     u32 = 0xFFFFFFFF;       memcpy(h + 40, &u32, 4);
  c.write(h, 44);
}

// A browser or player connected: read its request line and answer.
void answer(WiFiClient c) {
  c.setTimeout(500);
  String request = c.readStringUntil('\n');
  while (c.connected()) {                    // skip the rest of the request
    String line = c.readStringUntil('\n');
    if (line.length() <= 1) break;
  }
  if (request.indexOf("/mic.wav") >= 0) {
    if (listener) listener.stop();           // the newest listener wins
    listener = c;
    listener.setNoDelay(true);
    sendStreamHeader(listener);
    audio.flushInput();
    Serial.println("listener connected");
  } else {
    c.print(PAGE);
    c.stop();
  }
}

void setup() {
  Serial.begin(115200);
  if (!audio.begin(SAMPLE_RATE)) {
    Serial.println(audio.error());
    while (true) { audio.lights(60, 0, 0); delay(300); audio.lights(0, 0, 0); delay(300); }
  }
  audio.setInputGain(MIC_GAIN_DB);
  audio.lights(20, 12, 0);                   // orange: looking for Wi-Fi

  WiFi.setSleep(false);                      // steadier sound, a little more power
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  MDNS.begin(NAME);
  soundServer.begin();
  keyServer.begin();
  Serial.printf("\nListen at http://%s/  or  http://%s.local/\n", WiFi.localIP().toString().c_str(), NAME);
}

void loop() {
  static int16_t stereo[2 * CHUNK], mono[CHUNK];
  static bool k1Was = false, k2Was = false;

  WiFiClient c = soundServer.accept();
  if (c) answer(c);
  WiFiClient k = keyServer.accept();
  if (k) { keyListener = k; keyListener.setNoDelay(true); }

  bool k1 = audio.key(1), k2 = audio.key(2);
  if (keyListener && keyListener.connected()) {          // one text line per key change
    if (k1 != k1Was) keyListener.print(k1 ? "K1 down\n" : "K1 up\n");
    if (k2 != k2Was) keyListener.print(k2 ? "K2 down\n" : "K2 up\n");
  }
  k1Was = k1; k2Was = k2;

  size_t n = audio.read(stereo, CHUNK);
  bool live = listener && listener.connected();
  if (live) {
    bool silent = MUTE_UNLESS_TALKING && !k1;
    for (size_t i = 0; i < n; i++) {
      int v = BOARD.monoMic ? stereo[2 * i] : stereo[2 * i] + stereo[2 * i + 1];
      mono[i] = silent ? 0 : constrain(v, -32768, 32767);
    }
    if (listener.write((const uint8_t *)mono, n * 2) == 0) { listener.stop(); Serial.println("listener gone"); }
  }
  audio.light(1, k1 ? 80 : 0, (!k1 && live) ? 30 : 0, 0);
  audio.light(2, 0, 0, k2 ? 80 : 2);
  audio.showLights();
}
