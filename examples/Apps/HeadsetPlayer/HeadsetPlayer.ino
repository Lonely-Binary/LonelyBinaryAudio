// HeadsetPlayer - a pocket music player for the Headset Audio board, managed from a web page.
/*
  Put .mp3 or .wav files in the top folder of a microSD card (FAT32) and switch on:
  a random song starts. Songs you marked as favorites come up three times as often.

  Headset remote
    CENTER  click         play / pause
    CENTER  double click  next song
    CENTER  triple click  previous song
    CENTER  hold 1 s      mark this song as a favorite (hold again to remove the mark)
    +  /  -               volume (hold to keep changing)

  BOOT button on the ESP32-S3
    click                 next song
    hold 3 s              Wi-Fi on / off

  Wi-Fi is off until you hold BOOT. The first time, the player opens its own network
  "Headset-Player-xxxx": join it with a phone and the setup page opens. Type your home Wi-Fi
  there once. From then on, holding BOOT joins your Wi-Fi and the player says its address in
  the earphones ("Connected. Address 1 9 2 dot ..."). Open that address, or http://headset.local,
  to upload and delete songs, mark favorites and control the player. Wi-Fi switches itself off
  after 10 minutes without a visitor.

  Needs one more library: "ESP8266Audio" by Earle F. Philhower (Library Manager).
  Board: ESP32S3 Dev Module, PSRAM: OPI PSRAM, Flash Size: 16MB, Partition Scheme: Huge APP.
*/
#include <LonelyBinaryAudio.h>
#include <LB_PlayerOutput.h>
#include <SD_MMC.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <AudioFileSourceFS.h>
#include <AudioFileSourceID3.h>
#include <AudioGeneratorMP3.h>
#include <AudioGeneratorWAV.h>
#include <vector>
#include <algorithm>
#include "voice.h"
#include "page.h"

#define APP_VERSION "1.0.1"
#ifndef PLAYER_BOARD
#define PLAYER_BOARD LB_S3_HEADSET
#endif

const int BOOT_BUTTON = 0;
const int FAVORITE_WEIGHT = 3;               // a favorite is this many times as likely
const uint32_t WIFI_IDLE_OFF_MS = 10 * 60 * 1000;
const uint32_t WIFI_JOIN_MS = 15000;
const char *HOST_NAME = "headset";           // http://headset.local
const char *FAVORITES_FILE = "/favorites.txt";

// ---------- shared between the two tasks ----------
// The sound runs in its own task so that a web upload or a button never makes it stutter.
// Everything that touches the decoder or the codec is done there; the rest of the program
// sends it commands through a queue.
struct Song { String name; uint32_t size; };
enum CmdType : uint8_t { CMD_TOGGLE, CMD_PLAY, CMD_PAUSE, CMD_NEXT, CMD_PREV, CMD_VOLUME,
                         CMD_PLAY_NAME, CMD_SAY, CMD_STOP };
struct Cmd { CmdType type; int value; char text[200]; };

LBAudio audio(PLAYER_BOARD);
LBAudioPlayerOutput out(audio);
Preferences settings;
QueueHandle_t commands;
SemaphoreHandle_t listLock;                  // guards songs, favorites and nowPlaying

std::vector<Song> songs;                     // every song on the card, sorted by name
std::vector<String> favorites;
char nowPlaying[200] = "";
volatile bool playing = false;
volatile int volume = 50;
volatile uint32_t listVersion = 1;           // goes up when songs or favorites change
volatile bool bagStale = true;
volatile bool onHold = false;                // silent while a file is copied to the card
bool cardReady = false;

void sendCommand(CmdType type, int value, const char *text) {
  Cmd c;
  c.type = type;
  c.value = value;
  strlcpy(c.text, text, sizeof(c.text));
  xQueueSend(commands, &c, pdMS_TO_TICKS(300));
}
void sendCommand(CmdType type) { sendCommand(type, 0, ""); }
void say(const String &what) { sendCommand(CMD_SAY, 0, what.c_str()); }

