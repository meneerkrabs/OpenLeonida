"""Scripted VOL1 player for one-console tests. Only connects to a numeric IPv4 relay."""
import argparse
import getpass
import math
import secrets
import select
import socket
import struct
import time

from vo_relay_server import ERROR, FRAME, JOIN, KEEP, LEAVE, LIMIT, ROSTER, field, pack, token, unpack

LAYOUT = 0x1A48014C
REC, EV, HEAD = 0x178, 0x40, 0x0C
CHAT = 0x730
VALID, NO_PED, ECHO = 1, 4, 8
MASK = 0xffffffff


def fnv(data):
    h = 0x811c9dc5
    for b in data:
        h = ((h ^ b) * 0x01000193) & MASK
    return h


def event_sum(boot, raw):
    h = fnv(struct.pack('<I', boot) + raw[:6] + raw[8:8 + raw[4]])
    return (h ^ (h >> 16)) & 0xffff


def chat_event(boot, seq, text):
    ev = bytearray(EV)
    struct.pack_into('<HHB', ev, 0, seq, CHAT, len(text))
    ev[8:8 + len(text)] = text
    struct.pack_into('<H', ev, 6, event_sum(boot, ev))
    return ev


def make_frame(boot, seq, clock, pos, remote_boot=0, remote_event=0, echo=0, hold=0, events=(), newest=0):
    rec = bytearray(REC)
    flags = VALID | (ECHO if remote_boot and 0 <= hold <= 65535 else 0)
    struct.pack_into('<IIIIIHHII3f', rec, 0, LAYOUT, boot, seq, clock, echo, hold if flags & ECHO else 0,
                     flags, ((remote_boot & 0xffff) << 16) | remote_event, 0, *pos)
    struct.pack_into('<I', rec, 0x1c, fnv(rec))
    first = struct.unpack_from('<H', events[0])[0] if events else newest + 1
    return struct.pack('<IHHI', boot, first, newest, len(events)) + rec + b''.join(events)


def parse_frame(raw):
    if len(raw) < HEAD + REC:
        return None
    boot, first, _, count = struct.unpack_from('<IHHI', raw)
    if not boot or count > 6 or len(raw) != HEAD + REC + EV * count:
        return None
    rec = bytearray(raw[HEAD:HEAD + REC])
    layout, rec_boot, seq, clock, _, _, flags, ack, checksum, *pos = struct.unpack_from('<IIIIIHHII3f', rec)
    rec[0x1c:0x20] = bytes(4)
    if rec_boot != boot or layout != LAYOUT or not flags & VALID or checksum != fnv(rec):
        return None
    start = HEAD + REC
    events = {}
    for i in range(count):
        ev = raw[start + i * EV:start + (i + 1) * EV]
        ev_seq, kind, n, _, check = struct.unpack_from('<HHBBH', ev)
        if n <= 56 and check == event_sum(boot, ev):
            events[ev_seq] = (kind, ev[8:8 + n])
    return boot, seq, clock, ack, first, events, None if flags & NO_PED else pos


class Player:
    def __init__(self, pos, lines):
        self.boot = (secrets.randbits(32) & 0xfffffffe) | 1
        self.pos = pos
        self.lines = [chat_event(self.boot, i + 1, line) for i, line in enumerate(lines)]
        self.seq = self.boot_other = self.seq_other = self.ack = self.acked = self.records = 0
        self.echo = 0
        self.echo_at = self.next_log = 0.0

    def receive(self, raw, now):
        parsed = parse_frame(raw)
        if parsed is None:
            return
        boot, seq, clock, ack, first, events, pos = parsed
        if boot != self.boot_other:
            self.boot_other, self.ack, self.acked, self.records = boot, (first - 1) & 0xffff, 0, 0
            print(f'Player boot={boot:08x}', flush=True)
        elif not 0 < (seq - self.seq_other) & MASK < 0x80000000:
            return
        self.seq_other, self.echo, self.echo_at = seq, clock, now
        self.records += 1
        if ack >> 16 == self.boot & 0xffff and self.acked < ack & 0xffff <= len(self.lines):
            self.acked = ack & 0xffff
            print(f'Chat acknowledged: {self.acked}/{len(self.lines)}', flush=True)
        if 1 < (first - self.ack) & 0xffff < 0x8000:
            self.ack = (first - 1) & 0xffff
        while (self.ack + 1) & 0xffff in events:
            self.ack = (self.ack + 1) & 0xffff
            kind, data = events[self.ack]
            print('Chat:' if kind == CHAT else f'Event 0x{kind:04x}:', repr(data.decode('utf-8', 'replace')), flush=True)
        if now >= self.next_log:
            print(f'Frame seq={seq} pos={pos}', flush=True)
            self.next_log = now + 1

    def frame(self, now):
        self.seq = (self.seq + 1) & MASK
        events = self.lines[self.acked:self.acked + 6] if self.records >= 2 else ()
        return make_frame(self.boot, self.seq, int(now * 1_000_000) & MASK, self.pos,
                          self.boot_other, self.ack, self.echo, int((now - self.echo_at) * 62500),
                          events, len(self.lines) if self.records >= 2 else 0)


