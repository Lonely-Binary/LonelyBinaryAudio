#!/usr/bin/env python3
"""Play the VoiceKey Wi-Fi microphone on this computer, and optionally turn its keys into key presses.

    pip install sounddevice            (and: pip install pynput   for --keys)
    python3 wifi_mic.py voicekey.local                       play on the default speakers
    python3 wifi_mic.py voicekey.local --list                show the sound devices
    python3 wifi_mic.py voicekey.local --device "BlackHole"  play into a virtual cable
    python3 wifi_mic.py voicekey.local --device "BlackHole" --keys

To make the board the microphone of an app, install a virtual sound cable (BlackHole on a Mac,
VB-Cable on Windows), play into it with --device, and pick that cable as the microphone in the app.

--keys: KEY1 is held as Right Alt / Right Option while pressed, KEY2 sends Enter. Change KEYMAP below.
On a Mac the terminal needs Accessibility permission for this.
"""
import argparse
import socket
import sys
import threading
import urllib.request

RATE = 16000
KEYMAP = {"K1": "alt_r", "K2": "enter"}      # names from pynput.keyboard.Key


def watch_keys(host):
    from pynput.keyboard import Controller, Key
    kb = Controller()
    with socket.create_connection((host, 8081)) as s:
        for line in s.makefile():
            name, _, state = line.strip().partition(" ")
            key = getattr(Key, KEYMAP.get(name, ""), None)
            if key is None:
                continue
            if state == "down":
                kb.press(key)
            else:
                kb.release(key)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("host", help="voicekey.local or the address the board prints")
    p.add_argument("--device", help="part of the name of the sound device to play into")
    p.add_argument("--list", action="store_true", help="list the sound devices and stop")
    p.add_argument("--keys", action="store_true", help="turn KEY1 / KEY2 into key presses")
    a = p.parse_args()

    import sounddevice as sd
    if a.list:
        print(sd.query_devices())
        return
    if a.keys:
        threading.Thread(target=watch_keys, args=(a.host,), daemon=True).start()

    stream = urllib.request.urlopen(f"http://{a.host}/mic.wav", timeout=10)
    stream.read(44)                          # skip the WAV header
    with sd.RawOutputStream(samplerate=RATE, channels=1, dtype="int16", device=a.device, latency="low") as out:
        print("playing - Ctrl+C to stop")
        while True:
            data = stream.read(640)          # 20 ms
            if not data:
                sys.exit("the board closed the stream")
            out.write(data)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