String currentSong() {
  xSemaphoreTake(listLock, portMAX_DELAY);
  String s = nowPlaying;
  xSemaphoreGive(listLock);
  return s;
}

// ---------- song list and favorites (card) ----------
bool isMusicFile(const String &name) {
  String lower = name;
  lower.toLowerCase();
  return !name.startsWith(".") && (lower.endsWith(".mp3") || lower.endsWith(".wav"));
}

// A name that came from the web page: one file in the top folder, nothing else.
bool safeName(const String &name) {
  return name.length() > 4 && name.length() < 190 && name.indexOf('/') < 0 && name.indexOf('\\') < 0 && isMusicFile(name);
}

bool isFavoriteLocked(const String &name) {
  for (const String &f : favorites) if (f == name) return true;
  return false;
}

void scanSongs() {
  std::vector<Song> found;
  File root = SD_MMC.open("/");
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    String name = f.name();
    if (!f.isDirectory() && isMusicFile(name)) found.push_back({name, (uint32_t)f.size()});
  }
  std::sort(found.begin(), found.end(), [](const Song &a, const Song &b) {
    String x = a.name, y = b.name;
    x.toLowerCase(); y.toLowerCase();
    return x < y;
  });
  xSemaphoreTake(listLock, portMAX_DELAY);
  songs.swap(found);
  xSemaphoreGive(listLock);
  listVersion = listVersion + 1;
  bagStale = true;
  Serial.printf("%u songs on the card\n", (unsigned)songs.size());
}

void loadFavorites() {
  File f = SD_MMC.open(FAVORITES_FILE);
  xSemaphoreTake(listLock, portMAX_DELAY);
  favorites.clear();
  while (f && f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line != "") favorites.push_back(line);
  }
  xSemaphoreGive(listLock);
}

// Favorites live in a plain text file on the card, one file name per line,
// so they stay with the songs when the program is replaced.
void setFavorite(const String &name, bool on) {
  xSemaphoreTake(listLock, portMAX_DELAY);
  favorites.erase(std::remove(favorites.begin(), favorites.end(), name), favorites.end());
  if (on) favorites.push_back(name);
  std::vector<String> copy = favorites;
  xSemaphoreGive(listLock);
  File f = SD_MMC.open(FAVORITES_FILE, FILE_WRITE);
  for (const String &s : copy) f.println(s);
  f.close();
  listVersion = listVersion + 1;
  bagStale = true;
}

bool isFavorite(const String &name) {
  xSemaphoreTake(listLock, portMAX_DELAY);
  bool yes = isFavoriteLocked(name);
  xSemaphoreGive(listLock);
  return yes;
}

// ---------- the sound task ----------
AudioGenerator *decoder = nullptr;
AudioFileSourceFS *songFile = nullptr;
AudioFileSourceID3 *id3 = nullptr;
std::vector<String> bag;                     // this round's songs, shuffled; favorites are in it 3 times
std::vector<String> history;                 // what was played, for "previous"
int historyAt = -1;

void setNowPlaying(const char *name) {
  xSemaphoreTake(listLock, portMAX_DELAY);
  strlcpy(nowPlaying, name, sizeof(nowPlaying));
  xSemaphoreGive(listLock);
}

void stopSong() {
  if (decoder) { if (decoder->isRunning()) decoder->stop(); delete decoder; decoder = nullptr; }
  if (id3) { delete id3; id3 = nullptr; }
  if (songFile) { delete songFile; songFile = nullptr; }
  setNowPlaying("");
}

