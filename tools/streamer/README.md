# Stereo Streamer: test tools

Tools for checking the multi-room part of `examples/Apps/StereoStreamer` from a computer.

| Tool | What it does |
|---|---|
| `virtual_room.py ADDRESS` | Follows a playing board as a room would, plays nothing, and reports: every frame there and in order, how long before its time it arrived, how exact the clock is. `--dump` and `--compare` check the bytes against the original file. |
| `virtual_leader.py SONG.mp3` | The other way round: the computer is the playing room, and a board follows it (`follow <computer address>` on the board's serial port). The board's "Sync details" then show how it keeps time. |
| `make_sync_test.py` | Writes a 5-minute test song with a click at every second. |
| `measure_offset.py REC.wav` | From a stereo recording of two rooms (left = room A, right = room B) playing the test song: how many milliseconds apart they are. |

## How the rooms stay together

- The playing room cuts the music into frames (an MP3 frame is 26 ms) and gives each a number. A session
  says: "frame 0 is heard when my clock shows t0". Frames go out 1.5 s before their time (TCP 7711).
- Every other room asks the playing room for its time again and again (UDP 7712) and keeps the answer that
  came back fastest of the last 16.
- Each room, the playing one too, writes every frame to its output so that it is heard at its time. A
  crystal that runs fast or slow is followed by adding or removing one sample now and then.
- Rooms find each other by a short broadcast every 2 seconds (UDP 7713).

Limits: MP3 files, WAV files and MP3 radio streams. Line in is not sent to other rooms. Up to 4 following
rooms. A WAV file is sent as plain sound, 176 kB a second for each room: use MP3 for several rooms.