def play(sock, sid, key, nick, player, seconds):
    nonce = secrets.randbits(64) or 1

    def send(kind, body=b''):
        dat = pack(kind, sid, nonce, body, key)
        if dat is not None:
            try:
                sock.send(dat)
            except OSError:
                pass  # non-blocking UDP; JOIN and KEEP retry

    start = next_hello = next_frame = last_roster = time.monotonic()
    slot, roster = 0, None
    try:
        while True:
            readable, _, _ = select.select([sock], [], [], 0.02)
            now = time.monotonic()
            if not slot and now - start >= 5:
                raise SystemExit('Join timed out: check relay, ID and password.')
            if slot and now - last_roster >= 12:
                raise SystemExit('Relay timed out.')
            if seconds and now - start >= seconds:
                return
            if readable:
                for _ in range(32):
                    try:
                        msg = unpack(sock.recv(LIMIT + 1), key)
                    except OSError:
                        break
                    if msg is None or msg[1:3] != (sid, nonce):
                        continue
                    kind, _, _, body = msg
                    if kind == ERROR and len(body) == 1:
                        raise SystemExit(f'Relay error {body[0]}')
                    if kind == ROSTER and len(body) >= 6 and 1 <= body[5] <= 8 and len(body) == 6 + body[5] * 25:
                        slot = body[4]
                        last_roster = now
                        if body != roster:
                            roster = body
                            names = [entry.split(b'\0')[0].decode('utf-8', 'replace')
                                     for entry in (body[i + 1:i + 25] for i in range(6, len(body), 25))]
                            print(f'Session {sid} roster: {names!r}', flush=True)
                    elif slot and kind == FRAME and len(body) > 1:
                        player.receive(body[1:], now)
            if now >= next_hello:
                send(KEEP if slot else JOIN, b'' if slot else nick)
                next_hello = now + (2 if slot else 0.5)
            if slot and now >= next_frame:
                send(FRAME, player.frame(now))
                next_frame = now + 0.05
    finally:
        send(LEAVE)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--relay', default='192.168.178.13:47371', metavar='IPv4:PORT')
    p.add_argument('--session-id', type=int, required=True)
    p.add_argument('--nick', default='Test Peer')
    p.add_argument('--chat', action='append', help='repeat to send multiple lines')
    p.add_argument('--pos', type=float, nargs=3, default=(100.0, 200.0, 30.0))
    p.add_argument('--seconds', type=float, default=0, help='0 runs until interrupted')
    args = p.parse_args()
    try:
        ip, port = args.relay.split(':')
        socket.inet_pton(socket.AF_INET, ip)
        addr = (ip, int(port))
        if not 1 <= addr[1] <= 65535 or not 1 <= args.session_id <= MASK:
            raise ValueError('invalid port or session ID')
        if not math.isfinite(args.seconds) or args.seconds < 0 or any(not abs(x) < bound for x, bound in zip(args.pos, (20000, 20000, 5000))):
            raise ValueError('invalid duration or position')
        nick = field(args.nick)
        lines = [text.encode('ascii') for text in (args.chat or ['Hello from Test Peer', 'Position test'])]
        if len(lines) > 32 or any(not 1 <= len(line) <= 56 or any(not 32 <= c <= 125 for c in line) for line in lines):
            raise ValueError('use up to 32 chat lines of 1..56 printable ASCII characters')
        password = getpass.getpass('Session password: ').encode('utf-8')[:16]
        if not password or b'\0' in password:
            raise ValueError('nonempty password required')
    except (ValueError, OSError) as exc:
        p.error(str(exc))
    key = token(args.session_id, password)
    del password
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.setblocking(False)
            sock.connect(addr)
            play(sock, args.session_id, key, nick, Player(args.pos, lines), args.seconds)
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
