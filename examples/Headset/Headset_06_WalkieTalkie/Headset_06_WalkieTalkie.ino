/*
  Headset Audio board - 06 Walkie-talkie
  Two (or more) boards talk to each other directly over the ESP32 radio (ESP-NOW):
  no Wi-Fi router, no pairing. Flash the same sketch to every board.

    hold CENTER on the remote, or BOOT on the ESP32-S3:  talk
    let go:                                              listen

  Everyone on the same CHANNEL hears everyone else. Range indoors is about 20 to 50 m.
  The voice is sent as 8000 Hz, 16-bit mono, 15 ms per packet.
  Board: ESP32S3 Dev Module.
*/
#include <LonelyBinaryAudio.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

const uint8_t CHANNEL = 1;                   // 1..13, the same on every board
const int BOOT_BUTTON = 0;
const int PACKET_SAMPLES = 120;              // 15 ms at 8000 Hz, 240 bytes: fits one ESP-NOW packet

LBAudio audio(LB_S3_HEADSET);                // the codec runs at 16000 Hz; we send every second sample
const uint8_t EVERYONE[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// Packets arrive on the Wi-Fi task and wait here until loop() plays them.
QueueHandle_t received;
struct Packet { int16_t samples[PACKET_SAMPLES]; };

void onReceive(const esp_now_recv_info_t *, const uint8_t *data, int len) {
  if (len != sizeof(Packet)) return;
  xQueueSend(received, data, 0);             // queue full: drop the packet rather than wait
}

// Reading the remote takes a few milliseconds, so while talking it is checked 5 times a second.
bool talkHeld() {
  static bool remoteHeld = false;
  static uint32_t checkedAt = 0;
  if (digitalRead(BOOT_BUTTON) == LOW) return true;
  if (!remoteHeld || millis() - checkedAt > 200) {
    remoteHeld = audio.button() == LB_BUTTON_CENTER;
    checkedAt = millis();
  }
  return remoteHeld;
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  if (!audio.begin(16000)) {
    Serial.println(audio.error());
    while (true) delay(1000);
  }
  audio.setInputGain(18);
  audio.setVolume(60);
  // audio.setButtonLevels(930, 480, 760);     // the three limits from Headset_03_Buttons

  received = xQueueCreate(16, sizeof(Packet));
  WiFi.mode(WIFI_STA);
  esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW did not start");
    while (true) delay(1000);
  }
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, EVERYONE, 6);
  peer.channel = CHANNEL;
  esp_now_add_peer(&peer);
  esp_now_register_recv_cb(onReceive);
  Serial.println("Hold CENTER or BOOT to talk.");
}

void loop() {
  static int16_t stereo[2 * 2 * PACKET_SAMPLES];
  static Packet p;
  static bool wasTalking = false;

  bool talking = talkHeld();
  if (talking != wasTalking) {
    Serial.println(talking ? "talking" : "listening");
    if (talking) audio.flushInput();
    xQueueReset(received);
    wasTalking = talking;
  }

  if (talking) {
    // 15 ms of microphone at 16000 Hz is 240 frames; send the average of each pair.
    size_t n = audio.read(stereo, 2 * PACKET_SAMPLES);
    for (size_t i = 0; i + 1 < n; i += 2) p.samples[i / 2] = (stereo[2 * i] + stereo[2 * i + 2]) / 2;
    esp_now_send(EVERYONE, (const uint8_t *)&p, sizeof(p));
  } else if (xQueueReceive(received, &p, pdMS_TO_TICKS(20))) {
    for (int i = 0; i < PACKET_SAMPLES; i++) {       // back to 16000 Hz stereo: each sample 2 times
      stereo[4 * i] = stereo[4 * i + 1] = stereo[4 * i + 2] = stereo[4 * i + 3] = p.samples[i];
    }
    audio.write(stereo, 2 * PACKET_SAMPLES);
  }
}
