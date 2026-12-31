# Examples

Every example is in the Arduino IDE under **File > Examples > Lonely Binary Audio**.
Board settings and the first sketch are on the [front page](../README.md#write-your-own-sketch).

## Finished programs

Complete programs you can also [install from the browser](https://lonely-binary.github.io/LonelyBinaryAudio/).

| Example | What it shows |
|---|---|
| `HeadsetPlayer` (Apps) | a finished music player: random play with favorites, remote control, songs managed from a web page. |
| `StereoStreamer` (Apps) | a finished network player: card music, internet radio, line in; several boards play together in step (multi-room) |
| `VoiceKey` (Apps) | a finished USB microphone with two keys and a status light for coding by voice; computer side in `tools/voicekey` |

## Stereo Audio board

| Example | What it shows |
|---|---|
| `Stereo_01_Tone` | a scale on LINE OUT |
| `Stereo_02_RecordPlay` | BOOT: record 5 s from MIC IN or LINE IN, play back |
| `Stereo_03_RecordToSD` | BOOT: record to a WAV file on the card |
| `Stereo_04_Karaoke` | hear the microphone in LINE OUT with no delay |
| `Stereo_05_PlayWav` | play the WAV files on the card |
| `Stereo_06_MP3Player` | play the MP3 files on the card * |
| `Stereo_07_WebRadio` | internet radio over Wi-Fi * |
| `Stereo_08_USBSoundCard` | the computer uses the board as a sound card, in and out |
| `Stereo_09_TapeToFiles` | digitize tapes and records: every song becomes its own WAV file |
| `Stereo_10_Effects` | live effects box: echo, chorus, tremolo, robot, fuzz, telephone |

## Headset Audio board

| Example | What it shows |
|---|---|
| `Headset_01_Tone` | a scale in the earphones |
| `Headset_02_RecordPlay` | BOOT: record the headset microphone, play back |
| `Headset_03_Buttons` | which remote button was pressed |
| `Headset_04_MP3Player` | pocket MP3 player, remote: pause, louder, quieter * |
| `Headset_05_VoiceRecorder` | voice memos to the card, start and stop with the remote |
| `Headset_06_WalkieTalkie` | two boards talk over the radio, no router |
| `Headset_08_VoiceChanger` | chipmunk, giant, robot and cave voices, live |

## VoiceKey board

| Example | What it shows |
|---|---|
| `VoiceKey_01_KeysAndLights` | the two keys and their lights |
| `VoiceKey_02_MicLevel` | microphone level on the lights |
| `VoiceKey_03_PushToTalkKeys` | USB keyboard: push-to-talk and Enter keys |
| `VoiceKey_04_USBMicAndKeys` | USB microphone and the two keys in one: voice typing for AI coding |
| `VoiceKey_05_MeetingMuteKey` | mute, raise hand and camera keys for Zoom, Teams and Meet |
| `VoiceKey_06_CustomKeys` | click, double click and long press on each key, changed over USB without uploading |
| `VoiceKey_07_WiFiMic` | wireless microphone over Wi-Fi (helper: `extras/wifi_mic.py`) |

## Any board

| Example | What it shows |
|---|---|
| `BoardCheck` (Tools) | tests the whole board and prints PASS or FAIL |
| `WebRecorder` (Tools) | record from a web page and download the WAV |
| `SpeechToText` (Tools) | hold a button, speak, read your words on the Serial Monitor ** |

\* needs the ESP8266Audio library (Library Manager) and Partition Scheme: Huge APP.

\*\* needs the ArduinoJson library, Wi-Fi and a key for a speech service.
