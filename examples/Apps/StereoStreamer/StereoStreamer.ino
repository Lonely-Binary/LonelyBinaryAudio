/*
  Stereo Streamer - a network music player for the Stereo Audio board, one room or several
  Connect LINE OUT to any amplifier or powered speakers.

    Music    .mp3 and .wav files in the top folder of the microSD card, in random order,
             favorites three times as often
    Radio    internet radio stations (MP3 streams), kept in a list you edit on the web page
    Line in  whatever is plugged into LINE IN, passed straight to LINE OUT (this room only)

  Several rooms: put one board in each room. On the web page of the room that plays, tick the
  other rooms: they follow it and play the same sound at the same moment (within a few
  milliseconds). The playing room cuts the music into frames, stamps each one with the time it
  has to be heard, and sends it 1.5 seconds ahead; every room keeps its clock in step with the
  playing room and plays each frame on time.

  BOOT button: click = next song / next station, hold 2 s = next source,
               hold 6 s = forget the Wi-Fi and open the set-up network.
  Web page:    http://streamer-xxxx.local or the address spoken through the speakers after
               joining. First start: join the Wi-Fi network "Stereo-Streamer-xxxx" with a phone.
  Serial Monitor (115200): status, next, prev, p, vol N, music, radio, line, station N,
               follow ADDRESS, alone, wifi NAME PASSWORD, wifi forget.

  Needs the ESP8266Audio library (its MP3 decoder is used). Board: ESP32S3 Dev Module,
  PSRAM: OPI PSRAM, Partition Scheme: Huge APP.
*/
#define APP_VERSION "1.0.1"

#include <LonelyBinaryAudio.h>
#include <AudioGeneratorMP3.h>               // only to pull in the ESP8266Audio library
#include "libhelix-mp3/mp3dec.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <SD_MMC.h>
#include <Preferences.h>
#include <lwip/sockets.h>
#include <vector>
#include <new>
#include "types.h"
#include "voice.h"
#include "page.h"

#ifndef STREAMER_BOARD
#define STREAMER_BOARD LB_S3_STEREO
#endif

const int PORT_STREAM = 7711;                // TCP: frames from the playing room to its followers
const int PORT_CLOCK = 7712;                 // UDP: "what time is it on your clock?"
const int PORT_ROOMS = 7713;                 // UDP broadcast: every room says it is there
const int64_t LEAD_US = 1500000;             // frames leave this long before they are heard
const int MAX_FOLLOWERS = 4;
const int MAX_ROOMS = 8;
const int FAVORITE_WEIGHT = 3;
const int RING = 128;                        // frames waiting to be played (about 3 seconds)
const int OUTPUT_DELAY = 16 * 480;           // samples the output keeps in hand (the library's I2S buffer)
const char *FAVORITES_FILE = "/favorites.txt";
const char *DEFAULT_STATIONS = "Groove Salad|http://ice1.somafm.com/groovesalad-128-mp3\n"
                               "Drone Zone|http://ice1.somafm.com/dronezone-128-mp3\n"
                               "Secret Agent|http://ice1.somafm.com/secretagent-128-mp3\n";

LBAudio audio(STREAMER_BOARD);
WebServer server(80);
DNSServer dns;
Preferences settings;
WiFiUDP clockUdp, roomsUdp;
NetworkServer streamServer(PORT_STREAM);

// ---------------------------------------------------------------- frames and sessions
Frame *ring;                                 // in PSRAM
volatile int ringHead = 0, ringCount = 0;
Session sessions[4];
SemaphoreHandle_t ringLock, listLock;

int64_t nowUs() { return esp_timer_get_time(); }

void putSession(const Session &s) {
  xSemaphoreTake(ringLock, portMAX_DELAY);
  sessions[s.id & 3] = s;
  xSemaphoreGive(ringLock);
}
bool getSession(uint32_t id, Session &s) {
  xSemaphoreTake(ringLock, portMAX_DELAY);
  s = sessions[id & 3];
  xSemaphoreGive(ringLock);
  return s.id == id && s.codec != 0;
}
bool pushFrame(uint32_t session, uint32_t index, const uint8_t *data, int length) {
  bool ok = false;
  xSemaphoreTake(ringLock, portMAX_DELAY);
  if (ringCount < RING && length <= FRAME_BYTES) {
    Frame &f = ring[(ringHead + ringCount) % RING];
    f.session = session; f.index = index; f.length = length;
    memcpy(f.data, data, length);
    ringCount++;
    ok = true;
  }
  xSemaphoreGive(ringLock);
  return ok;
}
void clearFrames() {
  xSemaphoreTake(ringLock, portMAX_DELAY);
  ringCount = 0;
  xSemaphoreGive(ringLock);
}

// ---------------------------------------------------------------- state
const char *SOURCE_NAMES[] = {"music", "radio", "line"};
volatile Source source = SRC_MUSIC;
volatile bool paused = false;
volatile bool restartSource = true;          // the source task starts over (new song, new station, new source)
volatile int skip = 0;                       // +1 next, -1 previous
String playName = "";                        // play this song next (guarded by listLock)
int stationIndex = 0;
char nowTitle[160] = "";
char sourceError[100] = "";
int volume = 60;
String roomName;
uint32_t roomId;
bool cardReady = false;

IPAddress leaderIp;                          // 0.0.0.0: this room plays its own source
volatile bool following = false;
volatile bool followerLinked = false;
uint32_t followId = 0;                       // remembered across restarts

// what the player task measured, for the web page and for tests
volatile int64_t clockOffset = 0;            // playing room's clock minus ours
volatile int32_t clockRtt = 0;
volatile bool clockReady = false;
volatile float syncError = 0;                // samples, smoothed: + means we were early
volatile uint32_t statInserted = 0, statDropped = 0, statLate = 0, statGaps = 0, statPlayed = 0, statSilence = 0;
volatile uint32_t statSendSkipped = 0, statRebased = 0;

String sayText = "";                         // spoken by the player task
portMUX_TYPE sayMux = portMUX_INITIALIZER_UNLOCKED;
void say(const String &t) { portENTER_CRITICAL(&sayMux); sayText += t; portEXIT_CRITICAL(&sayMux); }

// ---------------------------------------------------------------- songs, favorites, stations
std::vector<String> songs, favorites, bag, history;
std::vector<Station> stations;

bool isMusicFile(const String &name) {
  String n = name; n.toLowerCase();
  return !n.startsWith(".") && (n.endsWith(".mp3") || n.endsWith(".wav"));
}
bool safeName(const String &name) { return name.length() && name.indexOf('/') < 0 && name.indexOf('\\') < 0 && isMusicFile(name); }
bool isFavoriteLocked(const String &name) { for (auto &f : favorites) if (f == name) return true; return false; }

