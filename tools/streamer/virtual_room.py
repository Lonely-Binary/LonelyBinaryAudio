#!/usr/bin/env python3
"""A room without a board: follows a Stereo Streamer from a computer and checks what it sends.

    python3 virtual_room.py 192.168.1.50                  listen for 30 seconds and report
    python3 virtual_room.py 192.168.1.50 --seconds 120 --dump got.mp3 --compare "song.mp3"

It does what a following room does - keeps a clock in step with the playing room (UDP 7712) and
takes the stamped frames (TCP 7711) - but plays nothing. It reports:
  - how exact the clock is (round trip, and how fast the two clocks drift apart),
  - whether every frame arrived, in order, and how long before it has to be heard,
  - with --dump: the frames as a file (MP3 frames make a playable .mp3),
  - with --compare: whether those bytes are exactly a stretch of the original file.
Only the Python standard library is needed.
"""
import argparse, json, socket, struct, sys, threading, time, urllib.request

PING = struct.Struct('<c3xIqq')


def now_us():
    return time.monotonic_ns() // 1000


class Clock(threading.Thread):
    """Asks the playing room for its time, as a following room does."""
    def __init__(self, host):
        super().__init__(daemon=True)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.settimeout(0.5)
        self.host, self.samples, self.offset, self.rtt, self.sent = host, [], None, None, 0

    def run(self):
        seq = 0
        while True:
            seq += 1
            self.sent += 1
            self.sock.sendto(PING.pack(b'Q', seq, now_us(), 0), (self.host, 7712))
            try:
                data, _ = self.sock.recvfrom(64)
                arrived = now_us()
                tag, got, t1, t2 = PING.unpack(data[:PING.size])
                if tag == b'A' and got == seq:
                    rtt = arrived - t1
                    self.samples.append((arrived, rtt, t2 - (t1 + rtt // 2)))
                    best = min(self.samples[-16:], key=lambda s: s[1])     # the fastest answer is the most exact
                    self.rtt, self.offset = best[1], best[2]
            except socket.timeout:
                pass
            time.sleep(0.1 if seq < 10 else 1.0)


def read_all(sock, n):
    data = b''
    while len(data) < n:
        part = sock.recv(n - len(data))
        if not part:
            raise ConnectionError('the playing room closed the connection')
        data += part
    return data


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('host', help='address of the playing room')
    ap.add_argument('--seconds', type=float, default=30)
    ap.add_argument('--dump', help='write the frames received to this file')
    ap.add_argument('--compare', help='the original file: check that what arrived is a stretch of it')
    a = ap.parse_args()

    clock = Clock(a.host)
    clock.start()
    sock = socket.create_connection((a.host, 7711), timeout=5)
    sock.settimeout(8)
    sessions, margins, missing, frames, late = {}, [], 0, 0, 0
    last = {}
    payload = bytearray()
    out = open(a.dump, 'wb') if a.dump else None
    end = time.time() + a.seconds
    try:
        while time.time() < end:
            head = read_all(sock, 8)
            length = struct.unpack('<I', head[4:])[0]
            if head[:2] != b'LB' or length > 5000:
                sys.exit('not a Stereo Streamer message: %r' % head)
            body = read_all(sock, length)
            arrived = now_us()
            if head[2] == 1:
                sid, codec, spf, rate, t0 = struct.unpack('<IBxHIq', body[:20])
                sessions[sid] = dict(codec={1: 'MP3', 2: 'PCM'}.get(codec, codec), spf=spf, rate=rate, t0=t0,
                                     title=body[20:].decode('utf-8', 'replace'), frames=0)
                print('session %08x: %s %d Hz, %d samples a frame, "%s"' % (sid, sessions[sid]['codec'], rate, spf, sessions[sid]['title']))
            elif head[2] == 2:
                sid, index = struct.unpack('<II', body[:8])
                s = sessions.get(sid)
                if not s:
                    continue
                frames += 1
                s['frames'] += 1
                if sid in last and index != last[sid] + 1:
                    missing += index - last[sid] - 1
                last[sid] = index
                payload += body[8:]
                if out:
                    out.write(body[8:])
                if clock.offset is not None:
                    due = s['t0'] + index * s['spf'] * 1000000 // s['rate']
                    margin = (due - (arrived + clock.offset)) / 1000
                    margins.append(margin)
                    late += margin < 200          # a room needs about 0.2 s to get a frame out
    except (ConnectionError, socket.timeout) as e:
        print('stopped:', e)
    if out:
        out.close()

    print()
    print('frames received   %d in %d session(s), missing %d' % (frames, len(sessions), missing))
    if margins:
        m = sorted(margins)
        print('ahead of time     least %.0f ms, middle %.0f ms, most %.0f ms; too late to play: %d' % (m[0], m[len(m) // 2], m[-1], late))
    if clock.samples:
        rtts = sorted(s[1] for s in clock.samples)
        print('clock             %d answers to %d questions, round trip least %.2f ms, middle %.2f ms' %
              (len(clock.samples), clock.sent, rtts[0] / 1000, rtts[len(rtts) // 2] / 1000))
        good = [s for s in clock.samples if s[1] <= rtts[len(rtts) // 2]]
        if len(good) >= 8 and good[-1][0] - good[0][0] > 5e6:
            n = len(good)
            mx = sum(s[0] for s in good) / n
            my = sum(s[2] for s in good) / n
            slope = sum((s[0] - mx) * (s[2] - my) for s in good) / sum((s[0] - mx) ** 2 for s in good)
            spread = sorted(abs(s[2] - my - slope * (s[0] - mx)) for s in good)
            print('                  the clocks drift apart by %.1f ppm (%.1f ms an hour if nothing followed it)' % (slope * 1e6, slope * 3600e3))
            print('                  after taking the drift out, the answers agree within %.2f ms (middle %.2f ms)' % (spread[-1] / 1000, spread[len(spread) // 2] / 1000))
    if a.compare:
        original = open(a.compare, 'rb').read()
        at = original.find(bytes(payload[:4000]))
        same = at >= 0 and original[at:at + len(payload)] == bytes(payload)
        print('compared          %s' % ('the %d bytes received are exactly bytes %d.. of the original' % (len(payload), at) if same else
                                         'NOT a stretch of the original (a song change during the test also gives this)'))
    try:
        st = json.load(urllib.request.urlopen('http://%s/api/state' % a.host, timeout=3))
        s = st['sync']
        print('the playing room  "%s", followers %d, its own timing error %.2f ms, frames it could not send %d, sessions moved %d' %
              (st['name'], st['followers'], s['errorSamples'] / s['rate'] * 1000, s['sendSkipped'], s['rebased']))
    except Exception as e:
        print('the playing room did not answer its status page:', e)


if __name__ == '__main__':
    main()
