# Lonely Binary Audio boards - guide for coding assistants

Three audio boards that plug straight onto the Lonely Binary ESP32-S3 dev board (N16R8: 16 MB flash,
8 MB octal PSRAM). All three use an ES8388 codec at I2C address 0x10, as an I2S slave, 16-bit,
MCLK = 256 x sample rate. The pins are fixed by the board; never ask the user to wire anything.

## Boards and pins (GPIO numbers)

| | Stereo Audio | Headset Audio | VoiceKey |
|---|---|---|---|
| Preset | `LB_S3_STEREO` | `LB_S3_HEADSET` | `LB_S3_VOICEKEY` |
| I2C SDA / SCL | 2 / 1 | 42 / 1 | 1 / 2 |
| I2S MCLK / BCLK / LRCK | 15 / 7 / 5 | 15 / 7 / 5 | 4 / 5 / 7 |
| I2S data to codec (playback) | 6 | 6 | 6 (no output jack) |
| I2S data from codec (recording) | 4 | 4 | 15 |
| microSD CLK / CMD / D0 (SD_MMC, 1-bit) | 41 / 40 / 42 | 39 / 41 / 40 | none |
| Extra | | remote buttons: analog on 2 | KEY1 42, KEY2 41 (HIGH = pressed), 2 WS2812 lights on 40 |
| Jacks | LINE OUT, MIC IN, LINE IN | one 4-pole headset jack | one MIC / LINE input |
| Codec input | MIC = LIN1/RIN1, LINE = LIN2/RIN2 | mic = LIN1 (left only) | LIN1/RIN1 |
| Codec output | LOUT1/ROUT1 | LOUT1/ROUT1 | not connected |
| Battery | none | charger + power switch | charger + power switch |

## Library

```cpp
#include <LonelyBinaryAudio.h>
LBAudio audio(LB_S3_STEREO);               // pick the board

audio.begin(16000);                        // sample rate; false on error, text in audio.error()
audio.setInput(LB_INPUT_MIC);              // or LB_INPUT_LINE (Stereo board only)
audio.setInputGain(6);                     // 0..24 dB
audio.setVolume(70);                       // 0..100
size_t n = audio.read(buf, frames);        // int16_t buf[2 * frames], left/right interleaved
audio.write(buf, frames);
audio.tone(1000, 200);  audio.silence(100);
audio.monitor(true);                       // input mixed into the output inside the codec, no delay
audio.key(1);  audio.lights(r, g, b);      // VoiceKey
audio.readKeyAdc();                        // Headset remote, 0..4095
audio.buttonPressed();                     // Headset remote: LB_BUTTON_NONE / _CENTER / _PLUS / _MINUS, once per press
audio.button();                            // the same, true for as long as the button is held
audio.setButtonLevels(930, 480, 760);      // released-above, CENTER-below, PLUS-below (from Headset_03_Buttons)
audio.board();                             // the pin preset, e.g. audio.board().sdClk
audio.codec();                             // the ES8388 driver: writeReg / readReg
```

## Rules for generated programs

- Board: `ESP32S3 Dev Module`, Flash 16 MB, PSRAM `OPI PSRAM`. ESP32 Arduino core 3.x or 4.x.
- Call `audio.begin()` before anything else that uses the codec. It starts the I2S clocks first,
  then configures the codec; the codec does not answer correctly without clocks.
- Keep long recordings in PSRAM (`ps_malloc`) or write them to the card; internal RAM is too small.
- microSD: `SD_MMC.setPins(clk, cmd, d0)` from `audio.board()`, then `SD_MMC.begin("/sdcard", true)`.
- The boards have no speaker amplifier. Stereo LINE OUT needs powered speakers or an amplifier.
- VoiceKey cannot play sound and has no microphone on board: a microphone must be plugged in.
- Headset remote: the three buttons share one analog pin and the values depend on the headset.
  Print the value and let the user adjust the limits (example `Headset_03_Buttons`).
- GPIO 0 is the BOOT button on the ESP32-S3 board (LOW = pressed); the examples use it as a button.
- GPIO 35, 36, 37 are used by the octal PSRAM. Do not use them.
- A sketch that turns the board into a USB keyboard, microphone or sound card needs
  `USB Mode: USB-OTG (TinyUSB)`, `USB CDC On Boot: Disabled` and the cable in the port marked USB.
  To upload again: hold BOOT, tap RESET. Use the core's `USBHIDKeyboard` and `USBAudioCard`
  (ESP32 core 4.x): `USBAudioCard mic(48000, UAC_BPS_16, UAC_SPK_NONE, UAC_MIC_MONO)`, then
  `mic.begin(); USB.begin();` and send 1 ms of samples at a time with `mic.write(buf, bytes)`.
  Read the codec in its own task so key handling never makes the sound stutter
  (example `VoiceKey_04_USBMicAndKeys`).
- MP3 files and web radio: use the ESP8266Audio library with `#include <LB_PlayerOutput.h>` and
  `LBAudioPlayerOutput out(audio);`, then `mp3->begin(source, &out)`. Read files with
  `AudioFileSourceFS(SD_MMC, path)`. Partition Scheme: Huge APP. Do not start a second I2S driver.
- WAV files need no extra library (examples `Stereo_03_RecordToSD`, `Stereo_05_PlayWav`).
- Two boards can talk over ESP-NOW with no router (example `Headset_06_WalkieTalkie`).
- Speech to text and text to speech need a cloud service: record 16000 Hz mono into PSRAM, send it
  as a WAV file in a multipart form (example `Tools/SpeechToText`); play raw PCM answers as they
  arrive with `audio.write()`. Keys are placeholders in the sketch; never print them.
- Effects and voice changing: read a small block (64 to 128 frames), change it, write it back
  (examples `Stereo_10_Effects`, `Headset_08_VoiceChanger`).
- A composite USB device can also carry a serial port for settings: call `USBSerial.begin()`
  before `USB.begin()` and keep settings in `Preferences` (example `VoiceKey_06_CustomKeys`).
- No board can measure its battery: there is no battery pin on the ESP32-S3 header.

## Flash

```
arduino-cli compile --fqbn esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,CDCOnBoot=cdc <sketch>
arduino-cli upload  --fqbn esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,CDCOnBoot=cdc -p <port> <sketch>
```

USB device sketches: replace `CDCOnBoot=cdc` with `USBMode=default,CDCOnBoot=default`.
MP3 sketches: add `,PartitionScheme=huge_app`.

If a board does not behave, flash `examples/Tools/BoardCheck` first: it prints PASS or FAIL for
the codec, the recording path, the card, the keys and the lights.

## Example requests

- "Stereo board: record LINE IN to the SD card as WAV while BOOT is held."
- "Headset board: a voice memo recorder, CENTER starts and stops, + and - change the volume."
- "VoiceKey board: KEY1 sends Right Option while held, KEY2 sends Enter, light red while held."