bool startSong(const String &name) {
  stopSong();
  String path = "/" + name;
  if (!SD_MMC.exists(path)) return false;
  String lower = name;
  lower.toLowerCase();
  songFile = new AudioFileSourceFS(SD_MMC, path.c_str());
  bool ok;
  if (lower.endsWith(".wav")) {
    decoder = new AudioGeneratorWAV();
    ok = decoder->begin(songFile, &out);
  } else {
    id3 = new AudioFileSourceID3(songFile);
    decoder = new AudioGeneratorMP3();
    ok = decoder->begin(id3, &out);
  }
  if (!ok) {
    Serial.printf("cannot play %s\n", name.c_str());
    stopSong();
    return false;
  }
  setNowPlaying(name.c_str());
  Serial.printf("playing %s\n", name.c_str());
  return true;
}

// A new round: every song once, favorites three times, in random order.
void fillBag() {
  bag.clear();
  xSemaphoreTake(listLock, portMAX_DELAY);
  for (const Song &s : songs) {
    int copies = isFavoriteLocked(s.name) ? FAVORITE_WEIGHT : 1;
    for (int i = 0; i < copies; i++) bag.push_back(s.name);
  }
  xSemaphoreGive(listLock);
  for (int i = (int)bag.size() - 1; i > 0; i--) std::swap(bag[i], bag[esp_random() % (i + 1)]);
  bagStale = false;
}

String drawSong() {
  if (bagStale || bag.empty()) fillBag();
  if (bag.empty()) return "";
  String last = historyAt >= 0 ? history[historyAt] : String("");
  // Not the same song twice in a row. If only that song is left in the bag, start a new round.
  for (int round = 0; round < 2 && bag.back() == last; round++) {
    for (int i = (int)bag.size() - 2; i >= 0; i--) {
      if (bag[i] != last) { std::swap(bag[i], bag.back()); break; }
    }
    if (bag.back() == last && round == 0) fillBag();
  }
  String s = bag.back();
  bag.pop_back();
  return s;
}

void playNext() {
  for (int tries = 0; tries < 8; tries++) {  // a broken or deleted file is skipped
    String s;
    if (historyAt + 1 < (int)history.size()) {
      s = history[++historyAt];
    } else {
      s = drawSong();
      if (s == "") break;
      history.push_back(s);
      if (history.size() > 50) history.erase(history.begin());
      historyAt = history.size() - 1;
    }
    if (startSong(s)) return;
  }
  stopSong();
  playing = false;
  Serial.println("nothing to play");
}

void playPrevious() {
  while (historyAt > 0) {
    if (startSong(history[--historyAt])) return;
  }
  if (historyAt >= 0 && startSong(history[historyAt])) return;
  playNext();
}

inline int16_t muLaw(uint8_t u) {
  u = ~u;
  int t = ((u & 0x0F) << 3) + 0x84;
  t <<= (u & 0x70) >> 4;
  return (u & 0x80) ? (0x84 - t) : (t - 0x84);
}

// Says a line such as "c 192.168.1.50": each character is one recorded word (see voice.h),
// a space is a short pause, 'b' is a beep. The music waits meanwhile. Any button or web
// command cuts the speech short.
void speak(const char *text) {
  static int16_t frames[2 * 256];
  out.flush();
  float step = (float)VOICE_RATE / audio.sampleRate();
  Cmd waiting;
  for (const char *p = text; *p; p++) {
    if (xQueuePeek(commands, &waiting, 0) == pdTRUE && waiting.type != CMD_SAY) break;
    if (*p == ' ') { audio.silence(180); continue; }
    if (*p == 'b') { audio.tone(1000, 80); continue; }
    for (int i = 0; i < VOICE_COUNT; i++) {
      if (VOICE[i].id != *p) continue;
      float at = 0;
      while (at < VOICE[i].length - 1) {
        int n = 0;
        for (; n < 256 && at < VOICE[i].length - 1; n++, at += step) {
          int k = (int)at;
          float f = at - k;
          int16_t v = (int16_t)(muLaw(pgm_read_byte(VOICE[i].data + k)) * (1 - f) + muLaw(pgm_read_byte(VOICE[i].data + k + 1)) * f);
          frames[2 * n] = frames[2 * n + 1] = v;
        }
        audio.write(frames, n);
      }
      audio.silence(*p == '.' ? 200 : 60);
      break;
    }
  }
  audio.silence(150);
}

