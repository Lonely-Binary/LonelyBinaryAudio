#!/usr/bin/env python3
"""Measures how far apart two rooms play, from a stereo recording.

Play "Sync Test 5 min.mp3" (a click every second; make it with make_sync_test.py) on two rooms that play
together. Record room A's LINE OUT on the left channel and room B's on the right - with a computer's
line input, or with a third board and the example Stereo_03_RecordToSD. Then:

    python3 measure_offset.py recording.wav

It finds each click in both channels and prints the time between them. Needs numpy.
"""
import sys, wave
import numpy as np

w = wave.open(sys.argv[1], 'rb')
if w.getnchannels() != 2 or w.getsampwidth() != 2:
    sys.exit('need a 16-bit stereo WAV: left = room A, right = room B')
rate = w.getframerate()
x = np.frombuffer(w.readframes(w.getnframes()), dtype='<i2').reshape(-1, 2).astype(float)


def clicks(ch):
    """Start of each 2 kHz click: where the loudness first passes half of the loudest."""
    env = np.abs(ch)
    win = max(1, rate // 2000)
    env = np.convolve(env, np.ones(win) / win, mode='same')
    level = env.max() * 0.5
    above = env > level
    starts = np.flatnonzero(above[1:] & ~above[:-1]) + 1
    keep, last = [], -rate
    for s in starts:
        if s - last > rate // 2:
            keep.append(s)
            last = s
    return np.array(keep)


a, b = clicks(x[:, 0]), clicks(x[:, 1])
if len(a) < 3 or len(b) < 3:
    sys.exit('too few clicks found (left %d, right %d): is the test song playing on both rooms?' % (len(a), len(b)))
diffs = []
for s in a:
    nearest = b[np.argmin(np.abs(b - s))]
    if abs(nearest - s) < rate // 4:
        diffs.append((s / rate, (nearest - s) / rate * 1000))
d = np.array([v for _, v in diffs])
print('clicks: left %d, right %d, matched %d' % (len(a), len(b), len(d)))
print('room B plays after room A by: middle %.2f ms, least %.2f ms, most %.2f ms' % (np.median(d), d.min(), d.max()))
if len(d) > 10:
    t = np.array([v for v, _ in diffs])
    print('change over the recording: %.3f ms a minute' % (np.polyfit(t, d, 1)[0] * 60))
print('Within 5 ms no echo is heard, even in one room. Above 30 ms it is heard between rooms.')
