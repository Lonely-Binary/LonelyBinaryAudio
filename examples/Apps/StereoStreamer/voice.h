// Voice prompts of the player: short recordings the firmware joins into sentences
// ("Connected. Address one nine two dot ...").
//
// THIS FILE HOLDS NO RECORDINGS YET: the player stays silent where it would speak, and everything
// else works. To add a voice, record or generate these 20 WAV files (any rate, mono or stereo):
//   zero one two three four five six seven eight nine dot
//   connected wifi-setup wifi-off wifi-on favorite removed no-songs no-card connection-failed
// put them in one folder and run:   python3 tools/headset-player/make_voice.py FOLDER
// It writes this file again for every app that has one.
#pragma once
#include <Arduino.h>

#define VOICE_RATE 12000
struct VoiceClip { char id; const uint8_t *data; uint32_t length; };
const uint8_t VOICE_NONE[] PROGMEM = {0xFF, 0xFF};       // two samples of silence
const VoiceClip VOICE[] = {{'~', VOICE_NONE, 2}};
const int VOICE_COUNT = 1;