void scanSongs() {
  std::vector<String> found;
  File root = SD_MMC.open("/");
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    String n = f.name();
    if (!f.isDirectory() && isMusicFile(n)) found.push_back(n);
    f.close();
  }
  xSemaphoreTake(listLock, portMAX_DELAY);
  songs = found;
  bag.clear();
  xSemaphoreGive(listLock);
}
void loadFavorites() {
  std::vector<String> found;
  File f = SD_MMC.open(FAVORITES_FILE);
  while (f && f.available()) { String l = f.readStringUntil('\n'); l.trim(); if (l != "") found.push_back(l); }
  if (f) f.close();
  xSemaphoreTake(listLock, portMAX_DELAY);
  favorites = found;
  xSemaphoreGive(listLock);
}
void setFavorite(const String &name, bool on) {
  xSemaphoreTake(listLock, portMAX_DELAY);
  for (size_t i = 0; i < favorites.size(); i++) if (favorites[i] == name) { favorites.erase(favorites.begin() + i); break; }
  if (on) favorites.push_back(name);
  bag.clear();
  File f = SD_MMC.open(FAVORITES_FILE, FILE_WRITE);
  if (f) { for (auto &s : favorites) f.println(s); f.close(); }
  xSemaphoreGive(listLock);
}
String drawSong() {                          // random, favorites more often, never the same song twice in a row
  String pick = "";
  xSemaphoreTake(listLock, portMAX_DELAY);
  if (playName != "") { pick = playName; playName = ""; }
  else if (!songs.empty()) {
    String last = history.empty() ? "" : history.back();
    for (int round = 0; round < 2 && pick == ""; round++) {
      if (bag.empty()) {
        for (auto &s : songs) for (int i = 0; i < (isFavoriteLocked(s) ? FAVORITE_WEIGHT : 1); i++) bag.push_back(s);
        for (int i = bag.size() - 1; i > 0; i--) std::swap(bag[i], bag[random(i + 1)]);
      }
      for (int i = bag.size() - 1; i >= 0; i--)
        if (bag[i] != last || songs.size() == 1) { pick = bag[i]; bag.erase(bag.begin() + i); break; }
      if (pick == "") bag.clear();
    }
  }
  if (pick != "") { history.push_back(pick); if (history.size() > 50) history.erase(history.begin()); }
  xSemaphoreGive(listLock);
  return pick;
}
String previousSong() {
  String pick = "";
  xSemaphoreTake(listLock, portMAX_DELAY);
  if (history.size() >= 2) { history.pop_back(); pick = history.back(); history.pop_back(); }
  else if (history.size() == 1) { pick = history.back(); history.pop_back(); }
  xSemaphoreGive(listLock);
  return pick;
}
void loadStations(const String &text) {
  stations.clear();
  int from = 0;
  while (from < (int)text.length()) {
    int end = text.indexOf('\n', from);
    if (end < 0) end = text.length();
    String line = text.substring(from, end);
    int bar = line.indexOf('|');
    if (bar > 0) stations.push_back({line.substring(0, bar), line.substring(bar + 1)});
    from = end + 1;
  }
}
void saveStations() {
  String text;
  for (auto &s : stations) text += s.name + "|" + s.url + "\n";
  settings.putString("stations", text);
}

// ---------------------------------------------------------------- followers of this room
Follower *followers;                         // MAX_FOLLOWERS, in PSRAM
Session liveSession;                         // what a room that joins now needs first

void closeFollower(Follower &f) { f.client.stop(); f.pendingLength = 0; f.stuckSince = 0; }

// Sends without ever waiting. A room that cannot keep up misses frames, the others are not held back.
void sendTo(Follower &f, uint8_t type, const uint8_t *head, int headLength, const uint8_t *body, int bodyLength) {
  if (!f.client.connected()) { if (f.client) closeFollower(f); return; }
  int fd = f.client.fd();
  if (f.pendingLength) {
    int n = send(fd, f.pending, f.pendingLength, MSG_DONTWAIT);
    if (n > 0) { memmove(f.pending, f.pending + n, f.pendingLength - n); f.pendingLength -= n; }
    if (f.pendingLength) {
      statSendSkipped++;
      if (!f.stuckSince) f.stuckSince = millis();
      else if (millis() - f.stuckSince > 4000) closeFollower(f);   // gone or far too slow
      return;
    }
  }
  f.stuckSince = 0;
  uint8_t *m = f.pending;
  uint32_t length = headLength + bodyLength;
  m[0] = 'L'; m[1] = 'B'; m[2] = type; m[3] = 0;
  memcpy(m + 4, &length, 4);
  memcpy(m + 8, head, headLength);
  if (bodyLength) memcpy(m + 8 + headLength, body, bodyLength);
  int total = 8 + length;
  int n = send(fd, m, total, MSG_DONTWAIT);
  if (n < 0) n = 0;
  if (n < total) { memmove(m, m + n, total - n); f.pendingLength = total - n; }
}
void sendSession(Follower &f, const Session &s) {
  uint8_t h[20];
  memcpy(h, &s.id, 4); h[4] = s.codec; h[5] = 0; memcpy(h + 6, &s.spf, 2); memcpy(h + 8, &s.rate, 4); memcpy(h + 12, &s.t0, 8);
  sendTo(f, 1, h, 20, (const uint8_t *)nowTitle, strlen(nowTitle));
}
void acceptFollowers() {
  NetworkClient c = streamServer.accept();
  if (!c) return;
  c.setNoDelay(true);
  for (int i = 0; i < MAX_FOLLOWERS; i++) {
    if (followers[i].client && followers[i].client.connected()) continue;
    closeFollower(followers[i]);
    followers[i].client = c;
    if (liveSession.codec) sendSession(followers[i], liveSession);
    Serial.printf("room joined: %s\n", c.remoteIP().toString().c_str());
    return;
  }
  c.stop();                                  // full
}
int followerCount() {
  int n = 0;
  for (int i = 0; i < MAX_FOLLOWERS; i++) if (followers[i].client && followers[i].client.connected()) n++;
  return n;
}

// Hands one frame to this room's player and to every follower.
void release(const Session &s, uint32_t index, const uint8_t *data, int length) {
  while (!pushFrame(s.id, index, data, length) && !restartSource) delay(5);
  uint8_t h[8];
  memcpy(h, &s.id, 4); memcpy(h + 4, &index, 4);
  for (int i = 0; i < MAX_FOLLOWERS; i++) if (followers[i].client) sendTo(followers[i], 2, h, 8, data, length);
}
// A new session: frame `firstIndex` is heard LEAD_US from now, or at `notBefore` if that is later.
void startSession(Session &s, uint8_t codec, uint32_t rate, uint16_t spf, int64_t notBefore, uint32_t firstIndex = 0) {
  static uint32_t counter = (uint32_t)esp_random() << 8;
  s.id = ++counter;
  s.codec = codec; s.rate = rate; s.spf = spf;
  s.t0 = max(nowUs() + LEAD_US, notBefore) - (int64_t)firstIndex * spf * 1000000 / rate;
  putSession(s);
  liveSession = s;
  for (int i = 0; i < MAX_FOLLOWERS; i++) if (followers[i].client) sendSession(followers[i], s);
}

