<p align="center">
  <a href="https://lonely-binary.github.io/LonelyBinaryAudio/"><img src="docs/images/hero.jpg" alt="Lonely Binary Audio: sound for the ESP32-S3, installed in one click" width="100%"></a>
</p>

<p align="center">
  <a href="https://lonely-binary.github.io/LonelyBinaryAudio/"><img src="docs/images/btn-install.png" alt="Install from your browser" height="52"></a>
  &nbsp;&nbsp;
  <a href="#write-your-own-sketch"><img src="docs/images/btn-arduino.png" alt="Arduino quick start" height="52"></a>
</p>

<p align="center">
  Plug an audio board onto the ESP32-S3, open the page in Chrome or Edge, press <b>Install</b>.<br>
  No Arduino, no drivers, about a minute.
</p>

## Pick your board

<table>
<tr>
<td width="33%" valign="top">
<a href="https://lonely-binary.github.io/LonelyBinaryAudio/"><img src="docs/images/stereo.jpg" alt="Stereo Audio board"></a>
<h3>Stereo Streamer</h3>
A network music player for any amplifier or powered speakers: internet radio, microSD music, line in. Put one in every room and they play in sync.
<br><br>
<b><a href="https://lonely-binary.github.io/LonelyBinaryAudio/">Install →</a></b>
</td>
<td width="33%" valign="top">
<a href="https://lonely-binary.github.io/LonelyBinaryAudio/"><img src="docs/images/voicekey.jpg" alt="VoiceKey board"></a>
<h3>VoiceKey</h3>
Talk to your coding agent: a USB microphone, a hold-to-talk key, an Enter / Esc key, and a light that shows when the agent is waiting for you.
<br><br>
<b><a href="https://lonely-binary.github.io/LonelyBinaryAudio/">Install →</a></b> · <a href="tools/voicekey">status light setup</a>
</td>
<td width="33%" valign="top">
<a href="https://lonely-binary.github.io/LonelyBinaryAudio/"><img src="docs/images/headset.jpg" alt="Headset Audio board"></a>
<h3>Headset Player</h3>
A pocket music player: random play with favorites, the headset remote for pause, skip and volume, songs managed from a web page.
<br><br>
<b><a href="https://lonely-binary.github.io/LonelyBinaryAudio/">Install →</a></b>
</td>
</tr>
</table>

## Write your own sketch

1. Download this repository as a ZIP, then in the Arduino IDE: **Sketch > Include Library > Add .ZIP Library...**
2. **Tools > Board > ESP32S3 Dev Module**, Flash Size **16MB**, PSRAM **OPI PSRAM**, USB CDC On Boot **Enabled**.
3. Upload this:

```cpp
#include <LonelyBinaryAudio.h>

LBAudio audio(LB_S3_STEREO);       // or LB_S3_HEADSET, LB_S3_VOICEKEY

void setup() {
  audio.begin(24000);              // sample rate in Hz
  audio.setVolume(70);
}

void loop() {
  audio.tone(880, 300);            // a beep every second
  audio.silence(700);
}
```

One line picks the board; the library sets every pin. Recording is `audio.read()`, playing is `audio.write()`.
There are [30 examples](docs/examples.md) to start from, in **File > Examples > Lonely Binary Audio**.

## Or let your AI write it

Paste the box below into ChatGPT, Gemini, Copilot or any coding assistant, then say what you want:

> "Record five seconds from the microphone and play it back when I press BOOT."<br>
> "Record LINE IN to the SD card as a WAV file."<br>
> "Make KEY1 a push-to-talk key and KEY2 an Enter key for my dictation app."

<details>
<summary><b>Copy this to your AI</b></summary>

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

The full hardware guide for assistants is [AGENTS.md](AGENTS.md).
</details>

## More

- **[All examples](docs/examples.md)**: what each of the 30 sketches shows, by board
- **[The boards](docs/boards.md)**: jacks, switches, board settings, things to know
- **[Finished programs](examples/Apps)**: source of Stereo Streamer, VoiceKey and Headset Player
- **[AGENTS.md](AGENTS.md)**: pins and library calls, written for AI assistants

MIT license · [lonelybinary.com](https://lonelybinary.com)