void runCommand(const Cmd &c) {
  switch (c.type) {
    case CMD_TOGGLE: playing = !playing; break;
    case CMD_PLAY:   playing = true; break;
    case CMD_PAUSE:  playing = false; break;
    case CMD_NEXT:   playing = true; playNext(); break;
    case CMD_PREV:   playing = true; playPrevious(); break;
    case CMD_VOLUME:
      volume = constrain(c.value, 0, 100);
      audio.setVolume(volume);
      break;
    case CMD_PLAY_NAME:
      history.resize(historyAt + 1);         // forget the "next" songs that were queued by going back
      history.push_back(c.text);
      historyAt = history.size() - 1;
      playing = startSong(c.text);
      break;
    case CMD_SAY:     speak(c.text); break;
    case CMD_STOP:    stopSong(); playing = false; break;
  }
}

void soundTask(void *) {
  Cmd c;
  while (true) {
    while (xQueueReceive(commands, &c, 0) == pdTRUE) runCommand(c);
    if (playing && !onHold) {
      if (!decoder) playNext();
      else if (!decoder->isRunning() || !decoder->loop()) playNext();   // the song is over
    } else {
      audio.silence(10);
    }
  }
}

// ---------- buttons ----------
bool volumeDirty = false;
uint32_t volumeChangedAt = 0;

void changeVolume(int by) {
  sendCommand(CMD_VOLUME, constrain(volume + by, 0, 100), "");
  volumeDirty = true;
  volumeChangedAt = millis();
}

void toggleFavorite() {
  String s = currentSong();
  if (s == "") return;
  bool on = !isFavorite(s);
  setFavorite(s, on);
  say(on ? "bf" : "br");
  Serial.printf("%s: %s\n", s.c_str(), on ? "favorite" : "not a favorite");
}

// The remote has three buttons on one wire. CENTER is counted: 1, 2 or 3 clicks, or a hold.
void checkRemote() {
  static LBButton down = LB_BUTTON_NONE;
  static uint32_t downAt = 0, upAt = 0, repeatAt = 0;
  static int clicks = 0, releasedReads = 0;
  static bool holdDone = false;
  uint32_t now = millis();
  LBButton b = audio.button();

  if (b != LB_BUTTON_NONE) {
    releasedReads = 0;
    if (down == LB_BUTTON_NONE) {            // just pressed
      down = b;
      downAt = now;
      holdDone = false;
      if (b == LB_BUTTON_PLUS) changeVolume(+5);
      if (b == LB_BUTTON_MINUS) changeVolume(-5);
      repeatAt = now + 500;
    } else if (down != LB_BUTTON_CENTER && now > repeatAt) {
      changeVolume(down == LB_BUTTON_PLUS ? +5 : -5);
      repeatAt = now + 150;
    } else if (down == LB_BUTTON_CENTER && !holdDone && now - downAt > 1000) {
      holdDone = true;
      clicks = 0;
      toggleFavorite();
    }
  } else if (down != LB_BUTTON_NONE && ++releasedReads >= 2) {   // released (two readings agree)
    if (down == LB_BUTTON_CENTER && !holdDone) { clicks++; upAt = now; }
    down = LB_BUTTON_NONE;
  }

  if (clicks > 0 && down == LB_BUTTON_NONE && now - upAt > 350) {   // no further click came
    sendCommand(clicks == 1 ? CMD_TOGGLE : clicks == 2 ? CMD_NEXT : CMD_PREV);
    clicks = 0;
  }
}

void wifiToggle();