// ---------------------------------------------------------------- the source: files and stations, cut into frames
struct ByteSource {                          // a file on the card or a station on the internet
  File file;
  HTTPClient http;
  NetworkClientSecure secure;
  NetworkClient *net = nullptr;
  bool isFile = false;
  uint32_t lastData = 0;
  void close() { if (isFile) file.close(); else http.end(); net = nullptr; isFile = false; }
  // -1: the end (or the station went silent for 8 seconds), 0: nothing right now, else bytes read
  int read(uint8_t *to, int max) {
    if (isFile) { int n = file.read(to, max); return n > 0 ? n : -1; }
    if (!net) return -1;
    int n = net->available();
    if (n > 0) { lastData = millis(); return net->read(to, min(n, max)); }
    if (!net->connected() || millis() - lastData > 8000) return -1;
    return 0;
  }
};
ByteSource in;
uint8_t *inBuffer;                           // 8 kB window on the stream
int inFill = 0;
const int IN_SIZE = 8192;

bool fill(int need) {                        // makes sure the window holds `need` bytes; false at the end
  uint32_t started = millis();
  while (inFill < need) {
    if (restartSource || skip) return false;
    int n = in.read(inBuffer + inFill, IN_SIZE - inFill);
    if (n < 0) return false;
    if (n == 0) { if (millis() - started > 10000) return false; delay(5); continue; }
    inFill += n;
  }
  return true;
}
void drop(int n) { memmove(inBuffer, inBuffer + n, inFill - n); inFill -= n; }

// Reads an MP3 frame header. Returns the frame's length in bytes, 0 if these 4 bytes are not a header.
int mp3Header(const uint8_t *h, uint32_t &rate, uint16_t &spf) {
  static const uint16_t RATES[3] = {44100, 48000, 32000};
  static const uint16_t KBPS1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
  static const uint16_t KBPS2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
  if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0) return 0;
  int version = (h[1] >> 3) & 3, layer = (h[1] >> 1) & 3;      // version 3 = MPEG1, 2 = MPEG2, 0 = MPEG2.5
  int bitrate = h[2] >> 4, rateIndex = (h[2] >> 2) & 3, padding = (h[2] >> 1) & 1;
  if (version == 1 || layer != 1 || bitrate == 0 || bitrate == 15 || rateIndex == 3) return 0;
  rate = RATES[rateIndex] >> (version == 3 ? 0 : version == 2 ? 1 : 2);
  spf = version == 3 ? 1152 : 576;
  int kbps = version == 3 ? KBPS1[bitrate] : KBPS2[bitrate];
  return (version == 3 ? 144000 : 72000) * kbps / rate + padding;
}

void setTitle(const String &t) { strlcpy(nowTitle, t.c_str(), sizeof(nowTitle)); }
void setError(const char *e) { strlcpy(sourceError, e, sizeof(sourceError)); if (*e) Serial.printf("source: %s\n", e); }

// Waits until it is time to let frame `index` go (LEAD_US before it is heard). If the source fell behind,
// the session is moved later, so that the rooms stay together instead of dropping what arrives late.
bool pace(Session &s, uint32_t index) {
  int64_t due = s.t0 + (int64_t)index * s.spf * 1000000 / s.rate;
  while (true) {
    if (restartSource || skip) return false;
    while (paused && !restartSource && !skip) { delay(20); acceptFollowers(); }
    int64_t early = due - nowUs() - LEAD_US;
    if (early > 0) { acceptFollowers(); delay(min<int64_t>(early / 1000 + 1, 10)); continue; }
    if (early < -LEAD_US + 400000) {         // less than 0.4 s left: too late for the other rooms
      startSession(s, s.codec, s.rate, s.spf, 0, index);         // frame numbers go on, only the clock moves
      statRebased++;
      due = s.t0 + (int64_t)index * s.spf * 1000000 / s.rate;
      continue;
    }
    return true;
  }
}

int64_t lastEnd = 0;                         // when the previous song ends, for songs that follow without a gap

void playMp3Stream() {
  Session s;
  uint32_t index = 0, rate = 0, r2;
  uint16_t spf = 0, s2;
  inFill = 0;
  if (!fill(10)) return;
  if (!memcmp(inBuffer, "ID3", 3)) {         // skip the tag at the start of a file
    int tag = 10 + ((inBuffer[6] & 0x7F) << 21 | (inBuffer[7] & 0x7F) << 14 | (inBuffer[8] & 0x7F) << 7 | (inBuffer[9] & 0x7F));
    while (tag > 0) { if (!fill(1)) return; int n = min(tag, inFill); drop(n); tag -= n; }
  }
  int junk = 0;
  while (true) {
    if (!fill(4)) break;
    int length = mp3Header(inBuffer, r2, s2);
    // a real header is followed by another header one frame later
    if (length && fill(length + 4) && (rate ? r2 == rate : true)) {
      uint32_t r3; uint16_t s3;
      if (mp3Header(inBuffer + length, r3, s3) && r3 == r2) {
        if (!rate) { rate = r2; spf = s2; startSession(s, CODEC_MP3, rate, spf, lastEnd); }
        if (!pace(s, index)) break;
        release(s, index++, inBuffer, length);
        drop(length);
        junk = 0;
        continue;
      }
    } else if (length && inFill < length + 4) break;             // the last frame of a file
    drop(1);
    if (++junk > 200000) { setError("This is not an MP3 stream"); break; }
  }
  if (rate) lastEnd = s.t0 + (int64_t)index * spf * 1000000 / rate;
}

