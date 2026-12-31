# The boards

All three plug onto the Lonely Binary ESP32-S3 (N16R8) dev board. One line in a sketch picks the board
and sets every pin.

| Board | In a sketch | On the board |
|---|---|---|
| Stereo Audio | `LBAudio audio(LB_S3_STEREO);` | LINE OUT, MIC IN, LINE IN, microSD card |
| Headset Audio | `LBAudio audio(LB_S3_HEADSET);` | one phone-headset jack (earphones, microphone, remote buttons), microSD card, battery charger |
| VoiceKey | `LBAudio audio(LB_S3_VOICEKEY);` | microphone / line input, two mechanical keys with RGB lights, battery charger |

## Good to know

- No board has a speaker amplifier. Use powered speakers or an amplifier on LINE OUT, earphones on the Headset board.
- Headset board: if there is no sound or no microphone, move the CTIA/OMTP switch to the other side.
- VoiceKey board: plug a microphone into the jack. It records only.
- The ESP32-S3 has two USB-C ports. "USB" is the one a USB microphone, keyboard or sound card program uses;
  "UART" is for uploading and the Serial Monitor.

## Arduino board settings

**ESP32S3 Dev Module**, Flash Size **16MB**, PSRAM **OPI PSRAM**, USB CDC On Boot **Enabled**.
Programs that play MP3 also need Partition Scheme **Huge APP**.

## Pins

The pin of every signal on every board is listed in [AGENTS.md](../AGENTS.md) and in
[`src/LB_Audio_Boards.h`](../src/LB_Audio_Boards.h).
