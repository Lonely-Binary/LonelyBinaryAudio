#!/usr/bin/env python3
"""Turn a folder of short WAV recordings into the voice.h of the apps that speak (HeadsetPlayer, StereoStreamer).

  python3 tools/headset-player/make_voice.py FOLDER

FOLDER holds one WAV per prompt, named as in NAMES below (zero.wav ... nine.wav, dot.wav, ...).
Any sample rate, mono or stereo, 16-bit. Each clip is trimmed, levelled, brought to 12000 Hz and
stored as 8-bit mu-law, so all the prompts together take about 150 kB of the program.
"""
import os, sys, wave, struct

RATE = 12000
NAMES = {  # id used by the sketch: file name
    '0': 'zero', '1': 'one', '2': 'two', '3': 'three', '4': 'four', '5': 'five', '6': 'six', '7': 'seven',
    '8': 'eight', '9': 'nine', '.': 'dot', 'c': 'connected', 's': 'wifi-setup', 'o': 'wifi-off', 'w': 'wifi-on',
    'f': 'favorite', 'r': 'removed', 'n': 'no-songs', 'd': 'no-card', 'x': 'connection-failed',
}


def load(path):
    w = wave.open(path)
    n, ch, rate = w.getnframes(), w.getnchannels(), w.getframerate()
    assert w.getsampwidth() == 2, path + ': must be 16-bit'
    d = struct.unpack('<%dh' % (n * ch), w.readframes(n))
    mono = [sum(d[i * ch:(i + 1) * ch]) / ch for i in range(n)]
    # to 12000 Hz: average over each output sample's span (a simple low-pass), then pick
    step = rate / RATE
    out = []
    for i in range(int(n / step)):
        a, b = int(i * step), max(int(i * step) + 1, int((i + 1) * step))
        out.append(sum(mono[a:b]) / (b - a))
    # trim silence (below 1.5 % of the peak), keep 20 ms each side
    peak = max(1, max(abs(x) for x in out))
    loud = [i for i, x in enumerate(out) if abs(x) > 0.015 * peak]
    pad = RATE // 50
    out = out[max(0, loud[0] - pad):loud[-1] + pad]
    gain = 0.6 * 32767 / peak                     # every clip to the same peak, about -4.5 dB
    out = [x * gain for x in out]
    fade = RATE // 200                            # 5 ms fade in and out: no click
    for i in range(min(fade, len(out))):
        out[i] *= i / fade
        out[-1 - i] *= i / fade
    return out


def mulaw(s):
    s = int(max(-32635, min(32635, s)))
    sign = 0x80 if s < 0 else 0
    s = abs(s) + 0x84
    exp, mask = 7, 0x4000
    while exp > 0 and not s & mask:
        exp -= 1
        mask >>= 1
    return ~(sign | exp << 4 | (s >> exp + 3) & 0x0F) & 0xFF


def main():
    folder = sys.argv[1]
    here = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    lines = ['// Made by tools/headset-player/make_voice.py - do not edit by hand.',
             '// Spoken prompts of the Headset Player: 12000 Hz, 8-bit mu-law.', '#pragma once', '#include <Arduino.h>', '',
             'const uint32_t VOICE_RATE = %d;' % RATE, 'struct VoiceClip { char id; const uint8_t *data; uint32_t length; };', '']
    table, total = [], 0
    for cid, name in NAMES.items():
        data = bytes(mulaw(x) for x in load(os.path.join(folder, name + '.wav')))
        total += len(data)
        var = 'VOICE_' + name.upper().replace('-', '_')
        lines.append('const uint8_t %s[] PROGMEM = {' % var)
        for i in range(0, len(data), 32):
            lines.append('  ' + ','.join(str(b) for b in data[i:i + 32]) + ',')
        lines.append('};')
        table.append("  {'%s', %s, %d}," % (cid, var, len(data)))
        print('%-18s %.2f s' % (name, len(data) / RATE))
    lines += ['', 'const VoiceClip VOICE[] = {'] + table + ['};', 'const int VOICE_COUNT = %d;' % len(table), '']
    for app in ('HeadsetPlayer', 'StereoStreamer'):          # every app that speaks
        out = os.path.join(here, 'examples/Apps', app, 'voice.h')
        open(out, 'w').write('\n'.join(lines))
        print('%d clips, %d bytes -> %s' % (len(table), total, out))


if __name__ == '__main__':
    main()