void playWavFile() {
  Session s;
  inFill = 0;
  if (!fill(12) || memcmp(inBuffer, "RIFF", 4) || memcmp(inBuffer + 8, "WAVE", 4)) { setError("Not a WAV file"); return; }
  drop(12);
  uint32_t rate = 0, dataLeft = 0;
  int channels = 0, bits = 0;
  while (fill(8)) {                          // walk the chunks to "fmt " and "data"
    uint32_t size; memcpy(&size, inBuffer + 4, 4);
    bool fmt = !memcmp(inBuffer, "fmt ", 4), data = !memcmp(inBuffer, "data", 4);
    drop(8);
    if (data) { dataLeft = size; break; }
    if (fmt && fill(16)) { memcpy(&channels, inBuffer + 2, 2); memcpy(&rate, inBuffer + 4, 4); memcpy(&bits, inBuffer + 14, 2); }
    size += size & 1;
    while (size > 0) { if (!fill(1)) return; int n = min<uint32_t>(size, inFill); drop(n); size -= n; }
  }
  if (bits != 16 || channels < 1 || channels > 2 || rate < 8000 || rate > 48000) { setError("WAV must be 16-bit, mono or stereo"); return; }
  startSession(s, CODEC_PCM, rate, 1152, lastEnd);
  static int16_t block[2 * 1152];
  uint32_t index = 0;
  int bytesPerFrame = 2 * channels;
  while (dataLeft >= (uint32_t)bytesPerFrame) {
    int frames = min<uint32_t>(1152, dataLeft / bytesPerFrame);
    if (!fill(frames * bytesPerFrame)) break;
    memset(block, 0, sizeof(block));
    const int16_t *p = (const int16_t *)inBuffer;
    for (int i = 0; i < frames; i++) { block[2 * i] = p[i * channels]; block[2 * i + 1] = p[i * channels + channels - 1]; }
    drop(frames * bytesPerFrame);
    dataLeft -= frames * bytesPerFrame;
    if (!pace(s, index)) break;
    release(s, index++, (const uint8_t *)block, sizeof(block));
  }
  lastEnd = s.t0 + (int64_t)index * 1152 * 1000000 / rate;
}

void sourceTask(void *) {
  String song;
  while (true) {
    acceptFollowers();
    if (following) { delay(50); continue; }
    if (restartSource) { restartSource = false; clearFrames(); lastEnd = 0; liveSession.codec = 0; }
    static bool monitoring = false;
    if (monitoring != (source == SRC_LINE)) { monitoring = source == SRC_LINE; audio.monitor(monitoring); }
    if (source == SRC_LINE) { setTitle("Line in"); while (!restartSource && !following) { delay(50); acceptFollowers(); } continue; }
    int step = skip; skip = 0;
    if (step) { clearFrames(); lastEnd = 0; }
    setError("");
    if (source == SRC_MUSIC) {
      song = step < 0 ? previousSong() : "";
      if (song == "") song = drawSong();
      if (!cardReady || song == "") { setTitle(""); setError(cardReady ? "No songs on the card" : "No card"); for (int i = 0; i < 40 && !restartSource; i++) delay(50); continue; }
      in.file = SD_MMC.open("/" + song);
      if (!in.file) { setError("Cannot open the song"); delay(500); continue; }
      in.isFile = true;
      setTitle(song);
      Serial.printf("playing %s\n", song.c_str());
      String lower = song; lower.toLowerCase();
      if (lower.endsWith(".wav")) playWavFile(); else playMp3Stream();
      in.close();
    } else {
      if (stations.empty()) { setError("No stations"); delay(500); continue; }
      if (step) stationIndex = (stationIndex + step + stations.size()) % stations.size();
      if (stationIndex >= (int)stations.size()) stationIndex = 0;
      Station st = stations[stationIndex];
      setTitle(st.name);
      Serial.printf("station %s\n", st.name.c_str());
      if (WiFi.status() != WL_CONNECTED) { setError("No Wi-Fi"); delay(1000); continue; }
      bool ok = st.url.startsWith("https") ? (in.secure.setInsecure(), in.http.begin(in.secure, st.url)) : in.http.begin(st.url);
      in.http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
      in.http.setConnectTimeout(6000);
      int code = ok ? in.http.GET() : -1;
      if (code != 200) { in.http.end(); setError("The station does not answer"); for (int i = 0; i < 60 && !restartSource && !skip; i++) delay(50); continue; }
      in.net = in.http.getStreamPtr();
      in.isFile = false;
      in.lastData = millis();
      playMp3Stream();
      in.close();
      if (!restartSource && !skip) delay(1000);          // the station dropped us: try again
    }
  }
}

// ---------------------------------------------------------------- following another room
bool readAll(NetworkClient &c, uint8_t *to, int length) {
  int got = 0;
  uint32_t last = millis();
  while (got < length) {
    if (!following) return false;
    int n = c.available() ? c.read(to + got, length - got) : 0;
    if (n > 0) { got += n; last = millis(); continue; }
    if (!c.connected() || millis() - last > 6000) return false;
    delay(2);
  }
  return true;
}

void followerTask(void *) {
  static uint8_t head[8], body[FRAME_BYTES + 32];
  NetworkClient c;
  while (true) {
    if (!following || WiFi.status() != WL_CONNECTED) { delay(100); continue; }
    clockReady = false;
    if (!c.connect(leaderIp, PORT_STREAM, 3000)) { delay(1000); continue; }
    c.setNoDelay(true);
    followerLinked = true;
    clearFrames();
    Serial.printf("following %s\n", leaderIp.toString().c_str());
    while (following && readAll(c, head, 8)) {
      uint32_t length; memcpy(&length, head + 4, 4);
      if (head[0] != 'L' || head[1] != 'B' || length > sizeof(body)) break;
      if (!readAll(c, body, length)) break;
      if (head[2] == 1 && length >= 20) {
        Session s;
        memcpy(&s.id, body, 4); s.codec = body[4]; memcpy(&s.spf, body + 6, 2); memcpy(&s.rate, body + 8, 4); memcpy(&s.t0, body + 12, 8);
        putSession(s);
        int n = min<int>(length - 20, sizeof(nowTitle) - 1);
        memcpy(nowTitle, body + 20, n); nowTitle[n] = 0;
      } else if (head[2] == 2 && length >= 8) {
        uint32_t session, index; memcpy(&session, body, 4); memcpy(&index, body + 4, 4);
        if (!pushFrame(session, index, body + 8, length - 8)) statLate++;
      }
    }
    c.stop();
    followerLinked = false;
    clearFrames();
    delay(500);
  }
}

// Clock: answers other rooms, and when following asks the playing room. Rooms: says "I am here" and listens.
Room rooms[MAX_ROOMS];

