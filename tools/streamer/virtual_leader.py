#!/usr/bin/env python3
"""A playing room without a board: a computer sends an MP3 file to Stereo Streamers that follow it.

    python3 virtual_leader.py "song.mp3"

Then tell a board to follow this computer: on its Serial Monitor type  follow 192.168.1.20  (this
computer's address; `alone` ends it), or POST c=follow&name=<address> to its /api/command.
The board plays the file and its "Sync details" show how well it keeps time with this computer.
For testing the following side with one board. Only the Python standard library is needed.
"""
import socket, struct, sys, threading, time

LEAD_US = 1500000
RATES = [44100, 48000, 32000]
KBPS1 = [0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320]
KBPS2 = [0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160]
PING = struct.Struct('<c3xIqq')


def now_us():
    return time.monotonic_ns() // 1000


def header(h):
    """(frame length, sample rate, samples per frame) or None."""
    if len(h) < 4 or h[0] != 0xFF or (h[1] & 0xE0) != 0xE0:
        return None
    version, layer = (h[1] >> 3) & 3, (h[1] >> 1) & 3
    bitrate, rate_index, padding = h[2] >> 4, (h[2] >> 2) & 3, (h[2] >> 1) & 1
    if version == 1 or layer != 1 or bitrate in (0, 15) or rate_index == 3:
        return None
    rate = RATES[rate_index] >> (0 if version == 3 else 1 if version == 2 else 2)
    kbps = (KBPS1 if version == 3 else KBPS2)[bitrate]
    return (144000 if version == 3 else 72000) * kbps // rate + padding, rate, 1152 if version == 3 else 576


def frames_of(data):
    at = 0
    if data[:3] == b'ID3':
        at = 10 + (data[6] & 0x7F) * 2097152 + (data[7] & 0x7F) * 16384 + (data[8] & 0x7F) * 128 + (data[9] & 0x7F)
    out, rate, spf = [], None, None
    while at + 4 <= len(data):
        h = header(data[at:at + 4])
        if h and header(data[at + h[0]:at + h[0] + 4]) and (rate is None or h[1] == rate):
            rate, spf = h[1], h[2]
            out.append(data[at:at + h[0]])
            at += h[0]
        else:
            at += 1
    return out, rate, spf


def clock_server():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(('', 7712))
    while True:
        data, who = s.recvfrom(64)
        arrived = now_us()
        if len(data) >= PING.size and data[:1] == b'Q':
            _, seq, t1, _ = PING.unpack(data[:PING.size])
            s.sendto(PING.pack(b'A', seq, t1, arrived), who)


def message(kind, body):
    return b'LB' + bytes([kind, 0]) + struct.pack('<I', len(body)) + body


def main():
    name = sys.argv[1]
    frames, rate, spf = frames_of(open(name, 'rb').read())
    if not frames:
        sys.exit('no MP3 frames found in ' + name)
    print('%d frames, %d Hz, %.0f seconds' % (len(frames), rate, len(frames) * spf / rate))
    threading.Thread(target=clock_server, daemon=True).start()
    server = socket.socket()
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(('', 7711))
    server.listen(4)
    server.setblocking(False)
    rooms, session = [], int(time.time()) & 0xFFFFFF
    while True:                                   # the file again and again, each time a new session
        session += 1
        t0 = now_us() + LEAD_US
        hello = message(1, struct.pack('<IBxHIq', session, 1, spf, rate, t0) + name.split('/')[-1].encode())
        for r in rooms:
            r.sendall(hello)
        for index, frame in enumerate(frames):
            due = t0 + index * spf * 1000000 // rate
            while due - now_us() > LEAD_US:
                time.sleep(0.005)
            try:
                room, who = server.accept()
                room.setblocking(True)
                room.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                room.sendall(hello)
                rooms.append(room)
                print('room joined:', who[0])
            except BlockingIOError:
                pass
            for r in rooms[:]:
                try:
                    r.sendall(message(2, struct.pack('<II', session, index) + frame))
                except OSError:
                    rooms.remove(r)
                    print('a room left')


if __name__ == '__main__':
    main()
