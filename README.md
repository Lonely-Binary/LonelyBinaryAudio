# Lonely Binary Audio

Arduino library for the Lonely Binary audio boards that plug onto the ESP32-S3 dev board.

| Board | Preset | What it does |
|---|---|---|
| Stereo Audio | `LB_S3_STEREO` | LINE OUT, MIC IN, LINE IN, microSD card |
| Headset Audio | `LB_S3_HEADSET` | one phone-headset jack (earphones, microphone, remote buttons), microSD card, battery charger |
| VoiceKey | `LB_S3_VOICEKEY` | microphone / line input, two mechanical keys with RGB lights, battery charger |

## Ask your AI

Paste this into ChatGPT, Gemini, Copilot or any coding assistant, then say what you want to build:

```text
I have a Lonely Binary audio board plugged onto a Lonely Binary ESP32-S3 (N16R8) dev board.
Use the Arduino library "Lonely Binary Audio" (#include <LonelyBinaryAudio.h>).
Pick the board with one line: LBAudio audio(LB_S3_STEREO); or LB_S3_HEADSET or LB_S3_VOICEKEY.
The library sets every pin. Calls: audio.begin(sampleRate), setInput(LB_INPUT_MIC or LB_INPUT_LINE),
setInputGain(0..24 dB), setVolume(0..100), read(buf, frames), write(buf, frames) with int16_t stereo
interleaved samples, tone(hz, ms), silence(ms), monitor(true), key(1 or 2), lights(r, g, b),
readKeyAdc(), board() for the pins (sdClk, sdCmd, sdD0 for SD_MMC in 1-bit mode).
Arduino board: ESP32S3 Dev Module, Flash 16MB, PSRAM OPI PSRAM. Keep recordings in PSRAM (ps_malloc).
Stereo: LINE OUT needs powered speakers. Headset: mono microphone. VoiceKey: input only, no sound
output, no microphone on board, keys read HIGH when pressed. GPIO 0 is the BOOT button (LOW = pressed).
```

- "Record five seconds from the microphone and play it back when I press BOOT."
- "Record LINE IN to the SD card as a WAV file."
- "Make KEY1 a push-to-talk key and KEY2 an Enter key for my dictation app."

The full hardware guide for assistants is in [AGENTS.md](AGENTS.md).

## Install

Arduino IDE: **Sketch > Include Library > Add .ZIP Library...** with a download of this repository,
or copy the folder into `Documents/Arduino/libraries/`. Then **File > Examples > Lonely Binary Audio**.

Board settings: **ESP32S3 Dev Module**, Flash Size **16MB**, PSRAM **OPI PSRAM**, USB CDC On Boot **Enabled**.

## First sketch

```cpp
#include <LonelyBinaryAudio.h>

LBAudio audio(LB_S3_STEREO);       // or LB_S3_HEADSET, LB_S3_VOICEKEY

void setup() {
  audio.begin(24000);              // sample rate in Hz
  audio.setVolume(70);
}

void loop() {
  audio.tone(880, 300);            // 880 Hz for 300 ms
  audio.silence(700);
}
```

## Examples

| Example | Board | What it shows |
|---|---|---|
| `Stereo_01_Tone` | Stereo | a scale on LINE OUT |
| `Stereo_02_RecordPlay` | Stereo | BOOT: record 5 s from MIC IN or LINE IN, play back |
| `Stereo_03_RecordToSD` | Stereo | BOOT: record to a WAV file on the card |
| `Stereo_04_Karaoke` | Stereo | hear the microphone in LINE OUT with no delay |
| `Stereo_05_PlayWav` | Stereo | play the WAV files on the card |
| `Stereo_06_MP3Player` | Stereo | play the MP3 files on the card * |
| `Stereo_07_WebRadio` | Stereo | internet radio over Wi-Fi * |
| `Stereo_08_USBSoundCard` | Stereo | the computer uses the board as a sound card, in and out |
| `Stereo_09_TapeToFiles` | Stereo | digitize tapes and records: every song becomes its own WAV file |
| `Stereo_10_Effects` | Stereo | live effects box: echo, chorus, tremolo, robot, fuzz, telephone |
| `Headset_01_Tone` | Headset | a scale in the earphones |
| `Headset_02_RecordPlay` | Headset | BOOT: record the headset microphone, play back |
| `Headset_03_Buttons` | Headset | which remote button was pressed |
| `Headset_04_MP3Player` | Headset | pocket MP3 player, remote: pause, louder, quieter * |
| `Headset_05_VoiceRecorder` | Headset | voice memos to the card, start and stop with the remote |
| `Headset_06_WalkieTalkie` | Headset | two boards talk over the radio, no router |
| `Headset_08_VoiceChanger` | Headset | chipmunk, giant, robot and cave voices, live |
| `VoiceKey_01_KeysAndLights` | VoiceKey | the two keys and their lights |
| `VoiceKey_02_MicLevel` | VoiceKey | microphone level on the lights |
| `VoiceKey_03_PushToTalkKeys` | VoiceKey | USB keyboard: push-to-talk and Enter keys |
| `VoiceKey_04_USBMicAndKeys` | VoiceKey | USB microphone and the two keys in one: voice typing for AI coding |
| `VoiceKey_05_MeetingMuteKey` | VoiceKey | mute, raise hand and camera keys for Zoom, Teams and Meet |
| `VoiceKey_06_CustomKeys` | VoiceKey | click, double click and long press on each key, changed over USB without uploading |
| `VoiceKey_07_WiFiMic` | VoiceKey | wireless microphone over Wi-Fi (helper: `extras/wifi_mic.py`) |
| `HeadsetPlayer` (Apps) | Headset | a finished music player: random play with favorites, remote control, songs managed from a web page. Can be installed from the browser, see below |
| `StereoStreamer` (Apps) | Stereo | a finished network player: card music, internet radio, line in; several boards play together in step (multi-room) |
| `VoiceKey` (Apps) | VoiceKey | a finished USB microphone with two keys and a status light for coding by voice; computer side in `tools/voicekey` |
| `BoardCheck` (Tools) | all | tests the whole board and prints PASS or FAIL |
| `WebRecorder` (Tools) | all | record from a web page and download the WAV |
| `SpeechToText` (Tools) | all | hold a button, speak, read your words on the Serial Monitor ** |

## Install a finished program from your browser

Finished programs ("apps") can be written to the board without Arduino: open
<https://lonely-binary.github.io/LonelyBinaryAudio/> in Chrome or Edge on a computer, press Install
and pick the port. The page is built from `examples/Apps` by `tools/flash/build.py`.

\* needs the ESP8266Audio library (Library Manager) and Partition Scheme: Huge APP.

\*\* needs the ArduinoJson library, Wi-Fi and a key for a speech service.

## Good to know

- No board has a speaker amplifier. Use powered speakers or an amplifier on LINE OUT, earphones on the Headset board.
- Headset board: if there is no sound or no microphone, move the CTIA/OMTP switch to the other side.
- VoiceKey board: plug a microphone into the jack. It records only.
- Pins for each board are listed in [AGENTS.md](AGENTS.md) and in `src/LB_Audio_Boards.h`.

## License

MIT