void netTask(void *) {
  struct Ping { char tag; uint8_t pad[3]; uint32_t seq; int64_t t1, t2; } ping;
  struct Sample { int32_t rtt; int64_t offset; } samples[16];
  int sampleCount = 0, sampleAt = 0;
  uint32_t seq = 0, lastPing = 0, lastHello = 0, pingsSent = 0;
  bool wasFollowing = false, open = false;
  while (true) {
    if (WiFi.status() != WL_CONNECTED) { open = false; delay(200); continue; }
    if (!open) { clockUdp.begin(PORT_CLOCK); roomsUdp.begin(PORT_ROOMS); open = true; }
    uint32_t now = millis();
    // 1. the clock
    while (clockUdp.parsePacket() >= (int)sizeof(Ping)) {
      int64_t arrived = nowUs();
      clockUdp.read((uint8_t *)&ping, sizeof(ping));
      if (ping.tag == 'Q') {                 // a question: answer with our time
        ping.tag = 'A'; ping.t2 = arrived;
        clockUdp.beginPacket(clockUdp.remoteIP(), clockUdp.remotePort());
        clockUdp.write((uint8_t *)&ping, sizeof(ping));
        clockUdp.endPacket();
      } else if (ping.tag == 'A' && following && clockUdp.remoteIP() == leaderIp) {
        int32_t rtt = arrived - ping.t1;
        if (rtt >= 0 && rtt < 200000) {
          samples[sampleAt] = {rtt, ping.t2 - (ping.t1 + rtt / 2)};
          sampleAt = (sampleAt + 1) % 16;
          sampleCount = min(sampleCount + 1, 16);
          int best = 0;                      // the fastest answer of the last 16 is the most exact one
          for (int i = 1; i < sampleCount; i++) if (samples[i].rtt < samples[best].rtt) best = i;
          clockOffset = samples[best].offset;
          clockRtt = samples[best].rtt;
          if (sampleCount >= 4) clockReady = true;
        }
      }
    }
    if (following != wasFollowing) { wasFollowing = following; sampleCount = sampleAt = 0; pingsSent = 0; clockReady = false; if (!following) clockOffset = 0; }
    if (following && now - lastPing > (pingsSent < 10 ? 100u : 1000u)) {
      lastPing = now; pingsSent++;
      ping.tag = 'Q'; ping.seq = ++seq; ping.t2 = 0;
      clockUdp.beginPacket(leaderIp, PORT_CLOCK);
      ping.t1 = nowUs();
      clockUdp.write((uint8_t *)&ping, sizeof(ping));
      clockUdp.endPacket();
    }
    // 2. the rooms
    if (now - lastHello > 2000) {
      lastHello = now;
      char line[200];
      uint32_t leaderId = 0;
      for (auto &r : rooms) if (following && r.id && r.ip == leaderIp) leaderId = r.id;
      snprintf(line, sizeof(line), "LBS1|%08X|%s|%08X|%d|%d|%s", (unsigned)roomId, roomName.c_str(), (unsigned)leaderId, volume,
               following ? followerLinked : !paused, nowTitle);
      roomsUdp.beginPacket(WiFi.broadcastIP(), PORT_ROOMS);
      roomsUdp.write((uint8_t *)line, strlen(line));
      roomsUdp.endPacket();
    }
    int size;
    while ((size = roomsUdp.parsePacket()) > 0) {
      char line[200];
      int n = roomsUdp.read((uint8_t *)line, sizeof(line) - 1);
      line[max(n, 0)] = 0;
      char name[32] = "", title[64] = "";
      unsigned id = 0, leader = 0; int vol = 0, playing = 0;
      if (sscanf(line, "LBS1|%8X|%31[^|]|%8X|%d|%d|%63[^\n]", &id, name, &leader, &vol, &playing, title) < 5 || id == roomId) continue;
      Room *slot = nullptr;
      for (auto &r : rooms) if (r.id == id) slot = &r;
      if (!slot) for (auto &r : rooms) if (!slot && (r.id == 0 || now - r.seen > 10000)) slot = &r;
      if (!slot) continue;
      slot->id = id; slot->ip = roomsUdp.remoteIP(); slot->leader = leader; slot->volume = vol; slot->playing = playing; slot->seen = now;
      strlcpy(slot->name, name, sizeof(slot->name)); strlcpy(slot->title, title, sizeof(slot->title));
      if (followId == id && !following) { leaderIp = slot->ip; following = true; }      // after a restart: back to the room we followed
    }
    delay(2);
  }
}

// ---------------------------------------------------------------- the player: every frame at its time
inline int16_t muLaw(uint8_t u) {
  u = ~u;
  int t = ((u & 0x0F) << 3) + 0x84;
  t <<= (u & 0x70) >> 4;
  return (u & 0x80) ? (0x84 - t) : (t - 0x84);
}
void speak(const String &text) {
  static int16_t frames[2 * 256];
  float step = (float)VOICE_RATE / audio.sampleRate();
  for (const char *p = text.c_str(); *p; p++) {
    if (*p == ' ') { audio.silence(180); continue; }
    for (int i = 0; i < VOICE_COUNT; i++) {
      if (VOICE[i].id != *p) continue;
      for (float at = 0; at < VOICE[i].length - 1;) {
        int n = 0;
        for (; n < 256 && at < VOICE[i].length - 1; n++, at += step) {
          int k = (int)at; float f = at - k;
          frames[2 * n] = frames[2 * n + 1] = (int16_t)(muLaw(pgm_read_byte(VOICE[i].data + k)) * (1 - f) + muLaw(pgm_read_byte(VOICE[i].data + k + 1)) * f);
        }
        audio.write(frames, n);
      }
      audio.silence(*p == '.' ? 200 : 60);
      break;
    }
  }
}

