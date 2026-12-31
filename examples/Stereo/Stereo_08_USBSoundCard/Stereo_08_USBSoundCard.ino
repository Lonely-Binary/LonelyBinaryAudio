/*
  Stereo Audio board - 08 USB sound card
  The computer sees the board as a sound card, with no driver to install:
    sound output  -> LINE OUT
    sound input   <- LINE IN (or MIC IN, see INPUT_JACK)
  48000 Hz, 16-bit stereo, both ways.

  Board: ESP32S3 Dev Module, USB Mode: USB-OTG (TinyUSB), USB CDC On Boot: Disabled.
  Plug the cable into the port marked USB (not UART) and pick "TinyUSB UAC1" as
  the sound device on the computer (the ESP32 core fixes this name). To upload again later: hold BOOT, tap RESET.
*/
#include <LonelyBinaryAudio.h>
#include <USB.h>
#include <USBAudioCard.h>

const LBAudioInput INPUT_JACK = LB_INPUT_LINE;   // or LB_INPUT_MIC

LBAudio audio(LB_S3_STEREO);
USBAudioCard usbAudio(48000, UAC_BPS_16, UAC_SPK_STEREO, UAC_MIC_STEREO);
int16_t buffer[2 * 48];                          // 1 ms of sound

// Sound from the computer arrives here in small pieces.
void onSound(void *data, uint16_t bytes) {
  usbAudio.applyVolume(data, bytes);             // the volume slider of the computer
  audio.write((const int16_t *)data, bytes / 4);
}

void setup() {
  if (!audio.begin(48000)) while (true) delay(1000);
  audio.setInput(INPUT_JACK);
  audio.setInputGain(INPUT_JACK == LB_INPUT_MIC ? 12 : 0);
  audio.setVolume(90);

  USB.productName("Lonely Binary Audio");
  USB.manufacturerName("Lonely Binary");
  usbAudio.onData(onSound);
  usbAudio.begin();
  USB.begin();
}

void loop() {
  size_t frames = audio.read(buffer, 48);        // 1 ms from the codec...
  if (frames) usbAudio.write(buffer, frames * 4);   // ...goes to the computer
}