void checkBoot() {
  static bool was = false, holdDone = false;
  static uint32_t downAt = 0;
  bool pressed = digitalRead(BOOT_BUTTON) == LOW;
  uint32_t now = millis();
  if (pressed && !was) { downAt = now; holdDone = false; }
  if (pressed && !holdDone && now - downAt > 3000) { holdDone = true; wifiToggle(); }
  if (!pressed && was && !holdDone && now - downAt > 30) sendCommand(CMD_NEXT);
  was = pressed;
}

// ---------- Wi-Fi and the web page ----------
enum WifiState { WIFI_IS_OFF, WIFI_JOINING, WIFI_JOINED, WIFI_OWN_NETWORK };
WifiState wifiState = WIFI_IS_OFF;
WebServer server(80);
DNSServer dns;
uint32_t wifiSince = 0, lastVisit = 0;
String joinAfter = "";                       // set by the setup page: join this network next
uint32_t joinAfterAt = 0;

String jsonText(const String &s) {
  String o = "\"";
  for (size_t i = 0; i < s.length(); i++) {
    char ch = s[i];
    if (ch == '"' || ch == '\\') { o += '\\'; o += ch; }
    else if ((uint8_t)ch < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", ch); o += b; }
    else o += ch;
  }
  return o + "\"";
}

void startOwnNetwork() {
  char name[32];
  snprintf(name, sizeof(name), "Headset-Player-%04X", (uint16_t)(ESP.getEfuseMac() >> 32));
  WiFi.mode(WIFI_AP_STA);                    // AP for the phone, STA only to list networks
  WiFi.softAP(name);
  dns.start(53, "*", WiFi.softAPIP());       // every address leads to the setup page
  server.begin();
  wifiState = WIFI_OWN_NETWORK;
  lastVisit = millis();
  say("s");
  Serial.printf("own network \"%s\", page at http://%s\n", name, WiFi.softAPIP().toString().c_str());
}

void startJoining() {
  String ssid = settings.getString("ssid", ""), pass = settings.getString("pass", "");
  if (ssid == "") { startOwnNetwork(); return; }
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOST_NAME);
  WiFi.begin(ssid.c_str(), pass.c_str());
  wifiState = WIFI_JOINING;
  wifiSince = millis();
  Serial.printf("joining \"%s\"\n", ssid.c_str());
}

void wifiOff() {
  server.stop();
  dns.stop();
  MDNS.end();
  WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiState = WIFI_IS_OFF;
  say("o");
  Serial.println("Wi-Fi off");
}

void wifiToggle() {
  if (wifiState != WIFI_IS_OFF) { wifiOff(); return; }
  say("bw");
  startJoining();
}

void checkWifi() {
  uint32_t now = millis();
  if (wifiState == WIFI_JOINING) {
    if (WiFi.status() == WL_CONNECTED) {
      WiFi.setSleep(false);                  // faster uploads
      MDNS.begin(HOST_NAME);
      MDNS.addService("http", "tcp", 80);
      server.begin();
      wifiState = WIFI_JOINED;
      lastVisit = now;
      String ip = WiFi.localIP().toString();
      say("c " + ip);
      Serial.printf("connected: http://%s  or  http://%s.local\n", ip.c_str(), HOST_NAME);
    } else if (now - wifiSince > WIFI_JOIN_MS) {
      Serial.println("could not join");
      say("x");
      WiFi.disconnect(true);
      startOwnNetwork();                     // so that the Wi-Fi name or password can be corrected
    }
  }
  if (wifiState == WIFI_JOINED || wifiState == WIFI_OWN_NETWORK) {
    if (wifiState == WIFI_OWN_NETWORK) dns.processNextRequest();
    server.handleClient();
    if (joinAfter != "" && millis() > joinAfterAt) { joinAfter = ""; server.stop(); startJoining(); }
    else if (millis() - lastVisit > WIFI_IDLE_OFF_MS) wifiOff();   // millis() again: a visit just now moved lastVisit
  }
}

