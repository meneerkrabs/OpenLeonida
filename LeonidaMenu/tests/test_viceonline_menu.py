"""ViceOnline Menu (Leonida v0.6 p67 + p31): rows against the v0.6 dump, the v0.6 wire formats against an
independent Python model, and two menu instances talking over the in-memory transport (tests/vo_net_mem.c).

No socket is opened and no server is contacted anywhere in this file."""
import ctypes
import json
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ROOT = HERE.parent.parent
ROWS = json.loads((HERE / 'data' / 'viceonline_v06_rows.json').read_text())
V06_TO_PORT = {67: 143, 31: 144}
MODULE = [SRC / 'viceonline_menu.c', SRC / 'vo_wire.c', SRC / 'tables' / 'menu_viceonline.c']
HOST_MODULES = MODULE + [SRC / 'loose_rows.c', SRC / 'weapon_inventory2.c']
CLANG = Path('/opt/homebrew/opt/llvm@23/bin/clang')

LAYOUT, REC, EV = 0x1A48014C, 0x178, 0x40
SPEED, BLIP_ADD, BLIP_MOVE, BLIP_REMOVE = 0x6F64340, 0x7112F00, 0x7114910, 0x7113D60


def fnv(data, h=0x811C9DC5):
    for b in data:
        h = ((h ^ b) * 0x1000193) & 0xFFFFFFFF
    return h


def f32(value):
    return struct.unpack('<f', struct.pack('<f', value))[0]


def model_record(boot, seq, clock, echo, hold, flags, ack, pos, vel, heading):
    """The v0.6 record as FUN_00188c7a writes it: header, pose block, zeros, FNV-1a with a zero checksum field."""
    rec = bytearray(REC)
    struct.pack_into('<IIIIIHHI', rec, 0, LAYOUT, boot, seq, clock, echo, hold, flags, ack)
    struct.pack_into('<3f3ff', rec, 0x20, *pos, *vel, heading)
    struct.pack_into('<I', rec, 0x1C, fnv(bytes(rec)))
    return bytes(rec)


def model_event(boot, seq, kind, payload):
    """The v0.6 event as FUN_001843a2 / FUN_0018491a write it."""
    ev = bytearray(EV)
    struct.pack_into('<HHB', ev, 0, seq, kind, len(payload))
    ev[8:8 + len(payload)] = payload
    h = fnv(bytes(ev[8:8 + len(payload)]), fnv(bytes(ev[:6]), fnv(struct.pack('<I', boot))))
    struct.pack_into('<H', ev, 6, (h ^ h >> 16) & 0xFFFF)
    return bytes(ev)


class Call(ctypes.Structure):
    _fields_ = [('handler', ctypes.c_uint64), ('slots', ctypes.c_int), ('args', ctypes.c_uint64 * 12)]


class State(ctypes.Structure):
    _fields_ = [('boot', ctypes.c_uint32), ('seq', ctypes.c_uint32), ('clock', ctypes.c_uint32), ('echo', ctypes.c_uint32),
                ('hold', ctypes.c_uint16), ('flags', ctypes.c_uint16), ('ack', ctypes.c_uint32),
                ('pos', ctypes.c_float * 3), ('vel', ctypes.c_float * 3), ('heading', ctypes.c_float),
                ('waypoint', ctypes.c_uint16), ('version', ctypes.c_uint16), ('fps', ctypes.c_uint8)]


class Menu:
    """One loaded copy of the module = one console."""

    def __init__(self, lib_path):
        self.lib = ctypes.CDLL(str(lib_path))
        lib = self.lib
        lib.viceonline_create.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
        lib.viceonline_join.argtypes = [ctypes.c_uint32, ctypes.c_char_p]
        lib.viceonline_chat.argtypes = [ctypes.c_char_p]
        lib.viceonline_set_nick.argtypes = [ctypes.c_char_p]
        lib.viceonline_menu_action.argtypes = [ctypes.c_int32, ctypes.c_uint8, ctypes.c_int32]
        lib.viceonline_menu_action.restype = ctypes.c_bool
        lib.viceonline_menu_title.restype = ctypes.c_char_p
        lib.vo_mem_take.argtypes = [ctypes.c_char_p, ctypes.c_uint32]
        lib.vo_mem_give.argtypes = [ctypes.c_char_p, ctypes.c_uint32]
        lib.osk_host_type.argtypes = [ctypes.c_char_p, ctypes.c_int]
        lib.vo_fnv.argtypes = [ctypes.c_uint32, ctypes.c_char_p, ctypes.c_uint32]
        lib.vo_fnv.restype = ctypes.c_uint32
        lib.vo_event_build.argtypes = [ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint16, ctypes.c_uint16, ctypes.c_char_p, ctypes.c_uint32]
        lib.vo_event_ok.argtypes = [ctypes.c_uint32, ctypes.c_char_p]

    def i32(self, name): return ctypes.c_int32.in_dll(self.lib, name)
    def u32(self, name): return ctypes.c_uint32.in_dll(self.lib, name)
    def text(self, name, size=64): return (ctypes.c_char * size).in_dll(self.lib, name).value.decode()
    def floats(self, name): return [f for f in (ctypes.c_float * 3).in_dll(self.lib, name)]
    def note(self): return self.text('g_voNote', 112)
    def tick(self, n=1):
        for _ in range(n):
            self.lib.viceonline_menu_tick()

    def set_pos(self, x, y, z):
        pos = (ctypes.c_float * 3).in_dll(self.lib, 'fx_host_player_pos')
        pos[0], pos[1], pos[2] = x, y, z

    def calls(self, handler=None):
        n = ctypes.c_int.in_dll(self.lib, 'fx_host_count').value
        arr = (Call * 256).in_dll(self.lib, 'fx_host_calls')
        out = [(arr[i].handler, arr[i].slots, list(arr[i].args[:arr[i].slots])) for i in range(n)]
        return [c for c in out if handler is None or c[0] == handler]

    def clear_calls(self): ctypes.c_int.in_dll(self.lib, 'fx_host_count').value = 0

    def rule(self, handler, value):
        """Scripts the result of one native (lane 0)."""
        n = ctypes.c_int.in_dll(self.lib, 'fx_host_rules')
        (ctypes.c_uint64 * 16).in_dll(self.lib, 'fx_host_rule_handler')[n.value] = handler
        ((ctypes.c_uint64 * 4) * 16).in_dll(self.lib, 'fx_host_rule_result')[n.value][0] = value
        n.value += 1

    def take(self):
        frames, buf = [], ctypes.create_string_buffer(1024)
        while True:
            n = self.lib.vo_mem_take(buf, 1024)
            if n <= 0:
                return frames
            frames.append(buf.raw[:n])

    def give(self, frame): return self.lib.vo_mem_give(frame, len(frame))

    def teleport(self):
        out = (ctypes.c_float * 3)()
        return [f for f in out] if self.lib.viceonline_take_teleport(out) else None


