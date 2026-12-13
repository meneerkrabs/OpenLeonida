"""ViceOnline LAN relay, VOL1. See parity/vo-transport-protocol.md."""
import argparse
from collections import deque
from dataclasses import dataclass, field as dc_field
import hashlib
import hmac
import select
import socket
import struct
import time

CREATE, JOIN, LEAVE, ROSTER, FRAME, KEEP, ERROR = range(1, 8)
HEADER = struct.Struct('<4sBIQ')
MAGIC = b'VOL1'
TAG = 16
LIMIT = 1024
BODY = LIMIT - HEADER.size - TAG
QUEUE = 64
MAX_SESSIONS = 32


def token(sid, password):
    return hashlib.blake2s(b'VOL1 key' + struct.pack('<I', sid), key=password[:16]).digest()


def pack(kind, sid, nonce, body, key):
    if len(body) > BODY:
        return None
    dat = HEADER.pack(MAGIC, kind, sid, nonce) + body
    return dat + hashlib.blake2s(dat, key=key, digest_size=TAG).digest()


def envelope(dat):
    if not HEADER.size + TAG <= len(dat) <= LIMIT:
        return None
    magic, kind, sid, nonce = HEADER.unpack_from(dat)
    if magic != MAGIC or not sid or not nonce or not CREATE <= kind <= ERROR:
        return None
    return kind, sid, nonce, bytes(dat[HEADER.size:-TAG])


def unpack(dat, key):
    msg = envelope(dat)
    if msg is not None and hmac.compare_digest(
            dat[-TAG:], hashlib.blake2s(dat[:-TAG], key=key, digest_size=TAG).digest()):
        return msg
    return None


def field(text):
    data = text.encode('utf-8')
    if len(data) > 23 or b'\0' in data:
        raise ValueError('text must fit in 23 UTF-8 bytes')
    return data.ljust(24, b'\0')


def read_field(data, nick=False):
    text, zero, rest = data.partition(b'\0')
    if len(data) != 24 or not zero or any(rest):
        return None
    if nick:
        try:
            name = text.decode('utf-8')
        except UnicodeDecodeError:
            return None
        if not name.strip() or any(not c.isprintable() or c in '"&<>\\~' for c in name):
            return None
    elif any(not 32 <= c <= 126 for c in text):
        return None
    return text


@dataclass
class Member:
    nonce: int
    slot: int
    nick: bytes
    seen: float
    roster: bytes = b''
    frames: deque = dc_field(default_factory=deque)


@dataclass
class Session:
    key: bytes
    name: bytes
    cap: int
    creator: tuple
    peers: dict = dc_field(default_factory=dict)
    revision: int = 0
    next_slot: int = 1


