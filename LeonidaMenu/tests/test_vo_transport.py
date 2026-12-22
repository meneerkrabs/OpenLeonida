"""Offline VOL1 host tests: real menu adapter, real loader, Python relay, no sockets."""
import contextlib
import ctypes as C
import io
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

import test_viceonline_menu as legacy
from test_viceonline_menu import Menu, HOST_MODULES, HERE, SRC, ROOT

sys.path.insert(0, str(ROOT / 'mcp'))
from vo_relay_server import Relay, CREATE, JOIN, LEAVE, ROSTER, FRAME, KEEP, field, pack, token, unpack
from vo_test_peer import Player, make_frame, parse_frame

LOADER = ROOT / 'LeonidaLoader' / 'source'
SID = 123456
KEY = token(SID, b'secret')


def compile_c(dst, files, flags=()):
    p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC), '-I' + str(LOADER),
                        '-DVO_RELAY_FAKE_IO', *flags, *map(str, files), '-o', str(dst)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)


class Transport(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = Path(cls.tmp.name) / 'base.so'
        cls.copies = 0
        compile_c(cls.lib, [*HOST_MODULES, SRC / 'vo_net_loader.c', LOADER / 'vo_relay.c',
                           HERE / 'test_viceonline_menu.c', HERE / 'fx_host_stub.c', HERE / 'vo_bridge_host.c'],
                  ['-shared', '-fPIC', '-DOL_VO_RELAY', '-D__attribute__(x)='])

    def menu(self, nonce=SID):
        type(self).copies += 1
        p = self.lib.with_name(f'menu-{self.copies}.so')
        shutil.copyfile(self.lib, p)
        m = Menu(p)
        m.lib.vo_host_step.argtypes = [C.c_uint64]
        C.c_uint64.in_dll(m.lib, 'vo_host_random').value = nonce
        return m

    def setUp(self):
        self.now = 0
        self.relay = Relay()

    def pump(self, menus, rounds=1, drop=None, extra=None):
        for _ in range(rounds):
            self.now += 50
            self.relay.expire(self.now / 1000)
            for i, menu in menus.items():
                menu.tick(2)
                menu.lib.vo_host_step(self.now)
                for dat in menu.take():
                    if not drop or not drop(i, dat):
                        self.relay.receive(dat, ('fake', i), self.now / 1000)
            def deliver(dat, addr):
                if addr[1] in menus:
                    return bool(menus[addr[1]].give(dat))
                if extra is None:
                    raise AssertionError('no recipient for relay output')
                return extra(dat)

            self.relay.flush(deliver)

    def pair(self):
        """Fixture for the unchanged legacy behavior assertions below, not for legacy timings."""
        host, guest = self.menu(), self.menu(2)
        host.lib.viceonline_set_nick(b'Lucia')
        guest.lib.viceonline_set_nick(b'Jason')
        host.set_pos(100.0, 200.0, 30.0)
        guest.set_pos(-50.5, 75.25, 12.0)
        self.assertEqual(host.lib.viceonline_create(b'Vice trip', b'secret'), 1)
        self.pump({1: host}, 5)
        self.assertEqual(guest.lib.viceonline_join(SID, b'secret'), 1)
        return host, guest, lambda rounds=1: self.pump({1: host, 2: guest}, rounds * 5)

    def test_existing_behavior_assertions_with_loader_adapter(self):
        cases = ('chat_message_round_trips', 'event_ring_refuses_when_33_are_unconfirmed',
                 'out_of_range_position_is_not_taken', 'bring_player_here_and_the_answer',
                 'teleport_to_player_uses_the_partners_last_position', 'map_blip_natives',
                 'blip_falls_back_to_the_plain_style_when_the_game_returns_zero', 'name_tag_request')
        for name in cases:
            with self.subTest(case=name):
                self.setUp()
                getattr(legacy.ViceOnline, 'test_' + name)(self)
        print(f'legacy behavior assertions over the loader adapter: {len(cases)} cases', flush=True)

    def test_menu_options_async_open_chat_positions_teleport_and_leave(self):
        host, guest = self.menu(), self.menu(654321)
        # Existing menu rows stay in place; the two new rows are at the end of the options page.
        last = host.lib.viceonline_menu_count(144) - 1
        columns = [C.c_int() for _ in range(8)]
        label, text = C.create_string_buffer(160), C.create_string_buffer(160)
        self.assertEqual(host.lib.probe_row(144, last - 1, *map(C.byref, columns[:4]), label,
                                            *map(C.byref, columns[4:]), text), 1)
        self.assertEqual((label.value, text.value), (b'Relay address', b'192.168.178.13:47371'))
        for address, expected in [(b'192.168.1.3:0', b'192.168.178.13:47371'), (b'192.168.1.3:12345', b'192.168.1.3:12345')]:
            self.assertEqual(host.lib.viceonline_menu_enqueue(144, 57, 107), 1)
            host.tick()
            host.lib.osk_host_type(address, 1)
            host.tick()
            self.assertEqual(host.text('g_voRelayEndpoint', 22), expected.decode())
        host.lib.viceonline_set_nick(b'Lucia')
        guest.lib.viceonline_set_nick(b'Jason')
        guest.set_pos(-50.5, 75.25, 12.0)
        self.assertEqual(host.lib.viceonline_create(b'Vice trip', b'secret'), 1)
        host.tick(3)
        self.assertEqual(host.u32('g_voSessionId').value, 0)
        self.assertEqual(host.lib.vo_host_password_bytes(), 6)
        self.pump({1: host}, 5)
        self.assertEqual(host.lib.vo_host_password_bytes(), 0)
        self.assertEqual(host.u32('g_voSessionId').value, SID)
        self.assertEqual(C.c_uint16.in_dll(host.lib, 'vo_host_port').value, 12345)
        self.assertEqual(bytes((C.c_uint8 * 4).in_dll(host.lib, 'vo_host_ip')), b'\xc0\xa8\x01\x03')
        self.assertEqual(guest.lib.viceonline_join(SID, b'secret'), 1)
        self.pump({1: host, 2: guest}, 12)
        self.assertEqual(host.text('g_voPeerNick', 24), 'Jason')
        self.assertEqual(guest.text('g_voPeerNick', 24), 'Lucia')
        self.assertEqual(host.floats('g_voPeerPos'), [-50.5, 75.25, 12.0])
        self.assertTrue(host.lib.viceonline_menu_action(144, 57, 1))
        self.assertEqual(host.teleport(), [-50.5, 75.25, 12.0])
        self.assertEqual(host.lib.viceonline_chat(b'Hello Jason'), 1)
        dropped = []

        def drop(i, dat):
            if i == 1 and dat[4] == FRAME and not dropped:
                dropped.append(dat)
                return True
            return False

        self.pump({1: host, 2: guest}, 9, drop=drop)
        self.assertEqual(len(dropped), 1)
        self.assertIn('Lucia: Hello Jason', guest.note())
        guest.lib.viceonline_leave()
        self.pump({1: host, 2: guest}, 5)
        self.assertEqual(len(self.relay.sessions[SID].peers), 1)
        self.assertEqual(guest.text('g_voTextStatus'), 'Offline')
        self.assertEqual(C.c_uint.in_dll(guest.lib, 'vo_host_closes').value, 1)

    def test_no_helper(self):
        host = self.menu()
        host.lib.viceonline_create(b'test', b'secret')
        host.tick(305)
        self.assertEqual(host.text('g_voTextStatus'), 'Helper not running')
        self.assertEqual(host.lib.vo_host_password_bytes(), 0)
        self.assertEqual(host.take(), [])

    def test_wrong_password_times_out_and_full_is_authenticated(self):
        host, wrong, guest, full = self.menu(), self.menu(2), self.menu(3), self.menu(4)
        host.lib.viceonline_create(b'test', b'secret')
        self.pump({1: host}, 5)
        wrong.lib.viceonline_join(SID, b'wrong')
        guest.lib.viceonline_join(SID, b'secret')
        self.pump({1: host, 2: wrong, 3: guest}, 10)
        full.lib.viceonline_join(SID, b'secret')
        self.pump({1: host, 2: wrong, 3: guest, 4: full}, 102)
        self.assertEqual(wrong.text('g_voTextStatus'), 'Timed out')
        self.assertEqual(full.text('g_voTextStatus'), 'Session is full')
        self.assertEqual(len(self.relay.sessions[SID].peers), 2)

    def test_scripted_player_against_real_menu(self):
        host = self.menu()
        host.lib.viceonline_create(b'test', b'secret')
        self.pump({1: host}, 5)
        player = Player((11.5, -12.0, 20.25), [b'scripted line', b'position sent'])
        player.boot = 0x1234abcd
        # Rebuild the events for the deterministic boot used in this transcript.
        from vo_test_peer import chat_event
        player.lines = [chat_event(player.boot, i, msg) for i, msg in enumerate((b'scripted line', b'position sent'), 1)]
        peer_slot = 0

        def consume(dat):
            nonlocal peer_slot
            kind, _, _, body = unpack(dat, KEY)
            if kind == ROSTER:
                peer_slot = body[4]
            elif kind == FRAME:
                player.receive(body[1:], self.now / 1000)

        self.relay.receive(pack(JOIN, SID, 3, field('Script'), KEY), ('fake', 2), self.now / 1000)
        transcript = io.StringIO()
        with contextlib.redirect_stdout(transcript):
            for _ in range(20):
                if peer_slot:
                    frame = player.frame(self.now / 1000)
                    self.relay.receive(pack(FRAME, SID, 3, frame, KEY), ('fake', 2), self.now / 1000)
                self.pump({1: host}, extra=consume)
            self.assertEqual(host.lib.viceonline_chat(b'Hello script'), 1)
            for _ in range(7):
                frame = player.frame(self.now / 1000)
                self.relay.receive(pack(FRAME, SID, 3, frame, KEY), ('fake', 2), self.now / 1000)
                self.pump({1: host}, extra=consume)
        self.assertEqual(host.text('g_voPeerNick', 24), 'Script')
        self.assertEqual(host.floats('g_voPeerPos'), [11.5, -12.0, 20.25])
        self.assertEqual(player.acked, 2)
        self.assertIn('Hello script', transcript.getvalue())
        self.assertIn('Chat acknowledged: 2/2', transcript.getvalue())
        raw = make_frame(1, 2, 3, (4, 5, 6))
        self.assertEqual(parse_frame(raw)[-1], [4, 5, 6])
        self.assertIsNone(parse_frame(raw[:-1] + b'X'))


class RelayWorker(unittest.TestCase):
    def test_loader_packet_vectors(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            worker = path / 'worker'
            compile_c(worker, [LOADER / 'vo_relay.c', HERE / 'vo_relay_worker.c'])
            bodies = [(CREATE, KEY + b'\x02' + field('Session') + field('Host')),
                      (ROSTER, struct.pack('<IBB', 1, 1, 2) + b'\x01' + field('Host') + b'\x02' + field('Guest')),
                      (FRAME, b'\x02in!'), (FRAME, b'out'), (KEEP, b''), (LEAVE, b'')]
            paths = [path / f'packet-{i}' for i in range(len(bodies))]
            for dest, (kind, body) in zip(paths, bodies):
                dest.write_bytes(pack(kind, SID, SID, body, KEY))
            p = subprocess.run([str(worker), *map(str, paths)], capture_output=True, text=True, timeout=10)
            self.assertEqual(p.returncode, 0, p.stderr)
            print(p.stdout.strip(), flush=True)

    def test_embedded_mcp_status_and_list_budget(self):
        with tempfile.TemporaryDirectory() as tmp:
            lib = Path(tmp) / 'mcp.so'
            files = [SRC / name for name in ('mcp_protocol.c', 'mcp_vo.c', 'vo_net_loader.c', 'menu_lifecycle.c',
                                             'savedloc.c', 'osk.c', 'mcp_savedloc.c')]
            compile_c(lib, [*files, HERE / 'mcp_host_stub.c', HERE / 'fs_client_stub.c'],
                      ['-shared', '-fPIC', '-DOL_VO_RELAY', '-Wno-missing-field-initializers'])
            dispatch = C.CDLL(str(lib)).ol_mcp_dispatch
            dispatch.argtypes = [C.c_char_p, C.c_char_p, C.c_uint]
            out = C.create_string_buffer(4096)

            def rpc(method, params):
                req = dict(jsonrpc='2.0', id='A' * 78, method=method, params=params)
                n = dispatch(json.dumps(req).encode(), out, len(out))
                self.assertEqual(n, len(out.value))
                self.assertGreater(n, 0)
                return n, json.loads(out.value)['result']

            n, listing = rpc('tools/list', {})
            self.assertLess(n, 4000)
            self.assertEqual([x['name'] for x in listing['tools']].count('vo_status'), 1)
            _, result = rpc('tools/call', {'name': 'vo_status', 'arguments': {}})
            self.assertTrue(result['content'][0]['text'].startswith('state=idle session_id=0 roster_count=0 error=0'))
            lib_ = C.CDLL(str(lib))
            g = lambda t, n: t.in_dll(lib_, n)                       # exact symbol: no ctypes fuzzy lookup
            kind, req_id, req_n, busy, last = (g(C.c_int, n) for n in ('ol_host_vo_req_kind', 'ol_host_vo_req_id', 'ol_host_vo_req_n', 'ol_host_vo_busy', 'ol_host_vo_result'))
            seen = lambda _k: (kind.value, req_id.value, g(C.c_char * 24, 'ol_host_vo_req_a').value, g(C.c_char * 96, 'ol_host_vo_req_b').value)
            self.assertIn(' last=0', result['content'][0]['text'])
            self.assertEqual([x['name'] for x in listing['tools']].count('vo_session'), 1)
            _, result = rpc('tools/call', {'name': 'vo_status', 'arguments': {'secret': 'bad'}})
            self.assertTrue(result['isError'])
            for bad in ({}, {'op': 'create', 'name': 'x'}, {'op': 'join', 'id': 0, 'password': 'p'},
                        {'op': 'create', 'name': 'x', 'password': 'a\\nb'}, {'op': 'chat', 'text': ''}):
                _, result = rpc('tools/call', {'name': 'vo_session', 'arguments': bad})
                self.assertTrue(result['isError'], bad)
            self.assertEqual(req_n.value, 0)
            _, result = rpc('tools/call', {'name': 'vo_session', 'arguments': {'op': 'create', 'name': 'Ship', 'password': 'geheim'}})
            self.assertEqual(result['content'][0]['text'], 'queued=1 op=create')
            self.assertEqual(seen('k'), (1, 0, b'Ship', b'geheim'))
            _, result = rpc('tools/call', {'name': 'vo_session', 'arguments': {'op': 'join', 'id': 4711, 'password': 'pw'}})
            self.assertEqual(seen('k'), (2, 4711, b'', b'pw'))
            _, result = rpc('tools/call', {'name': 'vo_session', 'arguments': {'op': 'leave'}})
            self.assertEqual(kind.value, 3)
            _, result = rpc('tools/call', {'name': 'vo_session', 'arguments': {'op': 'chat', 'text': 'ahoy'}})
            self.assertEqual(seen('k'), (4, 0, b'', b'ahoy'))
            last.value = -1
            _, result = rpc('tools/call', {'name': 'vo_status', 'arguments': {}})
            self.assertIn(' last=-1', result['content'][0]['text'])
            busy.value = 1
            _, result = rpc('tools/call', {'name': 'vo_session', 'arguments': {'op': 'leave'}})
            self.assertEqual(result['content'][0]['text'], 'queued=0 op=leave')
            print(f'embedded tools/list: {n} bytes (80-byte JSON-RPC ID)', flush=True)