void playerTask(void *) {
  static int16_t pcm[2 * (1152 + 8)], quiet[2 * 1152];
  static Frame frame;
  HMP3Decoder mp3 = MP3InitDecoder();
  uint32_t lastSession = 0, lastIndex = 0;
  float filtered = 0;
  bool locked = false;                       // true once the frames come out at their time
  while (true) {
    String text;
    portENTER_CRITICAL(&sayMux); text = sayText; sayText = ""; portEXIT_CRITICAL(&sayMux);
    if (text != "") { speak(text); locked = false; }

    bool have = false;
    xSemaphoreTake(ringLock, portMAX_DELAY);
    if (ringCount) { memcpy(&frame, &ring[ringHead], offsetof(Frame, data) + ring[ringHead].length); have = true; }
    xSemaphoreGive(ringLock);
    Session s;
    bool usable = have && getSession(frame.session, s) && (!following || clockReady);
    if (!usable) {
      if (have && !following) { xSemaphoreTake(ringLock, portMAX_DELAY); if (ringCount) { ringHead = (ringHead + 1) % RING; ringCount--; } xSemaphoreGive(ringLock); }
      audio.write(quiet, 256);               // keeps the output full, so its delay stays the same
      statSilence++; locked = false;
      continue;
    }
    if (s.rate != audio.sampleRate()) { audio.setSampleRate(s.rate); locked = false; }

    // Which sample would be heard if we wrote it now, and which one does this frame start with?
    int64_t start = s.t0 - clockOffset;      // our clock when sample 0 is heard
    double position = (double)(nowUs() - start) * s.rate / 1e6 + OUTPUT_DELAY;
    double delta = (double)frame.index * s.spf - position;       // + : the frame is early
    int trim = 0;
    if (!locked || fabs(delta) > 2000) {     // coarse: wait in silence, or throw away what is too late
      if (delta > 0) {
        audio.write(quiet, (int)min(delta, 1152.0));
        statSilence++;
        if (delta <= 1152) { locked = true; filtered = 0; } else continue;
      } else if (delta <= -(double)s.spf) {
        xSemaphoreTake(ringLock, portMAX_DELAY); if (ringCount) { ringHead = (ringHead + 1) % RING; ringCount--; } xSemaphoreGive(ringLock);
        statLate++; locked = false;
        continue;
      } else { trim = (int)-delta; locked = true; filtered = 0; }
    } else filtered += (delta - filtered) / 128;
    xSemaphoreTake(ringLock, portMAX_DELAY); if (ringCount) { ringHead = (ringHead + 1) % RING; ringCount--; } xSemaphoreGive(ringLock);

    // decode
    int count = s.spf;
    if (frame.session != lastSession) { lastSession = frame.session; }
    else if (frame.index != lastIndex + 1) statGaps++;
    lastIndex = frame.index;
    if (s.codec == CODEC_MP3) {
      unsigned char *p = frame.data;
      int left = frame.length;
      MP3FrameInfo info;
      if (MP3Decode(mp3, &p, &left, pcm, 0) == ERR_MP3_NONE) {
        MP3GetLastFrameInfo(mp3, &info);
        count = info.outputSamps / info.nChans;
        if (info.nChans == 1) for (int i = count - 1; i >= 0; i--) pcm[2 * i] = pcm[2 * i + 1] = pcm[i];
      } else memset(pcm, 0, 4 * s.spf);      // the first frames after joining lean on frames we never had
    } else {
      count = min<int>(frame.length / 4, 1152);
      memcpy(pcm, frame.data, count * 4);
    }
    // fine: a clock that runs a little fast or slow is followed by one sample more or less now and then
    int16_t *out = pcm + 2 * trim;
    count -= trim;
    int correct = constrain((int)(filtered / 64), -3, 3);     // nothing while within 64 samples (1.5 ms)
    if (correct > 0 && count > 0) {          // we are early: repeat the last sample
      for (int i = 0; i < correct; i++) { out[2 * (count + i)] = out[2 * count - 2]; out[2 * (count + i) + 1] = out[2 * count - 1]; }
      count += correct; statInserted += correct;
    } else if (correct < 0 && count > 8) { count += correct; statDropped -= correct; }
    if (count > 0) audio.write(out, count);
    syncError = filtered;
    statPlayed++;
  }
}

// ---------------------------------------------------------------- Wi-Fi
enum WifiState { WIFI_IDLE, WIFI_JOINING, WIFI_JOINED, WIFI_OWN_NETWORK };
WifiState wifiState = WIFI_IDLE;
uint32_t wifiSince = 0, joinAfterAt = 0;
String joinAfter = "", hostName;

String jsonText(const String &s) {
  String o = "\"";
  for (char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if ((uint8_t)c < 0x20) o += ' '; else o += c; }
  return o + "\"";
}
void startOwnNetwork() {
  char name[40];
  snprintf(name, sizeof(name), "Stereo-Streamer-%04X", (uint16_t)roomId);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(name);
  dns.start(53, "*", WiFi.softAPIP());
  server.begin();
  wifiState = WIFI_OWN_NETWORK;
  say("s");
  Serial.printf("own network \"%s\", page at http://%s\n", name, WiFi.softAPIP().toString().c_str());
}
void startJoining() {
  String ssid = settings.getString("ssid", "");
  if (ssid == "") { startOwnNetwork(); return; }
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(hostName.c_str());
  WiFi.begin(ssid.c_str(), settings.getString("pass", "").c_str());
  wifiState = WIFI_JOINING;
  wifiSince = millis();
  Serial.printf("joining \"%s\"\n", ssid.c_str());
}
void checkWifi() {
  if (wifiState == WIFI_JOINING) {
    if (WiFi.status() == WL_CONNECTED) {
      WiFi.setSleep(false);                  // the clock answers and the frames must not wait for a sleeping radio
      MDNS.begin(hostName.c_str());
      MDNS.addService("http", "tcp", 80);
      server.begin();
      streamServer.begin();
      wifiState = WIFI_JOINED;
      String ip = WiFi.localIP().toString();
      if (!settings.getBool("quiet", false)) say("c " + ip);
      Serial.printf("connected: http://%s  or  http://%s.local\n", ip.c_str(), hostName.c_str());
    } else if (millis() - wifiSince > 15000) {
      Serial.println("could not join");
      say("x");
      WiFi.disconnect(true);
      startOwnNetwork();
    }
  }
  if (wifiState == WIFI_JOINED && WiFi.status() != WL_CONNECTED && millis() - wifiSince > 20000) { wifiSince = millis(); WiFi.reconnect(); }
  if (wifiState == WIFI_JOINED || wifiState == WIFI_OWN_NETWORK) {
    if (wifiState == WIFI_OWN_NETWORK) dns.processNextRequest();
    server.handleClient();
    if (joinAfter != "" && millis() > joinAfterAt) { joinAfter = ""; server.stop(); startJoining(); }
  }
}

// ---------------------------------------------------------------- commands (web page, serial, BOOT)
void setVolume(int v) { volume = constrain(v, 0, 100); audio.setVolume(volume); settings.putInt("volume", volume); }
void setSource(Source s) { source = s; settings.putInt("source", s); paused = false; restartSource = true; }
void follow(IPAddress ip) {
  following = false;
  delay(50);
  leaderIp = ip;
  followId = 0;
  if (ip != IPAddress()) {
    for (auto &r : rooms) if (r.id && r.ip == ip) followId = r.id;
    audio.monitor(false);
    restartSource = true;                    // the source task lets go of its song or station
    clearFrames();
    following = true;
  } else { clearFrames(); restartSource = true; }
  settings.putUInt("follow", followId);
}

void sendJson(const String &json) { server.send(200, "application/json", json); }