class Relay:
    def __init__(self):
        self.sessions = {}
        self.members = {}  # address -> session ID, one admission per UDP endpoint
        self.errors = {}   # at most one pending refusal per unaffiliated endpoint

    def roster(self, sid, s, only=None):
        entries = b''.join(bytes([p.slot]) + p.nick.ljust(24, b'\0') for p in s.peers.values())
        for p in s.peers.values() if only is None else (only,):
            p.roster = pack(ROSTER, sid, p.nonce, struct.pack('<IBB', s.revision, p.slot, len(s.peers)) + entries, s.key)
            if len(p.frames) == QUEUE:
                p.frames.popleft()

    def remove(self, sid, s, addr):
        del self.members[addr]
        del s.peers[addr]
        if s.peers:
            s.revision = (s.revision + 1) & 0xffffffff
            self.roster(sid, s)
        else:
            del self.sessions[sid]

    def expire(self, now):
        for sid, s in list(self.sessions.items()):
            for addr, p in list(s.peers.items()):
                if now - p.seen >= 30:
                    self.remove(sid, s, addr)

    def refuse(self, addr, sid, nonce, code, key):
        if addr not in self.members and (addr in self.errors or len(self.errors) < 64):
            self.errors[addr] = pack(ERROR, sid, nonce, bytes([code]), key)

    def receive(self, dat, addr, now):
        msg = envelope(dat)
        if msg is None:
            return
        kind, sid, nonce, body = msg
        s = self.sessions.get(sid)
        nick = b''
        if kind == CREATE:
            if len(body) != 81 or not 1 <= body[32] <= 8:
                return
            key, cap = body[:32], body[32]
            name, nick = read_field(body[33:57]), read_field(body[57:], nick=True)
            if name is None or nick is None or unpack(dat, key) is None:
                return
            if s is not None and (s.creator != (addr, nonce) or not hmac.compare_digest(key, s.key)):
                # Valid new CREATE, but this ID is already in use.
                self.refuse(addr, sid, nonce, 8, key)
                return
            if s is None:
                if addr in self.members:
                    return
                if len(self.sessions) == MAX_SESSIONS:
                    self.refuse(addr, sid, nonce, 8, key)
                    return
                s = self.sessions[sid] = Session(key, name, cap, (addr, nonce))
        else:
            if s is None or kind not in (JOIN, FRAME, LEAVE, KEEP) or unpack(dat, s.key) is None:
                return
            if kind == JOIN:
                nick = read_field(body, nick=True)
                if nick is None:
                    return
            elif (kind == FRAME and not 1 <= len(body) < BODY) or (kind != FRAME and body):
                return
        p = s.peers.get(addr)
        if p is not None and (p.nonce != nonce or now - p.seen >= 30):
            return
        if kind in (CREATE, JOIN):
            if p is not None:
                p.seen = now
                self.roster(sid, s, p)
                return
            if addr in self.members:
                return
            if len(s.peers) >= s.cap:
                self.refuse(addr, sid, nonce, 3, s.key)
                return
            while any(m.slot == s.next_slot for m in s.peers.values()):
                s.next_slot = s.next_slot % 255 + 1
            s.peers[addr] = Member(nonce, s.next_slot, nick, now)
            s.next_slot = s.next_slot % 255 + 1
            self.members[addr] = sid
            self.errors.pop(addr, None)
            s.revision = (s.revision + 1) & 0xffffffff
            self.roster(sid, s)
        elif p is not None:
            p.seen = now
            if kind == LEAVE:
                self.remove(sid, s, addr)
            elif kind == KEEP:
                self.roster(sid, s, p)
            else:
                body = bytes([p.slot]) + body
                for q in s.peers.values():
                    if q is not p:
                        if len(q.frames) + bool(q.roster) == QUEUE:
                            q.frames.popleft()
                        q.frames.append(pack(FRAME, sid, q.nonce, body, s.key))

    def flush(self, send):
        """Return number consumed. send returns False only for temporary backpressure."""
        n = 0
        for addr, data in list(self.errors.items()):
            if send(data, addr) is False:
                return n
            del self.errors[addr]
            n += 1
        for s in self.sessions.values():
            for addr, p in s.peers.items():
                if p.roster:
                    if send(p.roster, addr) is False:
                        return n
                    p.roster = b''
                    n += 1
                for _ in range(min(8, len(p.frames))):
                    if send(p.frames[0], addr) is False:
                        return n
                    p.frames.popleft()
                    n += 1
        return n


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bind', default='0.0.0.0', help='IPv4 interface; prefer the LAN address')
    parser.add_argument('--port', type=int, default=47371)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error('port must be 1..65535')
    try:
        socket.inet_pton(socket.AF_INET, args.bind)
    except OSError:
        parser.error('--bind must be a numeric IPv4 address')
    relay = Relay()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((args.bind, args.port))
        sock.setblocking(False)
        print(f'VOL1 UDP {args.bind}:{args.port}', flush=True)

        def send(dat, addr):
            try:
                sock.sendto(dat, addr)
            except BlockingIOError:
                return False
            except OSError:
                pass  # UDP is lossy; do not retry permanent destination errors
            return True

        try:
            while True:
                readable, _, _ = select.select([sock], [], [], 0.05)
                now = time.monotonic()
                relay.expire(now)
                if readable:
                    for _ in range(64):
                        try:
                            dat, addr = sock.recvfrom(LIMIT + 1)
                        except BlockingIOError:
                            break
                        relay.receive(dat, addr, now)
                relay.flush(send)
        except KeyboardInterrupt:
            pass


if __name__ == '__main__':
    main()