def build(tmp, extra=()):
    lib = Path(tmp) / 'viceonline.so'
    run = subprocess.run(['cc', '-shared', '-fPIC', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=',
                          '-I', str(SRC), *map(str, HOST_MODULES), str(HERE / 'test_viceonline_menu.c'),
                          str(HERE / 'vo_net_mem.c'), str(HERE / 'fx_host_stub.c'), *extra, '-o', str(lib)],
                         capture_output=True, text=True, timeout=60)
    if run.returncode:
        raise AssertionError(run.stderr)
    return lib


class ViceOnline(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.lib = build(cls.tmp.name)
        cls.copies = 0

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def menu(self):
        """A fresh, independent instance: dlopen of a new file name gives new globals."""
        type(self).copies += 1
        path = Path(self.tmp.name) / f'instance{self.copies}.so'
        shutil.copy(self.lib, path)
        return Menu(path)

    def pair(self, drop=lambda side, index, frame: False):
        """Host and guest, connected; returns (host, guest, pump)."""
        a, b = self.menu(), self.menu()
        a.lib.viceonline_set_nick(b'Lucia')
        b.lib.viceonline_set_nick(b'Jason')
        ctypes.c_uint32.in_dll(a.lib, 'vo_mem_new_id').value = 31337
        (ctypes.c_char * 24).in_dll(a.lib, 'vo_mem_peer').value = b'Jason'
        (ctypes.c_char * 24).in_dll(b.lib, 'vo_mem_peer').value = b'Lucia'
        a.set_pos(100.0, 200.0, 30.0)
        b.set_pos(-50.5, 75.25, 12.0)
        self.assertEqual(a.lib.viceonline_create(b'Vice trip', b'secret'), 1)
        a.tick()
        self.assertEqual(a.u32('g_voSessionId').value, 31337)
        self.assertEqual(b.lib.viceonline_join(31337, b'secret'), 1)
        counter = {'a': 0, 'b': 0}

        def pump(rounds=1):
            for _ in range(rounds):
                a.tick()
                b.tick()
                for side, src, dst in (('a', a, b), ('b', b, a)):
                    for frame in src.take():
                        counter[side] += 1
                        if not drop(side, counter[side], frame):
                            dst.give(frame)
        return a, b, pump

    # ---- rows ---------------------------------------------------------------------------------------------
    def test_rows_match_the_v06_dump_in_order(self):
        m = self.menu()
        got = []
        for v06_page in (31, 67):
            page = V06_TO_PORT[v06_page]
            count = m.lib.viceonline_menu_count(page)
            for row in range(count):
                v = [ctypes.c_int() for _ in range(8)]
                label, text = ctypes.create_string_buffer(160), ctypes.create_string_buffer(160)
                self.assertEqual(m.lib.probe_row(page, row, *map(ctypes.byref, v[:4]), label, *map(ctypes.byref, v[4:8]), text), 1)
                got.append({'page': v06_page, 'type': v[0].value, 'action': v[2].value, 'arg': v[3].value, 'label': label.value.decode()})
        want = [{k: r[k] for k in ('page', 'type', 'action', 'arg', 'label')} for r in ROWS]
        self.assertEqual(len(want), 43)
        self.assertEqual(got, want)

    def test_pages_titles_and_links(self):
        m = self.menu()
        self.assertEqual([m.lib.viceonline_menu_count(p) for p in (143, 144, 145, 146, 31, 67)], [23, 20, 5, 0, 0, 0])
        self.assertEqual([m.lib.viceonline_menu_page(p) for p in (142, 143, 144, 145, 146)], [0, 1, 1, 1, 0])
        self.assertEqual(m.lib.viceonline_menu_title(143), b'ViceOnline Menu')
        self.assertEqual(m.lib.viceonline_menu_title(144), b'Session options')
        self.assertEqual(m.lib.viceonline_menu_title(145), b'!!!READ THIS!!!')
        links = {}
        for page in (143, 144):
            for row in range(m.lib.viceonline_menu_count(page)):
                v = [ctypes.c_int() for _ in range(8)]
                label, text = ctypes.create_string_buffer(160), ctypes.create_string_buffer(160)
                m.lib.probe_row(page, row, *map(ctypes.byref, v[:4]), label, *map(ctypes.byref, v[4:8]), text)
                if v[0].value == 1:
                    links[label.value.decode()] = v[1].value
        self.assertEqual(links, {'!!!READ THIS!!!': 145, 'Session options': 144})
        # every read-only row carries a text pointer: the row renderer appends item.text without a null check
        for page in (143, 144, 145):
            self.assertTrue(143 <= page <= 148)
            for row in range(m.lib.viceonline_menu_count(page)):
                self.assertEqual(m.lib.probe_text_ok(page, row), 1, (page, row))
        v = [ctypes.c_int() for _ in range(8)]
        label, text = ctypes.create_string_buffer(200), ctypes.create_string_buffer(160)
        m.lib.probe_row(145, 3, *map(ctypes.byref, v[:4]), label, *map(ctypes.byref, v[4:8]), text)
        self.assertEqual((v[0].value, label.value), (5, b'Do not post bugs or ideas about ViceOnline.'))

    def test_slider_range_and_defaults_are_the_v06_values(self):
        m = self.menu()
        rows = {}
        for row in range(20):
            v = [ctypes.c_int() for _ in range(8)]
            label, text = ctypes.create_string_buffer(160), ctypes.create_string_buffer(160)
            m.lib.probe_row(144, row, *map(ctypes.byref, v[:4]), label, *map(ctypes.byref, v[4:8]), text)
            rows[label.value.decode()] = (v[0].value, v[4].value, v[5].value, v[6].value, v[7].value)
        self.assertEqual(rows['Shared world up to (m)'], (3, 100, 1000, 50, 500))
        defaults = {'Host the world': 1, 'Sync area (peds + traffic)': 1, 'Friendly fire': 0, 'Accept teleport requests': 1,
                    'Show name tag': 1, 'Show map blip': 1, 'Share waypoint': 1, 'Status bar (top of the screen)': 1,
                    'Debug overlay': 0, 'Sync engine (set by the session)': 0}
        for label, value in defaults.items():
            self.assertEqual(rows[label][0], 2, label)
            self.assertEqual(rows[label][4], value, label)
        # every toggle writes its own global
        for row, (label, r) in enumerate(rows.items()):
            if r[0] == 2:
                self.assertEqual(m.lib.probe_toggle(144, row, 7), 7, label)
        seen = [m.i32(n).value for n in ('g_voHostWorld', 'g_voSyncArea', 'g_voFriendlyFire', 'g_voAcceptTeleport', 'g_voNameTag',
                                         'g_voMapBlip', 'g_voShareWaypoint', 'g_voStatusBar', 'g_voDebugOverlay', 'g_voSyncEngine')]
        self.assertEqual(seen, [7] * 10)

    def test_idle_texts_are_the_v06_initial_texts(self):
        m = self.menu()
        m.tick()
        self.assertEqual(m.text('g_voTextStatus'), 'Offline')
        self.assertEqual([m.text(n) for n in ('g_voTextNick', 'g_voTextHost', 'g_voTextId', 'g_voTextName')], ['-'] * 4)
        self.assertEqual(m.text('g_voTextPartner', 48), 'off')
        v = [ctypes.c_int() for _ in range(8)]
        label, text = ctypes.create_string_buffer(160), ctypes.create_string_buffer(160)
        m.lib.probe_row(143, 21, *map(ctypes.byref, v[:4]), label, *map(ctypes.byref, v[4:8]), text)
        self.assertEqual((label.value, text.value), (b'Sessions are not listed', b'ID + password only'))
        m.lib.probe_row(143, 22, *map(ctypes.byref, v[:4]), label, *map(ctypes.byref, v[4:8]), text)
        self.assertEqual(text.value, b'visible to players in your session')

    def test_action_is_claimed_only_for_these_pages_and_arguments(self):
        m = self.menu()
        for page, args in ((143, (4, 100, 101, 103, 105, 106)), (144, (1, 2))):
            for arg in args:
                self.assertTrue(m.lib.viceonline_menu_action(page, 57, arg), arg)
        for page, action, arg in ((143, 57, 1), (144, 57, 100), (145, 57, 100), (143, 57, 3),
                                  (143, 57, 102), (143, 58, 1), (84, 57, 1), (31, 57, 101)):
            self.assertFalse(m.lib.viceonline_menu_action(page, action, arg), (page, action, arg))

    def test_pad_queue_runs_on_script_tick(self):
        m = self.menu()
        fail = m.i32('fx_host_fail')
        self.assertEqual(m.lib.viceonline_menu_enqueue(143, 57, 4), 1)
        self.assertEqual(m.lib.viceonline_menu_enqueue(143, 57, 4), 0)
        self.assertEqual(fail.value, 0)
        m.tick()
        self.assertEqual(fail.value, 1)
        m.tick()
        self.assertEqual(fail.value, 1)

    def test_keyboard_does_not_open_when_another_owner_is_busy(self):
        m = self.menu()
        m.lib.viceonline_set_osk_blocked(1)
        self.assertEqual(m.lib.viceonline_effects_action(143, 57, 100), 0)
        self.assertEqual(m.i32('osk_host_opens').value, 0)
        m.lib.viceonline_set_osk_blocked(0)
        self.assertEqual(m.lib.viceonline_effects_action(143, 57, 100), 1)
        self.assertEqual(m.i32('osk_host_opens').value, 1)

    def test_explicit_console_name(self):
        m = self.menu()
        m.lib.viceonline_set_nick(b'Previous')
        m.i32('vo_test_user').value = 1
        m.tick()
        self.assertEqual(m.i32('vo_test_probes').value, 0)
        self.assertEqual(m.lib.viceonline_menu_enqueue(143, 57, 4), 1)
        self.assertEqual(m.i32('vo_test_probes').value, 0)
        m.lib.viceonline_menu_tick()
        self.assertEqual(m.text('g_voTextNick'), 'AB')
        self.assertEqual(m.i32('vo_test_probes').value, 1)
        for mode in (2, 3):
            m.i32('vo_test_user').value = mode
            self.assertEqual(m.lib.viceonline_effects_action(143, 57, 4), 0)
            m.tick()
            self.assertEqual(m.text('g_voTextNick'), 'AB')
        self.assertEqual(m.i32('vo_test_probes').value, 3)

    def test_unavailable_console_name_does_not_clear_nickname(self):
        m = self.menu()
        self.assertEqual(m.lib.viceonline_set_nick(b'Lucia'), 1)
        self.assertEqual(m.lib.viceonline_effects_action(143, 57, 4), 0)
        m.tick()
        self.assertEqual(m.text('g_voTextNick'), 'Lucia')

    def test_invalid_peer_position_does_not_publish_a_blip_or_teleport(self):
        a, b, pump = self.pair()
        a.set_pos(25000.0, 0.0, 0.0)
        pump(4)
        self.assertEqual(b.i32('g_voPeerHere').value, 1)
        self.assertEqual(b.calls(BLIP_ADD), [])
        self.assertEqual(b.lib.viceonline_effects_action(144, 57, 1), 0)
        self.assertIsNone(b.teleport())

    def test_leaving_discards_unconsumed_teleport(self):
        a, b, pump = self.pair()
        pump(4)
        self.assertEqual(a.lib.viceonline_effects_action(144, 57, 1), 1)
        a.lib.viceonline_leave()
        self.assertIsNone(a.teleport())

    # ---- wire formats -------------------------------------------------------------------------------------
    def test_sizes_and_fnv(self):
        m = self.menu()
        self.assertEqual(m.lib.probe_sizes(), REC * 1000 + EV)
        self.assertEqual(m.lib.vo_fnv(0x811C9DC5, b'v0.6', 4), fnv(b'v0.6'))
        self.assertEqual(fnv(b''), 0x811C9DC5)

    def test_record_bytes_equal_the_python_model(self):
        m = self.menu()
        st = State(0xC0FFEE11, 7, 123456, 99, 12, 1 | 8, 0xEE110003, (ctypes.c_float * 3)(1.5, -2.25, 30.0),
                   (ctypes.c_float * 3)(0.5, 0.25, -0.125), 0.75)
        rec = ctypes.create_string_buffer(REC)
        m.lib.vo_record_build(rec, ctypes.byref(st))
        want = model_record(0xC0FFEE11, 7, 123456, 99, 12, 9, 0xEE110003, (1.5, -2.25, 30.0), (0.5, 0.25, -0.125), 0.75)
        self.assertEqual(rec.raw, want)
        self.assertEqual(struct.unpack_from('<I', rec.raw, 0)[0], LAYOUT)
        self.assertEqual(rec.raw[0x3C:], bytes(REC - 0x3C))
        back = State()
        self.assertEqual(m.lib.vo_record_parse(rec, ctypes.byref(back)), 1)
        self.assertEqual((back.boot, back.seq, back.clock, back.echo, back.hold, back.flags, back.ack), (0xC0FFEE11, 7, 123456, 99, 12, 9, 0xEE110003))
        self.assertEqual(list(back.pos), [1.5, -2.25, 30.0])
        for offset in (0x00, 0x09, 0x1C, 0x21, 0x100, 0x177):
            bad = bytearray(rec.raw)
            bad[offset] ^= 0x40
            self.assertEqual(m.lib.vo_record_parse(bytes(bad), ctypes.byref(back)), 0, hex(offset))

    def test_event_bytes_equal_the_python_model(self):
        m = self.menu()
        ev = ctypes.create_string_buffer(EV)
        for seq, kind, payload in ((1, 0x730, b'hello Vice City'), (0xFFFF, 0x720, struct.pack('<4f', 1.0, 2.0, 3.0, 0.0)),
                                   (9, 0x711, b''), (10, 0x730, bytes(range(0x38)))):
            m.lib.vo_event_build(ev, 0xABCD1234, seq, kind, payload, len(payload))
            self.assertEqual(ev.raw, model_event(0xABCD1234, seq, kind, payload))
            self.assertEqual(m.lib.vo_event_ok(0xABCD1234, ev.raw), 1)
            self.assertEqual(m.lib.vo_event_ok(0xABCD1235, ev.raw), 0)   # the sender's boot id is part of the sum
        bad = bytearray(ev.raw)
        bad[4] = 0x39
        self.assertEqual(m.lib.vo_event_ok(0xABCD1234, bytes(bad)), 0)

    def test_position_sanity_box(self):
        m = self.menu()
        ok = lambda *p: m.lib.vo_pos_ok((ctypes.c_float * 3)(*p))
        self.assertEqual([ok(0, 0, 0), ok(19999, -19999, 4999), ok(20000, 0, 0), ok(0, -20001, 0), ok(0, 0, 5000), ok(float('nan'), 0, 0)],
                         [1, 1, 0, 0, 0, 0])

    def test_frame_layout(self):
        a, b, pump = self.pair()                                  # the host has ticked once: record 1 is out
        a.tick()
        frames = a.take()
        self.assertEqual(len(frames), 2)
        frame = frames[1]
        self.assertEqual(len(frame), 0x184)                       # 0x0c + 0x178, no events
        boot, first, newest, count = struct.unpack_from('<IHHI', frame, 0)
        self.assertEqual((count, first, newest), (0, 1, 0))
        rec = frame[0x0C:0x184]
        layout, rboot, seq, clock, echo, hold, flags, ack, total = struct.unpack_from('<IIIIIHHII', rec, 0)
        self.assertEqual((layout, rboot, seq, flags & 1), (LAYOUT, boot, 2, 1))
        self.assertEqual(struct.unpack_from('<I', frames[0], 0x0C + 8)[0], 1)
        self.assertNotEqual(boot & 0xFFFF, 0)
        self.assertEqual(clock, 2 * 0x8235)                       # second tick of this instance
        self.assertEqual((echo, hold, flags & 8, ack), (0, 0, 0, 0))   # nothing heard from the partner yet
        self.assertEqual(total, fnv(rec[:0x1C] + bytes(4) + rec[0x20:]))
        self.assertEqual(struct.unpack_from('<3f', rec, 0x20), (100.0, 200.0, 30.0))

    # ---- two instances ------------------------------------------------------------------------------------
    def test_position_update_round_trips(self):
        a, b, pump = self.pair()
        pump(4)
        self.assertEqual((a.i32('g_voPeerHere').value, b.i32('g_voPeerHere').value), (1, 1))
        self.assertEqual((a.i32('g_voState').value, b.i32('g_voState').value), (6, 6))
        self.assertEqual(a.floats('g_voPeerPos'), [f32(-50.5), f32(75.25), f32(12.0)])
        self.assertEqual(b.floats('g_voPeerPos'), [100.0, 200.0, 30.0])
        b.set_pos(-48.0, 80.0, 12.5)
        pump(2)
        self.assertEqual(a.floats('g_voPeerPos'), [-48.0, 80.0, 12.5])
        self.assertEqual(b.floats('g_voPeerPos'), [100.0, 200.0, 30.0])
        # the speed vector is read with the v0.6 slots: ped handle (2 slots) + 0
        self.assertEqual(a.calls(SPEED)[-1], (SPEED, 3, [0x1111, 0x2222, 0]))

    def test_chat_message_round_trips(self):
        a, b, pump = self.pair()
        pump(4)
        self.assertEqual(a.lib.viceonline_chat(b'meet at the pier'), 1)
        self.assertEqual(a.note(), '~BLIP_AMBIENT_TOGETHER~ You: meet at the pier')
        seq = b.u32('g_voNoteSeq').value
        pump(2)
        self.assertEqual(b.note(), '~BLIP_AMBIENT_TOGETHER~ Lucia: meet at the pier')
        self.assertEqual(b.u32('g_voNoteSeq').value, seq + 1)
        self.assertEqual(b.lib.viceonline_chat(b'on my way <b>'), 1)
        pump(2)
        self.assertEqual(a.note(), '~BLIP_AMBIENT_TOGETHER~ Jason: on my way  b ')   # < and > become spaces, like v0.6

    def test_chat_arrives_once_when_frames_are_lost_repeated_and_reordered(self):
        def drop(side, index, frame):
            if side == 'a' and 6 <= index <= 9:
                return True                      # four frames in a row never arrive
            return False
        a, b, pump = self.pair(drop)
        pump(4)
        seq = b.u32('g_voNoteSeq').value
        for text in (b'one', b'two', b'three'):
            self.assertEqual(a.lib.viceonline_chat(text), 1)
            pump(1)
        pump(6)
        self.assertEqual(b.u32('g_voNoteSeq').value, seq + 3)
        self.assertEqual(b.note(), '~BLIP_AMBIENT_TOGETHER~ Lucia: three')
        # replay an old frame and a duplicate: nothing is shown twice
        a.tick()
        frames = a.take()
        for frame in frames + frames:
            b.give(frame)
        b.tick()
        self.assertEqual(b.u32('g_voNoteSeq').value, seq + 3)

    def test_event_ring_refuses_when_33_are_unconfirmed(self):
        a, b, pump = self.pair()
        pump(4)
        sent = sum(a.lib.viceonline_chat(b'x%d' % i) for i in range(40))   # the partner confirms nothing in between
        self.assertEqual(sent, 32)
        self.assertIn('message not sent', a.note())
        seq = b.u32('g_voNoteSeq').value
        pump(12)
        self.assertEqual(b.u32('g_voNoteSeq').value, seq + 32)
        self.assertEqual(b.note(), '~BLIP_AMBIENT_TOGETHER~ Lucia: x31')
        self.assertEqual(a.lib.viceonline_chat(b'again'), 1)

    def test_corrupt_and_foreign_frames_are_ignored(self):
        a, b, pump = self.pair()
        pump(4)
        b.tick()                                                      # take what the last round left in the queue
        a.tick()
        frame = a.take()[0]
        before = (b.u32('g_voBadFrames').value, b.u32('g_voRecvFrames').value)
        for bad in (frame[:-1], frame + b'\0', frame[:0x30] + bytes([frame[0x30] ^ 1]) + frame[0x31:],
                    struct.pack('<I', 0x12345678) + frame[4:], b'', bytes(0x184)):
            if bad:
                b.give(bad)
        b.tick()
        self.assertEqual(b.u32('g_voBadFrames').value, before[0] + 5)
        self.assertEqual(b.u32('g_voRecvFrames').value, before[1])
        self.assertEqual(b.floats('g_voPeerPos'), [100.0, 200.0, 30.0])

    def test_out_of_range_position_is_not_taken(self):
        a, b, pump = self.pair()
        pump(4)
        a.set_pos(25000.0, 0.0, 0.0)
        pump(2)
        self.assertEqual(b.floats('g_voPeerPos'), [100.0, 200.0, 30.0])

    def test_round_trip_time_is_measured_from_the_echo(self):
        a, b, pump = self.pair()
        pump(6)
        # The pump delivers a frame one tick after it was sent and the receiver answers in that same tick
        # (hold 0), so the echo comes back two ticks later: 2 * 0x8235 microseconds.
        self.assertEqual(a.i32('g_voPeerRtt').value, 2 * 0x8235 // 1000)
        a.tick(2)                                                      # one tick with the last frame, one without
        fresh, waited = a.take()[-2:]
        self.assertEqual(struct.unpack_from('<IHH', fresh, 0x0C + 0x10)[1:], (0, 9))
        echo, hold, flags = struct.unpack_from('<IHH', waited, 0x0C + 0x10)
        self.assertEqual(flags & 8, 8)
        self.assertEqual(hold, 0x8235 // 16)                           # that record waited one tick here
        self.assertEqual(echo, struct.unpack_from('<I', fresh, 0x0C + 0x10)[0])
        self.assertIn(' ms', a.text('g_voTextStatus'))

    def test_text_revision_changes_only_when_a_text_changes(self):
        m = self.menu()
        m.tick()
        rev = m.u32('g_voTextRev').value
        m.tick(5)
        self.assertEqual(m.u32('g_voTextRev').value, rev)
        m.lib.viceonline_set_nick(b'Lucia')
        m.tick()
        self.assertEqual(m.u32('g_voTextRev').value, rev + 1)
        self.assertEqual(m.lib.viceonline_create(b'n', b'p'), 1)
        m.tick()
        self.assertEqual(m.u32('g_voTextRev').value, rev + 2)
        m.tick(3)
        self.assertEqual(m.u32('g_voTextRev').value, rev + 2)
        m.lib.viceonline_leave()
        m.tick()
        self.assertEqual(m.u32('g_voTextRev').value, rev + 3)

    def test_status_rows_while_playing(self):
        a, b, pump = self.pair()
        a.tick()
        self.assertEqual(a.text('g_voTextStatus'), 'Waiting for players (1/2)')
        self.assertEqual(a.text('g_voTextId'), '31337')
        self.assertEqual(a.text('g_voTextName'), 'Vice trip')
        self.assertEqual(a.text('g_voTextHost'), 'Lucia (you)')
        self.assertEqual(a.text('g_voTextPartner', 48), 'searching...')
        pump(5)
        self.assertTrue(a.text('g_voTextStatus').startswith('Playing with Jason'))
        self.assertTrue(b.text('g_voTextStatus').startswith('Playing with Lucia'))
        self.assertEqual(b.text('g_voTextHost'), 'Lucia')
        self.assertEqual(b.text('g_voTextName'), "(a friend's session)")
        self.assertEqual(b.text('g_voTextId'), '31337')
        players_a = [(ctypes.c_char * 64 * 2).in_dll(a.lib, 'g_voTextPlayer')[i].value.decode() for i in (0, 1)]
        players_b = [(ctypes.c_char * 64 * 2).in_dll(b.lib, 'g_voTextPlayer')[i].value.decode() for i in (0, 1)]
        self.assertEqual(players_a[0], 'Lucia (you)')
        self.assertTrue(players_a[1].startswith('Jason'))
        self.assertTrue(players_b[0].startswith('Lucia'))
        self.assertEqual(players_b[1], 'Jason (you)')
        self.assertEqual(a.note(), '~BLIP_AMBIENT_TOGETHER~ ViceOnline: Jason joined the session')
        self.assertEqual(a.text('g_voTextNick'), 'Lucia')

    def test_bring_player_here_and_the_answer(self):
        a, b, pump = self.pair()
        pump(4)
        self.assertTrue(a.lib.viceonline_menu_action(144, 57, 2))
        pump(2)
        self.assertEqual(b.teleport(), [100.0, 200.0, 30.0])
        self.assertIsNone(b.teleport())                              # handed out once
        self.assertEqual(b.note(), '~BLIP_AMBIENT_TOGETHER~ ViceOnline: Lucia brought you over')
        pump(2)
        self.assertEqual(a.note(), '~BLIP_AMBIENT_TOGETHER~ ViceOnline: Jason is coming')
        b.i32('g_voAcceptTeleport').value = 0
        self.assertTrue(a.lib.viceonline_menu_action(144, 57, 2))
        pump(2)
        self.assertIsNone(b.teleport())
        self.assertEqual(b.note(), '~BLIP_AMBIENT_TOGETHER~ ViceOnline: Lucia asked you over (requests off)')
        pump(2)
        self.assertEqual(a.note(), '~BLIP_AMBIENT_TOGETHER~ ViceOnline: Jason did not come (busy or requests off)')

    def test_teleport_to_player_uses_the_partners_last_position(self):
        a, b, pump = self.pair()
        self.assertTrue(a.lib.viceonline_menu_action(144, 57, 1))    # nobody there yet
        self.assertIsNone(a.teleport())
        self.assertEqual(a.note(), 'ViceOnline: no player connected')
        pump(4)
        self.assertTrue(a.lib.viceonline_menu_action(144, 57, 1))
        self.assertEqual(a.teleport(), [f32(-50.5), f32(75.25), f32(12.0)])

    def test_peer_fps_version(self):
        a, b, pump = self.pair()
        seconds = 0x6FC4550
        bits = struct.unpack('<I', struct.pack('<f', 1 / 32))[0]
        b.rule(seconds, bits)
        pump(5)
        self.assertEqual(a.text('g_voTextPartnerInfo', 48), '32 fps, OpenLeonida/1')
        self.assertTrue(b.calls(seconds))
        self.assertTrue(all(call == (seconds, 0, []) for call in b.calls(seconds)))
        b.tick()
        frame = b.take()[-1]
        h = fnv(b'OpenLeonida/1')
        self.assertEqual(struct.unpack_from('<HB', frame, 0x0C + 0x142), ((h ^ (h >> 16)) & 0xFFFF, 32))
        rules = (ctypes.c_uint64 * 4 * 16).in_dll(b.lib, 'fx_host_rule_result')
        rules[0][0] = 0x7FC00000                   # invalid sample clears the FPS, not the version
        pump(10)
        self.assertEqual(a.text('g_voTextPartnerInfo', 48), '? fps, OpenLeonida/1')
        a.lib.viceonline_leave()
        a.tick()
        self.assertEqual(a.text('g_voTextPartnerInfo', 48), '-')

    def test_waypoint_share(self):
        a, b, pump = self.pair()
        b.i32('g_voMapBlip').value = 0
        b.rule(BLIP_ADD, 0x61)
        point = (ctypes.c_float * 2).in_dll(a.lib, 'vo_test_waypoint')
        point[:] = (120.25, -265.5)
        a.i32('vo_test_waypoint_present').value = 1
        pump(14)
        xy = lambda x, y: struct.unpack('<Q', struct.pack('<2f', x, y))[0]
        self.assertEqual(b.calls(BLIP_ADD), [(BLIP_ADD, 3, [0xFAAB68A9, xy(*point), 0])])
        point[0] += 0.5
        pump(8)
        self.assertEqual(b.calls(BLIP_MOVE), [])
        point[0] += 1.5
        pump(8)
        self.assertEqual(b.calls(BLIP_MOVE), [(BLIP_MOVE, 3, [0x61, xy(*point), 0])])
        a.i32('g_voShareWaypoint').value = 0
        pump(3)
        self.assertEqual(len(b.calls(BLIP_REMOVE)), 1)
        a.i32('g_voShareWaypoint').value = 1
        a.i32('vo_test_waypoint_disabled').value = 1
        pump(8)
        self.assertEqual(len(b.calls(BLIP_ADD)), 1)
        a.i32('vo_test_waypoint_disabled').value = 0
        pump(8)
        self.assertEqual(len(b.calls(BLIP_ADD)), 2)
        b.lib.viceonline_leave()
        self.assertEqual(len(b.calls(BLIP_REMOVE)), 2)

    def test_map_blip_natives(self):
        a, b, pump = self.pair()
        a.rule(BLIP_ADD, 0x51)
        pump(4)
        xy = struct.unpack('<Q', struct.pack('<2f', -50.5, 75.25))[0]
        z = struct.unpack('<I', struct.pack('<f', 12.0))[0]
        self.assertEqual(a.calls(BLIP_ADD), [(BLIP_ADD, 3, [0x4849BA91, xy, z])])
        self.assertEqual(a.calls(BLIP_MOVE), [])                      # the partner did not move
        b.set_pos(1.0, 2.0, 3.0)
        pump(2)
        xy2 = struct.unpack('<Q', struct.pack('<2f', 1.0, 2.0))[0]
        z2 = struct.unpack('<I', struct.pack('<f', 3.0))[0]
        self.assertEqual(a.calls(BLIP_MOVE), [(BLIP_MOVE, 3, [0x51, xy2, z2])])
        self.assertEqual(len(a.calls(BLIP_ADD)), 1)
        a.i32('g_voMapBlip').value = 0                                # toggle off removes it
        a.tick()
        removes = a.calls(BLIP_REMOVE)
        self.assertEqual(len(removes), 1)
        self.assertEqual(removes[0][1], 1)
        self.assertNotEqual(removes[0][2][0], 0)                      # the address of the handle, as in v0.6
        a.tick()
        self.assertEqual(len(a.calls(BLIP_REMOVE)), 1)
        a.i32('g_voMapBlip').value = 1                                # and on again makes a new one
        a.tick()
        self.assertEqual(len(a.calls(BLIP_ADD)), 2)

    def test_blip_falls_back_to_the_plain_style_when_the_game_returns_zero(self):
        a, b, pump = self.pair()
        pump(3)
        styles = [c[2][0] for c in a.calls(BLIP_ADD)]
        self.assertEqual(styles[:2], [0x4849BA91, 0xFAAB68A9])
        self.assertTrue(all(s == 0xFAAB68A9 for s in styles[2:]))

    def test_name_tag_request(self):
        a, b, pump = self.pair()
        pump(4)
        self.assertEqual(a.i32('g_voTagOn').value, 1)
        self.assertEqual(a.floats('g_voTagPos'), [f32(-50.5), f32(75.25), f32(12.0)])
        a.i32('g_voNameTag').value = 0
        a.tick()
        self.assertEqual(a.i32('g_voTagOn').value, 0)
        a.i32('g_voNameTag').value = 1
        b.set_pos(600.0, 200.0, 30.0)                                 # 500 m away: beyond the v0.6 400 m
        pump(2)
        self.assertEqual(a.i32('g_voTagOn').value, 0)

    def test_leave_closes_the_transport_and_the_other_side_notices(self):
        a, b, pump = self.pair()
        a.rule(BLIP_ADD, 0x51)
        pump(4)
        self.assertTrue(b.lib.viceonline_menu_action(143, 57, 103))
        self.assertEqual(ctypes.c_int.in_dll(b.lib, 'vo_mem_closed').value, 1)
        self.assertEqual((b.i32('g_voState').value, b.i32('g_voPeerHere').value), (0, 0))
        b.tick()
        self.assertEqual(b.text('g_voTextStatus'), 'Offline')
        self.assertEqual(b.take(), [])
        a.tick(150)
        self.assertEqual(a.i32('g_voPeerHere').value, 1)              # 150 silent ticks: still there
        a.tick(2)
        self.assertEqual((a.i32('g_voPeerHere').value, a.i32('g_voState').value), (0, 4))
        self.assertEqual(a.note(), '~BLIP_AMBIENT_TOGETHER~ ViceOnline: Jason left the session')
        self.assertEqual(len(a.calls(BLIP_REMOVE)), 1)
        self.assertEqual(a.text('g_voTextStatus'), 'Waiting for players (1/2)')
        self.assertEqual(a.lib.viceonline_chat(b'hello?'), 0)
        self.assertEqual(a.note(), 'ViceOnline: message not sent (no player connected)')

    def test_partner_can_come_back_with_a_new_boot_id(self):
        a, b, pump = self.pair()
        pump(4)
        b.lib.viceonline_leave()
        a.tick(155)
        self.assertEqual(a.i32('g_voPeerHere').value, 0)
        b.set_pos(5.0, 6.0, 7.0)
        self.assertEqual(b.lib.viceonline_join(31337, b'secret'), 1)
        pump(4)
        self.assertEqual((a.i32('g_voPeerHere').value, b.i32('g_voPeerHere').value), (1, 1))
        self.assertEqual(a.floats('g_voPeerPos'), [5.0, 6.0, 7.0])
        self.assertEqual(b.lib.viceonline_chat(b'back'), 1)
        pump(2)
        self.assertEqual(a.note(), '~BLIP_AMBIENT_TOGETHER~ Jason: back')

    # ---- opening, errors, keyboard -------------------------------------------------------------------------
    def test_open_errors_use_the_v06_texts(self):
        texts = {1: 'Server not reachable', 2: 'Update the menu', 3: 'Session is full', 4: 'Wrong ID or password',
                 6: 'Session uses another menu version', 7: 'Could not connect (NAT)', 8: 'Server busy, try again',
                 12: 'No network', 14: 'Helper not running', 15: 'Timed out', 99: 'ViceOnline error'}
        for err, text in texts.items():
            m = self.menu()
            ctypes.c_int.in_dll(m.lib, 'vo_mem_open_result').value = -err
            self.assertEqual(m.lib.viceonline_join(5, b'pw'), 1)
            m.tick()
            self.assertEqual((m.i32('g_voState').value, m.text('g_voTextStatus')), (9, text))
            self.assertEqual(ctypes.c_int.in_dll(m.lib, 'vo_mem_closed').value, 1)
            m.tick(3)
            self.assertEqual(m.text('g_voTextStatus'), text)
            self.assertEqual(m.take(), [])

    def test_open_may_take_several_ticks(self):
        m = self.menu()
        ctypes.c_int.in_dll(m.lib, 'vo_mem_open_result').value = 0
        self.assertEqual(m.lib.viceonline_create(b'slow', b'pw'), 1)
        m.tick(3)
        self.assertEqual((m.i32('g_voState').value, m.text('g_voTextStatus')), (1, 'Contacting server...'))
        self.assertEqual(m.lib.viceonline_create(b'again', b'pw'), 0)          # one session at a time
        ctypes.c_int.in_dll(m.lib, 'vo_mem_open_result').value = 1
        m.tick()
        self.assertEqual(m.i32('g_voState').value, 4)
        self.assertEqual(ctypes.c_int.in_dll(m.lib, 'vo_mem_opened').value, 4)
        self.assertEqual(m.note(), '~BLIP_AMBIENT_TOGETHER~ ViceOnline: session created')

    def test_transport_error_while_playing_ends_the_session(self):
        a, b, pump = self.pair()
        pump(4)
        ctypes.c_int.in_dll(a.lib, 'vo_mem_recv_error').value = -11
        a.tick()
        self.assertEqual((a.i32('g_voState').value, a.text('g_voTextStatus')), (9, 'Disconnected by the server'))
        self.assertEqual(a.i32('g_voPeerHere').value, 0)

    def test_a_session_needs_a_password_and_an_id(self):
        m = self.menu()
        self.assertEqual(m.lib.viceonline_create(b'name', b''), 0)
        self.assertEqual(m.note(), 'ViceOnline: a session needs a password')
        self.assertEqual(m.lib.viceonline_join(0, b'pw'), 0)
        self.assertEqual(m.i32('g_voState').value, 0)
        self.assertEqual(ctypes.c_int.in_dll(m.lib, 'vo_mem_opened').value, 0)

    def test_what_the_transport_is_asked_for(self):
        m = self.menu()
        m.lib.viceonline_set_nick(b'  <Lucia> & "co"  ')
        self.assertEqual(m.lib.viceonline_create(b'Caf\xc3\xa9 run with a very long session name', b'p w'), 1)
        m.tick()
        get = lambda n: (ctypes.c_char * 64).in_dll(m.lib, n).value
        self.assertEqual(ctypes.c_uint8.in_dll(m.lib, 'vo_mem_mode').value, 1)
        self.assertEqual(get('vo_mem_name'), b'Caf?? run with a very l')       # 23 bytes, non-ASCII bytes become '?'
        self.assertEqual(get('vo_mem_password'), b'p w')
        self.assertEqual(get('vo_mem_nick'), b'Lucia  co')                     # the v0.6 name filter
        j = self.menu()
        self.assertEqual(j.lib.viceonline_join(4000000000, b'x'), 1)
        j.tick()
        self.assertEqual((ctypes.c_uint8.in_dll(j.lib, 'vo_mem_mode').value, ctypes.c_uint32.in_dll(j.lib, 'vo_mem_join_id').value), (2, 4000000000))
        self.assertEqual((ctypes.c_char * 64).in_dll(j.lib, 'vo_mem_nick').value, b'Player')

    def test_nickname_filter(self):
        m = self.menu()
        self.assertEqual(m.lib.viceonline_set_nick(b'   '), 0)
        self.assertEqual(m.lib.viceonline_set_nick(b'~~<&>\\"'), 0)           # only characters v0.6 drops
        self.assertEqual(m.lib.viceonline_set_nick(b'~r~'), 1)                  # the tildes go, the letter stays
        m.tick()
        self.assertEqual(m.text('g_voTextNick'), 'r')
        self.assertEqual(m.lib.viceonline_set_nick('Zoë the 1st'.encode()), 1)
        m.tick()
        self.assertEqual(m.text('g_voTextNick'), 'Zoë the 1st')
        self.assertEqual(m.lib.viceonline_set_nick(b'A' * 40), 1)
        m.tick()
        self.assertEqual(m.text('g_voTextNick'), 'A' * 23)

    def test_keyboard_create_flow(self):
        m = self.menu()
        titles = lambda: [t.value.decode() for t in ((ctypes.c_char * 64) * 8).in_dll(m.lib, 'osk_host_title')][:ctypes.c_int.in_dll(m.lib, 'osk_host_opens').value]
        self.assertTrue(m.lib.viceonline_menu_action(143, 57, 101))
        self.assertEqual(titles(), ['Session name'])
        m.tick(2)
        self.assertEqual(m.i32('g_voState').value, 0)
        m.lib.osk_host_type(b'Beach day', 1)
        m.tick(2)
        self.assertEqual(titles(), ['Session name', 'Session password'])
        m.lib.osk_host_type(b'sand', 1)
        m.tick()
        self.assertEqual(m.i32('g_voState').value, 4)
        self.assertEqual((ctypes.c_char * 64).in_dll(m.lib, 'vo_mem_name').value, b'Beach day')
        self.assertEqual((ctypes.c_char * 64).in_dll(m.lib, 'vo_mem_password').value, b'sand')
        self.assertFalse(ctypes.c_int.in_dll(m.lib, 'fx_host_fail').value)
        self.assertTrue(m.lib.viceonline_menu_action(143, 57, 101))            # already in a session: refused
        self.assertEqual(ctypes.c_int.in_dll(m.lib, 'fx_host_fail').value, 1)
        self.assertEqual(len(titles()), 2)

    def test_keyboard_join_flow_and_bad_id(self):
        m = self.menu()
        titles = lambda: [t.value.decode() for t in ((ctypes.c_char * 64) * 8).in_dll(m.lib, 'osk_host_title')][:ctypes.c_int.in_dll(m.lib, 'osk_host_opens').value]
        self.assertTrue(m.lib.viceonline_menu_action(143, 57, 105))
        m.lib.osk_host_type(b'12a4', 1)
        m.tick(2)
        self.assertEqual(m.note(), 'ViceOnline: the session ID is a number')
        self.assertEqual(titles(), ['Session ID'])
        self.assertTrue(m.lib.viceonline_menu_action(143, 57, 105))
        m.lib.osk_host_type(b'31 337', 1)                                      # spaces are allowed, like v0.6
        m.tick(2)
        self.assertEqual(titles(), ['Session ID', 'Session ID', 'Password'])
        m.lib.osk_host_type(b'secret', 1)
        m.tick()
        self.assertEqual((m.i32('g_voState').value, ctypes.c_uint32.in_dll(m.lib, 'vo_mem_join_id').value), (4, 31337))
        self.assertEqual(m.text('g_voTextId'), '31337')

    def test_keyboard_cancel_and_empty_password(self):
        m = self.menu()
        self.assertTrue(m.lib.viceonline_menu_action(143, 57, 101))
        m.lib.osk_host_type(b'', -1)                                           # closed without text
        m.tick(2)
        self.assertEqual((m.i32('g_voState').value, ctypes.c_int.in_dll(m.lib, 'osk_host_opens').value), (0, 1))
        self.assertTrue(m.lib.viceonline_menu_action(143, 57, 101))
        m.lib.osk_host_type(b'name', 1)
        m.tick(2)
        m.lib.osk_host_type(b'', 2)                                            # closed with an empty password
        m.tick()
        self.assertEqual(m.note(), 'ViceOnline: a session needs a password')
        self.assertEqual(m.i32('g_voState').value, 0)

    def test_keyboard_nickname_and_chat(self):
        a, b, pump = self.pair()
        self.assertTrue(a.lib.viceonline_menu_action(143, 57, 106))            # nobody connected: no dialog
        self.assertEqual(ctypes.c_int.in_dll(a.lib, 'osk_host_opens').value, 0)
        self.assertEqual(a.note(), 'ViceOnline: no player connected')
        pump(4)
        self.assertTrue(a.lib.viceonline_menu_action(143, 57, 106))
        a.lib.osk_host_type(b'typed on the pad', 1)
        pump(3)
        self.assertEqual(b.note(), '~BLIP_AMBIENT_TOGETHER~ Lucia: typed on the pad')
        self.assertTrue(a.lib.viceonline_menu_action(143, 57, 100))
        a.lib.osk_host_type(b'Lucy', 1)
        a.tick()
        self.assertEqual(a.text('g_voTextNick'), 'Lucy')

    def test_long_chat_is_cut_at_56_bytes_on_a_character_boundary(self):
        a, b, pump = self.pair()
        pump(4)
        text = ('x' * 55 + 'é' + 'tail').encode()                              # the é straddles byte 56
        self.assertEqual(a.lib.viceonline_chat(text), 1)
        a.tick()
        frame = a.take()[0]
        self.assertEqual(len(frame), 0x184 + 0x40)
        ev = frame[0x184:]
        self.assertEqual(struct.unpack_from('<HHB', ev, 0), (1, 0x730, 55))
        self.assertEqual(ev[8:8 + 55], b'x' * 55)

    # ---- source hygiene -----------------------------------------------------------------------------------
    def test_game_addresses_are_the_four_documented_natives(self):
        tsv = (ROOT / 'tools' / 'game' / 'native_handlers.tsv').read_text()
        found = set()
        for source in MODULE + [SRC / 'viceonline_menu.h', SRC / 'vo_wire.h', SRC / 'vo_net.h', SRC / 'vo_net_none.c']:
            for line in source.read_text().splitlines():
                code = line.split('/*')[0] if not line.lstrip().startswith(('*', '/*')) else ''
                found.update(int(x, 16) for x in re.findall(r'\(uintptr_t\)(0x[0-9A-Fa-f]+)', code))
        self.assertEqual(found, {SPEED, BLIP_ADD, BLIP_MOVE, BLIP_REMOVE})
        for address in found:
            self.assertIn(f'\n{address:#x}\t', tsv)
        self.assertIn('0x6f64340\t0x95BE623A0D24F67E\tGET_ENTITY_SPEED_VECTOR\tEntity p0, BOOL relative\tVector3', tsv)

    def test_no_host_or_address_of_a_server_in_the_port(self):
        for source in MODULE + [SRC / 'viceonline_menu.h', SRC / 'vo_wire.h', SRC / 'vo_net.h', SRC / 'vo_net_none.c',
                                HERE / 'vo_net_mem.c', HERE / 'test_viceonline_menu.c']:
            text = source.read_text()
            self.assertIsNone(re.search(r'\b\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3}\b', text), source.name)
            self.assertIsNone(re.search(r'(?i)\.xyz\b|socket\s*\(|sendto|recvfrom|getaddrinfo', text), source.name)

    def test_without_a_loader_transport_the_menu_says_helper_not_running(self):
        with tempfile.TemporaryDirectory() as tmp:
            lib = Path(tmp) / 'none.so'
            run = subprocess.run(['cc', '-shared', '-fPIC', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=',
                                  '-I', str(SRC), *map(str, HOST_MODULES), str(SRC / 'vo_net_none.c'), str(HERE / 'test_viceonline_menu.c'),
                                  str(HERE / 'fx_host_stub.c'), '-o', str(lib)], capture_output=True, text=True, timeout=60)
            self.assertEqual(run.returncode, 0, run.stderr)
            m = ctypes.CDLL(str(lib))
            m.viceonline_create.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
            self.assertEqual(m.viceonline_create(b'n', b'p'), 1)
            m.viceonline_menu_tick()
            self.assertEqual((ctypes.c_char * 64).in_dll(m, 'g_voTextStatus').value, b'Helper not running')
            self.assertEqual(ctypes.c_int32.in_dll(m, 'g_voState').value, 9)

    @unittest.skipUnless(CLANG.exists(), 'target compiler not installed')
    def test_freestanding_target_build_needs_no_libc(self):
        allowed = {'fx_native', 'fx_float', 'fx_xy', 'fx_vec3', 'fx_player', 'fx_coords', 'fx_sound_ok', 'fx_sound_fail',
                   'fx_read64', 'fx_read32', 'lr_console_command4', 'lr_console_probe', 'lr_console_name_effective',
                   'ol_osk_open', 'ol_osk_poll', 'vo_net_open', 'vo_net_send', 'vo_net_recv', 'vo_net_close', 'vo_net_peer_nick'}
        with tempfile.TemporaryDirectory() as tmp:
            undefined = set()
            objects = []
            for source in MODULE + [SRC / 'vo_net_none.c']:
                obj = Path(tmp) / (source.stem + '.o')
                run = subprocess.run([str(CLANG), '-I' + str(SRC), '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding', '-fno-builtin',
                                      '-nostdlib', '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi', '-mbmi2', '-Wall', '-Wextra',
                                      '-Werror', '-c', str(source), '-o', str(obj)], capture_output=True, text=True, timeout=60)
                self.assertEqual(run.returncode, 0, run.stderr)
                objects.append(obj)
            defined = set()
            nm = CLANG.with_name('llvm-nm')
            for obj in objects:
                for line in subprocess.run([str(nm), str(obj)], capture_output=True, text=True).stdout.splitlines():
                    parts = line.split()
                    (undefined if parts[-2] == 'U' else defined).add(parts[-1])
            self.assertEqual(undefined - defined - allowed, set())


if __name__ == '__main__':
    unittest.main()
