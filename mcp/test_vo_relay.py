import contextlib
import io
import unittest
from unittest.mock import patch
from vo_relay_server import Relay, CREATE, JOIN, LEAVE, ROSTER, FRAME, KEEP, ERROR, pack, unpack, token, field

SID = 123456
KEY = token(SID, b'secret')


class RelayTest(unittest.TestCase):
    def setUp(self):
        self.relay = Relay()

    def send(self, kind, i=1, body=b'', key=KEY, now: float = 0):
        dat = pack(kind, SID, i, body, key)
        assert dat is not None
        self.relay.receive(dat, ('host', i), now)

    def drain(self):
        out = []
        while self.relay.flush(lambda msg, addr: out.append((addr[1], unpack(msg, KEY)))):
            pass
        return out

    def create(self, cap=8):
        self.send(CREATE, body=KEY + bytes([cap]) + field('Session') + field('Host'))

    def join(self, i=2, **kw):
        self.send(JOIN, i, field(f'Peer {i}'), **kw)

    def test_create_idempotent(self):
        self.create()
        self.create()
        (addr, (kind, sid, nonce, body)), = self.drain()
        self.assertEqual((addr, kind, sid, nonce), (1, ROSTER, SID, 1))
        self.assertEqual(body[4:], b'\x01\x01\x01' + field('Host'))
        self.assertEqual(self.relay.sessions[SID].name, b'Session')

    def test_wrong_password_and_tamper_are_silent(self):
        self.create()
        self.drain()
        self.join(key=token(SID, b'wrong'))
        msg = bytearray(pack(JOIN, SID, 2, field('Peer'), KEY))
        msg[-1] ^= 1
        self.relay.receive(msg, ('host', 2), 0)
        self.assertEqual(self.drain(), [])
        self.assertEqual(len(self.relay.sessions[SID].peers), 1)

    def test_full_session(self):
        self.create()
        for i in range(2, 10):
            self.join(i)
        self.assertIn((9, (ERROR, SID, 9, b'\x03')), self.drain())
        self.assertEqual(len(self.relay.sessions[SID].peers), 8)

    def test_expiry_and_leave(self):
        self.create()
        self.join(now=1)
        self.drain()
        self.relay.expire(29.999)
        self.assertEqual(len(self.relay.sessions[SID].peers), 2)
        self.relay.expire(30)
        (addr, (kind, _, _, body)), = self.drain()
        self.assertEqual((addr, kind, body[4:]), (2, ROSTER, b'\x02\x01\x02' + field('Peer 2')))
        self.send(LEAVE, 2, now=30)
        self.assertNotIn(SID, self.relay.sessions)

    def test_oversize_and_wrong_endpoint(self):
        self.create()
        self.join()
        self.drain()
        self.assertIsNone(pack(FRAME, SID, 1, bytes(992), KEY))
        good = pack(FRAME, SID, 1, bytes(990), KEY)
        self.relay.receive(good + b'xx', ('host', 1), 0)
        self.relay.receive(good, ('wrong', 1), 0)
        self.assertEqual(self.drain(), [])

    def test_opaque_relay_and_keep(self):
        self.create()
        self.join()
        self.drain()
        self.send(FRAME, body=b'\xff\0data')
        self.send(FRAME, 2, b'back')
        self.assertCountEqual(self.drain(), [(2, (FRAME, SID, 2, b'\x01\xff\0data')),
                                             (1, (FRAME, SID, 1, b'\x02back'))])
        self.send(KEEP, now=29)
        self.relay.expire(30)
        self.assertEqual(list(self.relay.sessions[SID].peers), [('host', 1)])

    def test_bounded_queue_and_backpressure(self):
        self.create()
        self.join()
        for i in range(100):
            self.send(FRAME, body=bytes([i]))
        self.assertEqual(self.relay.flush(lambda *_: False), 0)
        out = [body for addr, (kind, _, _, body) in self.drain() if addr == 2 and kind == FRAME]
        self.assertEqual(len(out), 63)
        self.assertEqual(out[-1], b'\x01c')

    def test_scripted_peer_loop_without_sockets(self):
        from vo_test_peer import Player, make_frame, play

        self.create(2)
        self.drain()
        guest = ('host', 2)
        relay = self.relay
        now, seq = 0.0, 0
        inbound, kinds = [], []

        class FakeSocket:
            def send(self, dat):
                kinds.append(unpack(dat, KEY)[0])
                relay.receive(dat, guest, now)

            def recv(self, cap):
                if inbound:
                    return inbound.pop(0)[:cap]
                raise BlockingIOError

        sock = FakeSocket()

        def select_step(*_):
            nonlocal now, seq
            now += 0.025
            seq += 1
            self.send(FRAME, body=make_frame(1, seq, seq, (1, 2, 3)), now=now)
            relay.flush(lambda data, addr: inbound.append(data) if addr == guest else None)
            return ([sock] if inbound else [], [], [])

        log = io.StringIO()
        with patch('vo_test_peer.select.select', select_step), patch('vo_test_peer.time.monotonic', lambda: now), contextlib.redirect_stdout(log):
            play(sock, SID, KEY, field('Script'), Player((9, 8, 7), [b'hello']), 2.4)
        self.assertEqual(kinds[0], JOIN)
        self.assertIn(KEEP, kinds)
        self.assertIn(FRAME, kinds)
        self.assertEqual(kinds[-1], LEAVE)
        self.assertIn('pos=[1.0, 2.0, 3.0]', log.getvalue())
        self.assertEqual(len(relay.sessions[SID].peers), 1)
