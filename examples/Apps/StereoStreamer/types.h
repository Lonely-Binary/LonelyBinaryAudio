// The data types of the Stereo Streamer (in their own file so that every function can use them).
#pragma once
#include <Arduino.h>
#include <NetworkClient.h>

const int FRAME_BYTES = 4608;                // biggest frame: 1152 stereo samples of plain sound

enum Codec : uint8_t { CODEC_MP3 = 1, CODEC_PCM = 2 };

struct Session {                             // one song or one stretch of radio
  uint32_t id = 0;
  uint8_t codec = 0;
  uint16_t spf = 1152;                       // samples in a frame
  uint32_t rate = 44100;
  int64_t t0 = 0;                            // the playing room's clock when sample 0 is heard, in microseconds
};

struct Frame {
  uint32_t session, index;
  uint16_t length;
  uint8_t data[FRAME_BYTES];
};

enum Source : uint8_t { SRC_MUSIC, SRC_RADIO, SRC_LINE };

struct Station { String name, url; };

struct Follower {
  NetworkClient client;
  uint8_t pending[FRAME_BYTES + 32];         // the rest of a message the socket did not take yet
  int pendingLength = 0;
  uint32_t stuckSince = 0;
};

struct Room { uint32_t id = 0; IPAddress ip; char name[32]; char title[64]; uint32_t leader = 0; uint8_t volume = 0; bool playing = false; uint32_t seen = 0; };