void handleState() {
  String j = "{\"version\":\"" APP_VERSION "\",\"id\":\"" + String(roomId, HEX) + "\",\"name\":" + jsonText(roomName);
  j += ",\"host\":" + jsonText(hostName) + ",\"source\":\"" + SOURCE_NAMES[source] + "\",\"title\":" + jsonText(nowTitle);
  j += ",\"error\":" + jsonText(sourceError) + ",\"playing\":" + (paused ? "false" : "true") + ",\"volume\":" + volume;
  j += ",\"ip\":\"" + WiFi.localIP().toString() + "\",\"quiet\":" + (settings.getBool("quiet", false) ? "true" : "false");
  j += ",\"station\":" + String(stationIndex) + ",\"card\":" + (cardReady ? "true" : "false");
  j += ",\"following\":" + (following ? jsonText(leaderIp.toString()) : String("null")) + ",\"linked\":" + (followerLinked ? "true" : "false");
  j += ",\"followers\":" + String(followerCount()) + ",\"songs\":" + String(songs.size());
  bool fav = false;
  if (source == SRC_MUSIC && !following) { xSemaphoreTake(listLock, portMAX_DELAY); fav = isFavoriteLocked(nowTitle); xSemaphoreGive(listLock); }
  j += ",\"favorite\":" + String(fav ? "true" : "false");
  j += ",\"sync\":{\"offsetUs\":" + String((double)clockOffset, 0) + ",\"rttUs\":" + clockRtt + ",\"ready\":" + (clockReady ? "true" : "false");
  j += ",\"errorSamples\":" + String(syncError, 1) + ",\"rate\":" + audio.sampleRate() + ",\"inserted\":" + statInserted + ",\"dropped\":" + statDropped;
  j += ",\"late\":" + String(statLate) + ",\"gaps\":" + statGaps + ",\"played\":" + statPlayed + ",\"silence\":" + statSilence;
  j += ",\"waiting\":" + String(ringCount) + ",\"sendSkipped\":" + statSendSkipped + ",\"rebased\":" + statRebased + ",\"clockUs\":" + String((double)nowUs(), 0) + "}}";
  sendJson(j);
}
void handleRooms() {
  String j = "[";
  uint32_t now = millis();
  for (auto &r : rooms) {
    if (!r.id || now - r.seen > 10000) continue;
    if (j.length() > 1) j += ",";
    j += "{\"id\":\"" + String(r.id, HEX) + "\",\"name\":" + jsonText(r.name) + ",\"ip\":\"" + r.ip.toString() + "\",\"volume\":" + String(r.volume);
    j += ",\"leader\":\"" + String(r.leader, HEX) + "\",\"playing\":" + (r.playing ? "true" : "false") + ",\"title\":" + jsonText(r.title) + "}";
  }
  sendJson(j + "]");
}
void handleSongs() {
  String j = "[";
  xSemaphoreTake(listLock, portMAX_DELAY);
  for (size_t i = 0; i < songs.size(); i++) {
    if (i) j += ",";
    j += "{\"name\":" + jsonText(songs[i]) + ",\"favorite\":" + (isFavoriteLocked(songs[i]) ? "true" : "false") + "}";
  }
  xSemaphoreGive(listLock);
  sendJson(j + "]");
}
void handleStations() {
  String j = "[";
  for (size_t i = 0; i < stations.size(); i++) { if (i) j += ","; j += "{\"name\":" + jsonText(stations[i].name) + ",\"url\":" + jsonText(stations[i].url) + "}"; }
  sendJson(j + "]");
}
void handleCommand() {
  String c = server.arg("c"), name = server.arg("name");
  int value = server.arg("value").toInt();
  if (c == "toggle") paused = !paused;
  else if (c == "next") { paused = false; skip = 1; }
  else if (c == "prev") { paused = false; skip = -1; }
  else if (c == "volume") setVolume(value);
  else if (c == "source") { for (int i = 0; i < 3; i++) if (name == SOURCE_NAMES[i]) setSource((Source)i); }
  else if (c == "play" && safeName(name)) { xSemaphoreTake(listLock, portMAX_DELAY); playName = name; xSemaphoreGive(listLock); source = SRC_MUSIC; paused = false; restartSource = true; }
  else if (c == "station" && value >= 0 && value < (int)stations.size()) { stationIndex = value; settings.putInt("station", value); source = SRC_RADIO; paused = false; restartSource = true; }
  else if (c == "favorite" && safeName(name)) setFavorite(name, value);
  else if (c == "delete" && safeName(name)) {
    if (name == nowTitle && source == SRC_MUSIC) skip = 1;
    delay(100);
    SD_MMC.remove("/" + name);
    setFavorite(name, false);
    scanSongs();
  }
  else if (c == "addstation" && name.length() && server.arg("url").startsWith("http") && name.indexOf('|') < 0 && stations.size() < 30) { stations.push_back({name, server.arg("url")}); saveStations(); }
  else if (c == "delstation" && value >= 0 && value < (int)stations.size()) { stations.erase(stations.begin() + value); saveStations(); if (stationIndex >= value && stationIndex > 0) stationIndex--; }
  else if (c == "rename" && name.length() && name.length() < 30 && name.indexOf('|') < 0) { roomName = name; settings.putString("name", name); }
  else if (c == "quiet") settings.putBool("quiet", value);
  else if (c == "follow") { IPAddress ip; if (name == "" || ip.fromString(name)) follow(name == "" ? IPAddress() : ip); }
  else { server.send(400, "application/json", "{\"ok\":false}"); return; }
  sendJson("{\"ok\":true}");
}

