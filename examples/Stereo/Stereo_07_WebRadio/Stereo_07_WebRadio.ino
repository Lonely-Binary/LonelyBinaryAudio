/*
  Stereo Audio board - 07 Internet radio
  Connects to Wi-Fi and plays an MP3 radio stream through LINE OUT.
  Serial: + and - = volume.

  Put your Wi-Fi name and password below. STATION can be any http:// MP3 stream.
  Needs one more library: "ESP8266Audio" by Earle F. Philhower (Library Manager).
  Board: ESP32S3 Dev Module, PSRAM: OPI PSRAM, Partition Scheme: Huge APP.
*/
#include <LonelyBinaryAudio.h>
#include <LB_PlayerOutput.h>
#include <WiFi.h>
#include <AudioFileSourceICYStream.h>
#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>

#ifndef WIFI_SSID
#define WIFI_SSID "your-wifi-name"
#define WIFI_PASSWORD "your-wifi-password"
#endif
const char *STATION = "http://ice1.somafm.com/groovesalad-128-mp3";

LBAudio audio(LB_S3_STEREO);
LBAudioPlayerOutput out(audio);
AudioGeneratorMP3 *mp3 = nullptr;
AudioFileSourceICYStream *stream = nullptr;
AudioFileSourceBuffer *buffered = nullptr;
int volume = 70;

// Called by the stream when the station sends the name of the song.
void onTitle(void *, const char *type, bool, const char *text) {
  if (!strcmp(type, "StreamTitle")) Serial.printf("now playing: %s\n", text);
}

void startStream() {
  if (mp3) { mp3->stop(); delete mp3; mp3 = nullptr; }
  if (buffered) { delete buffered; buffered = nullptr; }
  if (stream) { delete stream; stream = nullptr; }
  Serial.printf("connecting to %s\n", STATION);
  stream = new AudioFileSourceICYStream(STATION);
  stream->RegisterMetadataCB(onTitle, nullptr);
  buffered = new AudioFileSourceBuffer(stream, 64 * 1024);   // about 4 seconds of sound at 128 kbit/s
  mp3 = new AudioGeneratorMP3();
  mp3->begin(buffered, &out);
}

void setup() {
  Serial.begin(115200);
  if (!audio.begin(44100)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setVolume(volume);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println(" connected");
  startStream();
}

void loop() {
  if (!mp3 || !mp3->isRunning() || !mp3->loop()) {     // stream ended or dropped: connect again
    Serial.println("stream stopped, trying again in 2 s");
    delay(2000);
    startStream();
  }
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '+') volume = min(100, volume + 5);
    if (c == '-') volume = max(0, volume - 5);
    if (c == '+' || c == '-') { audio.setVolume(volume); Serial.printf("volume %d\n", volume); }
  }
}
