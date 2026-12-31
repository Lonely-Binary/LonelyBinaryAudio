/*
  Web recorder - for any of the three audio boards
  Record from a web page and download the sound as a WAV file. No card to pull out.

  1. Pick your board in the BOARD line and fill in your Wi-Fi name and password.
  2. Upload and open the Serial Monitor: it prints the address, e.g. http://192.168.1.50
     (http://lbaudio.local works too on most computers and phones).
  3. Open the address, choose the seconds, press Record. When the time is over the
     browser downloads recording.wav (44100 Hz, 16-bit stereo, up to 30 seconds).

  Board: ESP32S3 Dev Module, PSRAM: OPI PSRAM.
*/
#include <LonelyBinaryAudio.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>

const LBAudioBoard BOARD = LB_S3_STEREO;     // LB_S3_STEREO, LB_S3_HEADSET or LB_S3_VOICEKEY
const LBAudioInput INPUT_JACK = LB_INPUT_MIC;   // LB_INPUT_LINE on the Stereo board's LINE IN
const uint8_t INPUT_GAIN_DB = 12;
#ifndef WIFI_SSID
#define WIFI_SSID "your-wifi-name"
#define WIFI_PASSWORD "your-wifi-password"
#endif

const uint32_t SAMPLE_RATE = 44100;
const int MAX_SECONDS = 30;

LBAudio audio(BOARD);
WebServer server(80);
int16_t *recording;                          // lives in PSRAM: 30 s of stereo is 5.3 MB

const char PAGE[] PROGMEM = R"HTML(<!doctype html><meta name=viewport content="width=device-width,initial-scale=1">
<title>Lonely Binary Audio</title>
<style>body{font:18px system-ui;max-width:26em;margin:3em auto;padding:0 1em}
button,input{font:inherit;padding:.5em 1em}input{width:4em}#s{margin-top:1em;color:#117A80}</style>
<h2>Web recorder</h2>
<p>Record <input id=n type=number min=1 max=30 value=5> seconds
<button onclick="go()">Record</button></p><p id=s></p>
<script>
function go(){var n=document.getElementById('n').value,s=document.getElementById('s'),t=n;
 s.textContent='Recording... '+t;var i=setInterval(function(){t--;s.textContent=t>0?'Recording... '+t:'Downloading...';if(t<=0)clearInterval(i)},1000);
 fetch('/record?seconds='+n).then(function(r){return r.blob()}).then(function(b){
  var a=document.createElement('a');a.href=URL.createObjectURL(b);a.download='recording.wav';a.click();s.textContent='Saved recording.wav'})}
</script>)HTML";

void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
void put16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }

void handleRecord() {
  int seconds = constrain(server.arg("seconds").toInt(), 1, MAX_SECONDS);
  uint32_t frames = (uint32_t)seconds * SAMPLE_RATE;
  Serial.printf("recording %d s\n", seconds);
  audio.flushInput();
  for (uint32_t done = 0; done < frames;) done += audio.read(recording + 2 * done, min<uint32_t>(1024, frames - done));

  uint32_t bytes = frames * 4;
  uint8_t h[44];                             // the WAV header
  memcpy(h, "RIFF", 4);      put32(h + 4, 36 + bytes);
  memcpy(h + 8, "WAVEfmt ", 8); put32(h + 16, 16);
  put16(h + 20, 1);          put16(h + 22, 2);
  put32(h + 24, SAMPLE_RATE); put32(h + 28, SAMPLE_RATE * 4);
  put16(h + 32, 4);          put16(h + 34, 16);
  memcpy(h + 36, "data", 4); put32(h + 40, bytes);

  server.sendHeader("Content-Disposition", "attachment; filename=\"recording.wav\"");
  server.setContentLength(44 + bytes);
  server.send(200, "audio/wav", "");
  server.sendContent((const char *)h, 44);
  const char *p = (const char *)recording;
  for (uint32_t sent = 0; sent < bytes;) {   // in pieces: one huge send would stall the Wi-Fi
    uint32_t n = min<uint32_t>(8192, bytes - sent);
    server.sendContent(p + sent, n);
    sent += n;
  }
  Serial.println("sent");
}

void setup() {
  Serial.begin(115200);
  recording = (int16_t *)ps_malloc((size_t)MAX_SECONDS * SAMPLE_RATE * 4);
  if (!audio.begin(SAMPLE_RATE) || !recording) {
    Serial.println(recording ? audio.error() : "No PSRAM: set PSRAM to OPI PSRAM.");
    while (true) delay(1000);
  }
  audio.setInput(INPUT_JACK);
  audio.setInputGain(INPUT_GAIN_DB);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  MDNS.begin("lbaudio");
  server.on("/", []() { server.send_P(200, "text/html", PAGE); });
  server.on("/record", handleRecord);
  server.begin();
  Serial.printf("\nOpen http://%s  or  http://lbaudio.local\n", WiFi.localIP().toString().c_str());
}

void loop() {
  server.handleClient();
  delay(2);
}
