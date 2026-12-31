#!/usr/bin/env python3
"""Writes "Sync Test 5 min.wav": a quiet 440 Hz tone with a sharp 2 kHz click at every full second.
Copy it to the card (or turn it into an MP3 first: ffmpeg -i "Sync Test 5 min.wav" -b:a 128k "Sync Test 5 min.mp3").
Needs numpy."""
import wave
import numpy as np

rate, seconds = 44100, 300
t = np.arange(rate * seconds) / rate
x = np.where(np.mod(t, 1.0) < 0.02, 0.8 * np.sin(2 * np.pi * 2000 * t), 0.12 * np.sin(2 * np.pi * 440 * t))
d = (x * 32767).astype('<i2')
w = wave.open('Sync Test 5 min.wav', 'wb')
w.setnchannels(2); w.setsampwidth(2); w.setframerate(rate)
w.writeframes(np.column_stack([d, d]).tobytes())
w.close()
print('wrote Sync Test 5 min.wav')