void sendJson(const String &json) {
  lastVisit = millis();
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

void handleState() {
  String s = currentSong();
  String j = "{\"version\":\"" APP_VERSION "\"";
  j += ",\"song\":" + jsonText(s);
  j += ",\"playing\":" + String(playing ? "true" : "false");
  j += ",\"volume\":" + String(volume);
  j += ",\"favorite\":" + String(s != "" && isFavorite(s) ? "true" : "false");
  j += ",\"list\":" + String(listVersion);
  j += ",\"card\":" + String(cardReady ? "true" : "false");
  j += ",\"own\":" + String(wifiState == WIFI_OWN_NETWORK ? "true" : "false");
  j += ",\"ssid\":" + jsonText(settings.getString("ssid", ""));
  j += ",\"ip\":" + jsonText(wifiState == WIFI_JOINED ? WiFi.localIP().toString() : WiFi.softAPIP().toString());
  j += ",\"remote\":" + String(audio.readKeyAdc());
  j += ",\"levels\":[" + String(settings.getInt("r", 930)) + "," + String(settings.getInt("c", 480)) + "," + String(settings.getInt("p", 760)) + "]}";
  sendJson(j);
}

void handleSongs() {
  xSemaphoreTake(listLock, portMAX_DELAY);
  std::vector<Song> copy = songs;
  std::vector<String> favs = favorites;
  xSemaphoreGive(listLock);
  lastVisit = millis();
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", "");
  String chunk = "[";
  for (size_t i = 0; i < copy.size(); i++) {
    bool fav = std::find(favs.begin(), favs.end(), copy[i].name) != favs.end();
    if (i) chunk += ",";
    chunk += "{\"n\":" + jsonText(copy[i].name) + ",\"s\":" + String(copy[i].size) + ",\"f\":" + (fav ? "1" : "0") + "}";
    if (chunk.length() > 1200) { server.sendContent(chunk); chunk = ""; }
  }
  chunk += "]";
  server.sendContent(chunk);
  server.sendContent("");
}

// Stops the song if it is the one named, and waits until its file is closed.
void releaseFile(const String &name) {
  if (currentSong() != name) return;
  sendCommand(CMD_STOP);
  for (int i = 0; i < 100 && currentSong() == name; i++) delay(10);
}

void handleCommand() {
  String c = server.arg("c"), name = server.arg("name");
  bool ok = true;
  if (c == "toggle") sendCommand(CMD_TOGGLE);
  else if (c == "next") sendCommand(CMD_NEXT);
  else if (c == "prev") sendCommand(CMD_PREV);
  else if (c == "volume") { sendCommand(CMD_VOLUME, server.arg("v").toInt(), ""); volumeDirty = true; volumeChangedAt = millis(); }
  else if (c == "play" && safeName(name)) sendCommand(CMD_PLAY_NAME, 0, name.c_str());
  else if (c == "favorite" && safeName(name)) setFavorite(name, server.arg("on") == "1");
  else if (c == "delete" && safeName(name)) {
    bool wasCurrent = currentSong() == name;
    releaseFile(name);
    ok = SD_MMC.remove("/" + name);
    setFavorite(name, false);
    scanSongs();
    if (wasCurrent) sendCommand(CMD_NEXT);
  } else ok = false;
  sendJson(ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

// Uploads arrive in small pieces; they are gathered into 32 kB blocks for the card.
File uploadFile;
String uploadName, uploadError;
uint8_t *uploadBlock = nullptr;
size_t uploadFill = 0;
const size_t UPLOAD_BLOCK = 32768;

void handleUploadData() {
  HTTPUpload &up = server.upload();
  lastVisit = millis();
  if (up.status == UPLOAD_FILE_START) {
    uploadError = "";
    uploadFill = 0;
    uploadName = up.filename;
    int slash = max(uploadName.lastIndexOf('/'), uploadName.lastIndexOf('\\'));
    if (slash >= 0) uploadName = uploadName.substring(slash + 1);
    if (!uploadBlock) uploadBlock = (uint8_t *)ps_malloc(UPLOAD_BLOCK);
    if (!cardReady) uploadError = "No card";
    else if (!safeName(uploadName)) uploadError = "Only .mp3 and .wav files";
    else if (!uploadBlock) uploadError = "Out of memory";
    else {
      releaseFile(uploadName);               // replacing the song that is playing
      onHold = true;                         // quiet while the card is busy
      uploadFile = SD_MMC.open("/" + uploadName, FILE_WRITE);
      if (!uploadFile) uploadError = "Cannot write to the card";
    }
    Serial.printf("upload %s %s\n", uploadName.c_str(), uploadError.c_str());
  } else if (up.status == UPLOAD_FILE_WRITE && uploadFile) {
    size_t done = 0;
    while (done < up.currentSize) {
      size_t n = min(UPLOAD_BLOCK - uploadFill, up.currentSize - done);
      memcpy(uploadBlock + uploadFill, up.buf + done, n);
      uploadFill += n;
      done += n;
      if (uploadFill == UPLOAD_BLOCK) {
        if (uploadFile.write(uploadBlock, uploadFill) != uploadFill) uploadError = "The card is full";
        uploadFill = 0;
      }
    }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    if (uploadFile) {
      if (uploadFill && uploadFile.write(uploadBlock, uploadFill) != uploadFill) uploadError = "The card is full";
      uploadFile.close();
      if (up.status == UPLOAD_FILE_ABORTED) uploadError = "Upload stopped";
      if (uploadError != "") SD_MMC.remove("/" + uploadName);
      scanSongs();
    }
    onHold = false;
    if (!playing && currentSong() == "" && uploadError == "") sendCommand(CMD_PLAY);   // the first songs on an empty card
  }
}

void handleUploadDone() {
  sendJson(uploadError == "" ? "{\"ok\":true}" : "{\"ok\":false,\"error\":" + jsonText(uploadError) + "}");
}

void handleFree() {                          // slow on a big card the first time, so it is asked for separately
  uint64_t freeBytes = cardReady ? SD_MMC.totalBytes() - SD_MMC.usedBytes() : 0;
  sendJson("{\"free\":" + String((uint32_t)(freeBytes / 1048576)) + "}");
}

void handleNetworks() {
  int n = WiFi.scanNetworks();
  String j = "[";
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid == "" || j.indexOf(jsonText(ssid)) >= 0) continue;
    if (j.length() > 1) j += ",";
    j += jsonText(ssid);
  }
  WiFi.scanDelete();
  sendJson(j + "]");
}

void handleWifiSave() {
  String ssid = server.arg("ssid");
  settings.putString("ssid", ssid);
  settings.putString("pass", server.arg("pass"));
  sendJson("{\"ok\":true}");
  if (ssid != "") { joinAfter = ssid; joinAfterAt = millis() + 1500; }   // answer first, then switch
}

void handleRemoteSave() {
  int r = server.arg("r").toInt(), c = server.arg("c").toInt(), p = server.arg("p").toInt();
  bool ok = c > 0 && c < p && p < r && r < 4096;
  if (ok) {
    settings.putInt("r", r); settings.putInt("c", c); settings.putInt("p", p);
    audio.setButtonLevels(r, c, p);
  }
  sendJson(ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

void setupServer() {
  server.on("/", []() { lastVisit = millis(); server.send_P(200, "text/html", PAGE); });
  server.on("/api/state", handleState);
  server.on("/api/songs", handleSongs);
  server.on("/api/command", HTTP_POST, handleCommand);
  server.on("/api/upload", HTTP_POST, handleUploadDone, handleUploadData);
  server.on("/api/free", handleFree);
  server.on("/api/networks", handleNetworks);
  server.on("/api/wifi", HTTP_POST, handleWifiSave);
  server.on("/api/remote", HTTP_POST, handleRemoteSave);
  server.onNotFound([]() {                   // a phone that joins the player's own network lands on the page
    if (wifiState == WIFI_OWN_NETWORK) {
      server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
      server.send(302, "text/plain", "");
    } else server.send(404, "text/plain", "Not found");
  });
}

// ---------- card ----------
bool mountCard() {
  const LBAudioBoard &b = audio.board();
  SD_MMC.setPins(b.sdClk, b.sdCmd, b.sdD0);
  if (!SD_MMC.begin("/sdcard", true)) return false;
  cardReady = true;
  loadFavorites();
  scanSongs();
  return true;
}

// ---------- Serial Monitor commands (115200), handy for testing ----------
//   next   prev   p (pause/play)   vol 60   status   wifi on   wifi off   wifi NAME PASSWORD   wifi forget
//   say c 192.168.1.50   (speaks the prompts: see speak())
void checkSerial() {
  static String line;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch != '\n' && ch != '\r') { if (line.length() < 150) line += ch; continue; }
    line.trim();
    if (line == "next") sendCommand(CMD_NEXT);
    else if (line == "prev") sendCommand(CMD_PREV);
    else if (line == "p") sendCommand(CMD_TOGGLE);
    else if (line.startsWith("vol ")) sendCommand(CMD_VOLUME, line.substring(4).toInt(), "");
    else if (line == "status") Serial.printf("%s %s, volume %d, %u songs, wifi state %d\n", playing ? "playing" : "paused",
                                             currentSong().c_str(), volume, (unsigned)songs.size(), wifiState);
    else if (line.startsWith("say ")) say(line.substring(4));
    else if (line == "wifi off") { if (wifiState != WIFI_IS_OFF) wifiOff(); }
    else if (line == "wifi on") { if (wifiState == WIFI_IS_OFF) wifiToggle(); }
    else if (line == "wifi forget") { settings.remove("ssid"); settings.remove("pass"); Serial.println("Wi-Fi forgotten"); }
    else if (line.startsWith("wifi ")) {
      String rest = line.substring(5);
      int space = rest.indexOf(' ');
      settings.putString("ssid", space < 0 ? rest : rest.substring(0, space));
      settings.putString("pass", space < 0 ? "" : rest.substring(space + 1));
      Serial.println("Wi-Fi saved");
      if (wifiState != WIFI_IS_OFF) wifiOff();
      wifiToggle();
    }
    line = "";
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("\nHeadset Player " APP_VERSION);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  settings.begin("player");
  volume = settings.getInt("volume", 50);
  commands = xQueueCreate(16, sizeof(Cmd));
  listLock = xSemaphoreCreateMutex();
  WiFi.persistent(false);                    // the Wi-Fi name and password are kept in our own settings
  WiFi.mode(WIFI_OFF);

  if (!audio.begin(44100)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setVolume(volume);
  audio.setButtonLevels(settings.getInt("r", 930), settings.getInt("c", 480), settings.getInt("p", 760));
  setupServer();
  xTaskCreatePinnedToCore(soundTask, "sound", 12288, nullptr, 5, nullptr, 1);

  if (!mountCard()) { Serial.println("no card"); say("d"); }
  else if (songs.empty()) say("n");
  else sendCommand(CMD_PLAY);
}

void loop() {
  static uint32_t cardCheckedAt = 0;
  checkRemote();
  checkBoot();
  checkWifi();
  checkSerial();

  if (volumeDirty && millis() - volumeChangedAt > 2000) {    // remember the volume, but not on every step
    settings.putInt("volume", volume);
    volumeDirty = false;
  }
  if (!cardReady && millis() - cardCheckedAt > 3000) {       // a card put in later
    cardCheckedAt = millis();
    if (mountCard() && !songs.empty()) sendCommand(CMD_PLAY);
  }
  delay(wifiState == WIFI_IS_OFF ? 15 : 2);
}