File uploadFile;
String uploadName, uploadError;
void handleUploadData() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    uploadError = "";
    uploadName = up.filename;
    int slash = max(uploadName.lastIndexOf('/'), uploadName.lastIndexOf('\\'));
    if (slash >= 0) uploadName = uploadName.substring(slash + 1);
    if (!cardReady) uploadError = "No card";
    else if (!safeName(uploadName)) uploadError = "Only .mp3 and .wav files";
    else {
      if (uploadName == nowTitle && source == SRC_MUSIC) { skip = 1; delay(100); }
      uploadFile = SD_MMC.open("/" + uploadName, FILE_WRITE);
      if (!uploadFile) uploadError = "Cannot write to the card";
    }
  } else if (up.status == UPLOAD_FILE_WRITE && uploadFile) {
    if (uploadFile.write(up.buf, up.currentSize) != up.currentSize) uploadError = "The card is full";
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    if (uploadFile) {
      uploadFile.close();
      if (up.status == UPLOAD_FILE_ABORTED) uploadError = "Upload stopped";
      if (uploadError != "") SD_MMC.remove("/" + uploadName);
      scanSongs();
    }
  }
}
void handleNetworks() {
  int n = WiFi.scanNetworks();
  String j = "[";
  for (int i = 0; i < n && i < 20; i++) { if (i) j += ","; j += jsonText(WiFi.SSID(i)); }
  WiFi.scanDelete();
  sendJson(j + "]");
}
void handleWifiSave() {
  settings.putString("ssid", server.arg("ssid"));
  settings.putString("pass", server.arg("pass"));
  sendJson("{\"ok\":true}");
  joinAfter = server.arg("ssid");
  joinAfterAt = millis() + 1500;
}
void setupServer() {
  server.enableCORS(true);                   // the page of one room talks to the other rooms
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", PAGE); });
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/rooms", HTTP_GET, handleRooms);
  server.on("/api/songs", HTTP_GET, handleSongs);
  server.on("/api/stations", HTTP_GET, handleStations);
  server.on("/api/command", HTTP_POST, handleCommand);
  server.on("/api/upload", HTTP_POST, []() { sendJson(uploadError == "" ? "{\"ok\":true}" : "{\"ok\":false,\"error\":" + jsonText(uploadError) + "}"); }, handleUploadData);
  server.on("/api/networks", HTTP_GET, handleNetworks);
  server.on("/api/wifi", HTTP_POST, handleWifiSave);
  server.onNotFound([]() {
    if (wifiState == WIFI_OWN_NETWORK) { server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/"); server.send(302, "text/plain", ""); }
    else server.send(404, "text/plain", "Not found");
  });
}

void checkBoot() {
  static uint32_t downAt = 0;
  static int stage = 0;
  bool down = digitalRead(0) == LOW;
  uint32_t now = millis();
  if (down && !downAt) { downAt = now; stage = 0; }
  if (down && stage == 0 && now - downAt > 2000) { stage = 1; if (!following) setSource((Source)((source + 1) % 3)); }
  if (down && stage == 1 && now - downAt > 6000) { stage = 2; settings.remove("ssid"); settings.remove("pass"); WiFi.disconnect(true); startOwnNetwork(); }
  if (!down && downAt) { if (stage == 0 && now - downAt > 30 && !following) { paused = false; skip = 1; } downAt = 0; }
}

void checkSerial() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { if (line.length() < 150) line += c; continue; }
    line.trim();
    if (line == "status") {
      Serial.printf("%s  room \"%s\"  source %s  \"%s\"  %s  vol %d  followers %d  following %s  error \"%s\"\n", APP_VERSION, roomName.c_str(), SOURCE_NAMES[source], nowTitle,
                    paused ? "paused" : "playing", volume, followerCount(), following ? leaderIp.toString().c_str() : "-", sourceError);
      Serial.printf("  sync: offset %lld us  rtt %d us  error %.1f samples  inserted %u dropped %u late %u gaps %u played %u silence %u waiting %d  rate %u\n",
                    (long long)clockOffset, (int)clockRtt, syncError, (unsigned)statInserted, (unsigned)statDropped, (unsigned)statLate, (unsigned)statGaps, (unsigned)statPlayed, (unsigned)statSilence, ringCount, (unsigned)audio.sampleRate());
      if (WiFi.status() == WL_CONNECTED) Serial.printf("  http://%s  http://%s.local\n", WiFi.localIP().toString().c_str(), hostName.c_str());
    }
    else if (line == "next") { paused = false; skip = 1; }
    else if (line == "prev") { paused = false; skip = -1; }
    else if (line == "p") paused = !paused;
    else if (line.startsWith("vol ")) setVolume(line.substring(4).toInt());
    else if (line == "music") setSource(SRC_MUSIC);
    else if (line == "radio") setSource(SRC_RADIO);
    else if (line == "line") setSource(SRC_LINE);
    else if (line.startsWith("station ")) { stationIndex = line.substring(8).toInt(); setSource(SRC_RADIO); }
    else if (line.startsWith("follow ")) { IPAddress ip; if (ip.fromString(line.substring(7))) follow(ip); }
    else if (line == "alone") follow(IPAddress());
    else if (line.startsWith("say ")) say(line.substring(4));
    else if (line == "wifi forget") { settings.remove("ssid"); settings.remove("pass"); Serial.println("Wi-Fi forgotten"); }
    else if (line.startsWith("wifi ")) {
      int space = line.indexOf(' ', 5);
      settings.putString("ssid", space < 0 ? line.substring(5) : line.substring(5, space));
      settings.putString("pass", space < 0 ? "" : line.substring(space + 1));
      startJoining();
    }
    else if (line != "") Serial.println("status  next  prev  p  vol N  music  radio  line  station N  follow ADDRESS  alone  wifi NAME PASSWORD  wifi forget");
    line = "";
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(0, INPUT_PULLUP);
  Serial.printf("\nStereo Streamer %s\n", APP_VERSION);
  ringLock = xSemaphoreCreateMutex();
  listLock = xSemaphoreCreateMutex();
  ring = (Frame *)ps_malloc(sizeof(Frame) * RING);
  followers = (Follower *)ps_malloc(sizeof(Follower) * MAX_FOLLOWERS);
  for (int i = 0; followers && i < MAX_FOLLOWERS; i++) new (&followers[i]) Follower();
  inBuffer = (uint8_t *)ps_malloc(IN_SIZE);
  settings.begin("streamer");
  roomId = (uint32_t)(ESP.getEfuseMac() >> 16) ^ (uint32_t)ESP.getEfuseMac();
  char host[24];
  snprintf(host, sizeof(host), "streamer-%04x", (uint16_t)roomId);
  hostName = host;
  roomName = settings.getString("name", String("Room ") + String((uint16_t)roomId, HEX));
  volume = settings.getInt("volume", 60);
  source = (Source)constrain(settings.getInt("source", SRC_MUSIC), 0, 2);
  stationIndex = settings.getInt("station", 0);
  followId = settings.getUInt("follow", 0);
  loadStations(settings.getString("stations", DEFAULT_STATIONS));
  if (!ring || !followers || !inBuffer) Serial.println("no PSRAM: set PSRAM to OPI PSRAM");
  if (!audio.begin(44100)) Serial.printf("codec: %s\n", audio.error());
  audio.setInput(LB_INPUT_LINE);
  audio.setVolume(volume);
  const LBAudioBoard &b = audio.board();
  SD_MMC.setPins(b.sdClk, b.sdCmd, b.sdD0);
  if (SD_MMC.begin("/sdcard", true)) { cardReady = true; loadFavorites(); scanSongs(); }
  Serial.printf("card: %s, %d songs\n", cardReady ? "ok" : "none", (int)songs.size());
  if (!cardReady && source == SRC_MUSIC) source = SRC_RADIO;
  WiFi.persistent(false);
  setupServer();
  xTaskCreatePinnedToCore(playerTask, "player", 16384, nullptr, 6, nullptr, 1);
  xTaskCreatePinnedToCore(sourceTask, "source", 12288, nullptr, 4, nullptr, 0);
  xTaskCreatePinnedToCore(followerTask, "follower", 8192, nullptr, 4, nullptr, 0);
  xTaskCreatePinnedToCore(netTask, "net", 6144, nullptr, 5, nullptr, 0);
  startJoining();
}

void loop() {
  checkWifi();
  checkBoot();
  checkSerial();
  delay(2);
}
