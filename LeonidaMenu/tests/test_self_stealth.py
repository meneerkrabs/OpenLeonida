"""Undetectable: the exact game calls and phases of self_stealth.c (host only).

v0.6 sources pinned here: leonida06-menu.elf FUN_0012c0fe, ownership block
.text 0x2c301..0x2c622 (toggle words 0x1510d0/0x1510d4 = g_selfUndetectable/g_selfInvisible,
ped config flag 57, wanted request word 0x14ee30) and the NPC register
.text 0x2c627..0x2c8f5 (roster cap 48, register square radius 625 = 25 m from rodata
0xd39b0, flush square radius 1600 = 40 m from rodata 0xd3950). Handler addresses are the
runtime values (v0.6 image offset + 0x400000)."""
import ctypes as C
import os
import pathlib
import subprocess
import tempfile
import unittest

from self_input import MENU, pad_input

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'

# runtime addresses
WANTED_GET = 0x6fb9b40    # tsv GET_PLAYER_WANTED_LEVEL, v0.6 0x2c3c4, {ped} 2 slots
FLAG_GET = 0x703d8f0      # tsv GET_PED_CONFIG_FLAG, v0.6 0x2c526, {ped, 57} 3 slots
FLAG_SET = 0x703ee80      # tsv SET_PED_CONFIG_FLAG, v0.6 0x2c497/0x2c59f, {ped, 57, v} 4 slots
IGNORE_ONCE = 0x6f57b80   # hash D546F23B2B85E973, v0.6 0xaa77/0x2c545, {0} 1 slot
IGNORE_PLAYER = 0x6fbbd40  # tsv SET_PLAYER_INVINCIBLE_BUT_HAS_REACTIONS, v0.6 0x2c563
IGNORE_F1 = 0x6f59930     # hash B1B1B1967B66B052, v0.6 0xaa89/0x2c5e3, 0 slots
IGNORE_F2 = 0x6f58d00     # hash AC6DFA7D490B7DAE, v0.6 0xaa98/0x2c5f9, 0 slots
IGNORE_F3 = 0x70337b0     # hash BB7A09AC66EE0B5D, v0.6 0xaab1/0x2c616, {1} 1 slot
BLOCK_EVENTS = 0x7064320  # hash 9268240B607556B2 SET_BLOCKING_OF_NON_TEMPORARY_EVENTS

FLAG = 57  # v0.6 0x39 (0x2c490/0x2c520/0x2c594)
PED = (11, 22)
OTHER = (33, 44)
OTHER2 = (55, 66)

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "self_menu.h"

void undetectable(void) { select_row(88, 1, 1); }
int player_reads;

static FxEntity s_ped = {{11, 22}};

int calls;
uint64_t call_handler[128];
uint64_t call_args[128][4];
int call_slots[128];
uint64_t wanted_level;
uint64_t flag57_value;
FxEntity nearby[8];
float nearby_pos[8][3];
int nearby_count;
float ped_pos[3] = {0.0f, 0.0f, 0.0f};

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    if (calls < 128) {
        call_handler[calls] = handler;
        memset(call_args[calls], 0, sizeof call_args[calls]);
        for (int i = 0; i < slots && i < 4; ++i) call_args[calls][i] = args[i];
        call_slots[calls] = slots;
        ++calls;
    }
    uint64_t sink[4];
    if (!out) out = sink;
    out[0] = out[1] = out[2] = out[3] = 0;
    if (handler == 0x6fb9b40u) out[0] = wanted_level;
    if (handler == 0x703d8f0u) out[0] = flag57_value;
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y)
{
    uint64_t a = fx_float(x), b = fx_float(y);
    return a | (b << 32);
}
int fx_player(FxEntity* out) { ++player_reads; *out = s_ped; return 1; }
int fx_valid(FxEntity e) { return e.slot[0] != 0 || e.slot[1] != 0; }
int fx_coords(FxEntity e, FxVec3* out)
{
    if (e.slot[0] == 11) { out->x = ped_pos[0]; out->y = ped_pos[1]; out->z = ped_pos[2]; return 1; }
    for (int i = 0; i < nearby_count; ++i)
        if (e.slot[0] == nearby[i].slot[0]) {
            out->x = nearby_pos[i][0]; out->y = nearby_pos[i][1]; out->z = nearby_pos[i][2];
            return 1;
        }
    return 0;
}
int fx_nearby_peds(float radius, FxEntity* out, int max)
{
    (void)radius;
    int n = nearby_count < max ? nearby_count : max;
    for (int i = 0; i < n; ++i) out[i] = nearby[i];
    return n;
}
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(pad_input() + STUB)
    lib = pathlib.Path(tmp) / 'stealth.so'
    p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', '-DSELF_STEALTH_TEST', '-D__attribute__(x)=', *MENU,
                        str(SRC / 'self_stealth.c'), str(stub), '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class Stealth(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        cls.lib.self_stealth_tick.restype = None
        cls.lib.self_stealth_reset.restype = None
        cls.lib.self_stealth_take_wanted_request.restype = C.c_int32
        cls.nearby = (C.c_uint64 * 2 * 8).in_dll(cls.lib, 'nearby')
        cls.nearby_pos = (C.c_float * 3 * 8).in_dll(cls.lib, 'nearby_pos')

    def recorded(self):
        n = C.c_int.in_dll(self.lib, 'calls').value
        handlers = list((C.c_uint64 * 128).in_dll(self.lib, 'call_handler')[:n])
        args = (C.c_uint64 * 4 * 128).in_dll(self.lib, 'call_args')
        slots = list((C.c_int * 128).in_dll(self.lib, 'call_slots')[:n])
        return [(handlers[i], list(args[i]), slots[i]) for i in range(n)]

    def handlers(self):
        return [r[0] for r in self.recorded()]

    def calls_of(self, handler):
        return [r for r in self.recorded() if r[0] == handler]

    def set_nearby(self, peds):
        C.c_int.in_dll(self.lib, 'nearby_count').value = len(peds)
        for i, (a, b) in enumerate(peds):
            self.nearby[i][0] = a
            self.nearby[i][1] = b
            for j in range(3):
                self.nearby_pos[i][j] = 1.0 * (i + 1)

    def setUp(self):
        self.lib.self_stealth_reset()
        C.c_int.in_dll(self.lib, 'player_reads').value = 0
        C.c_int.in_dll(self.lib, 'calls').value = 0
        C.c_uint64.in_dll(self.lib, 'wanted_level').value = 0
        C.c_uint64.in_dll(self.lib, 'flag57_value').value = 0
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 0
        C.c_int.in_dll(self.lib, 'g_selfInvisible').value = 0
        C.c_int.in_dll(self.lib, 'g_selfIgnore').value = 0
        C.c_int.in_dll(self.lib, 'nearby_count').value = 0
        ped = (C.c_float * 3).in_dll(self.lib, 'ped_pos')
        ped[0] = ped[1] = ped[2] = 0.0

    def tick(self, times=1):
        for _ in range(times):
            self.lib.self_stealth_tick()

    def test_off_does_nothing(self):
        self.tick(40)
        self.assertEqual(C.c_int.in_dll(self.lib, 'player_reads').value, 0)
        self.assertEqual(self.recorded(), [])

    def test_arm_sends_flag_get_ignore_once_and_ignore_player(self):
        self.lib.undetectable()
        self.tick()
        rec = self.recorded()
        # 0x2c520: GET_PED_CONFIG_FLAG {ped, 57}, 3 slots
        self.assertEqual(rec[0], (FLAG_GET, [PED[0], PED[1], FLAG, 0], 3))
        # 0x2c545: the ignore family rising edge {0}, 1 slot
        self.assertEqual(rec[1], (IGNORE_ONCE, [0, 0, 0, 0], 1))
        # 0x2c563: the ignore-player call {ped, 1}, 3 slots
        self.assertEqual(rec[2], (IGNORE_PLAYER, [PED[0], PED[1], 1, 0], 3))
        # 0x2c5e3..0x2c622: the rest of the family, every tick
        self.assertEqual([r[0] for r in rec[3:]], [IGNORE_F1, IGNORE_F2, IGNORE_F3])
        self.assertEqual(rec[5][1][0], 1)
        self.assertEqual(rec[5][2], 1)

    def test_arm_is_once_and_flag_reasserts_on_phase_7(self):
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 1
        self.tick(6)  # frames 1..6: armed once, no phase 7 yet
        self.assertEqual(len(self.calls_of(FLAG_GET)), 1)
        self.assertEqual(self.calls_of(FLAG_SET), [])  # flag was clear -> saved as "clear"
        self.clear_calls = None
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.tick()  # frame 7: % 30 == 7
        rec = self.recorded()
        # 0x2c58c: re-assert SET_PED_CONFIG_FLAG {ped, 57, 1}, 4 slots
        self.assertIn((FLAG_SET, [PED[0], PED[1], FLAG, 1], 4), rec)
        # 0x2c5c7: the ignore call rides along
        self.assertIn((IGNORE_PLAYER, [PED[0], PED[1], 1, 0], 3), rec)
        self.assertEqual(self.calls_of(FLAG_GET), [])  # no re-arm

    def test_flag_found_set_is_not_restored(self):
        C.c_uint64.in_dll(self.lib, 'flag57_value').value = 1  # 0x151194 = 0
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 1
        self.tick(7)
        self.assertEqual(self.calls_of(FLAG_SET), [])  # 0x2c583: only when it was clear
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 0
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.tick(40)
        self.assertEqual(self.calls_of(FLAG_SET), [])  # 0x2c479: nothing to restore

    def test_release_restores_flag_and_ignores(self):
        self.lib.undetectable()
        self.tick(7)
        self.lib.undetectable()
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.tick(40)
        rec = self.calls_of(FLAG_SET)
        # 0x2c479: restore the flag on the owned ped exactly once
        self.assertEqual(rec, [(FLAG_SET, [PED[0], PED[1], FLAG, 0], 4)])
        # 0x2c4a4: the ignore call goes off, but not while "Everyone ignores you" is on
        self.assertEqual(self.calls_of(IGNORE_PLAYER), [(IGNORE_PLAYER, [PED[0], PED[1], 0, 0], 3)])
        C.c_int.in_dll(self.lib, 'g_selfIgnore').value = 1
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.lib.self_stealth_reset()
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 1
        self.tick(7)
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 0
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.tick(40)
        self.assertEqual(self.calls_of(IGNORE_PLAYER), [])  # 0x2c4a4 word 0x14ea64 gate
        self.assertEqual(len(self.calls_of(FLAG_SET)), 1)   # the flag restore stays

    def test_wanted_request_on_phase_13(self):
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 1
        self.tick(12)
        self.assertEqual(self.calls_of(WANTED_GET), [])
        self.tick()  # frame 13
        rec = self.calls_of(WANTED_GET)
        self.assertEqual(rec, [(WANTED_GET, [PED[0], PED[1], 0, 0], 2)])
        C.c_uint64.in_dll(self.lib, 'wanted_level').value = 0
        self.assertEqual(self.lib.self_stealth_take_wanted_request(), 0)  # wanted was 0
        C.c_uint64.in_dll(self.lib, 'wanted_level').value = 3
        C.c_int.in_dll(self.lib, 'calls').value = 0
        while not self.calls_of(WANTED_GET):
            self.tick()
        self.assertEqual(self.lib.self_stealth_take_wanted_request(), 2)  # 0x14ee30 = 2
        self.assertEqual(self.lib.self_stealth_take_wanted_request(), 0)

    def test_register_blocks_nearby_peds_at_25m_and_flush_at_40m(self):
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 1
        self.set_nearby([OTHER, OTHER2])
        self.tick(5)  # frame 5 = register phase
        blocks = self.calls_of(BLOCK_EVENTS)
        self.assertEqual(len(blocks), 2)
        for call, e in zip(blocks, (OTHER, OTHER2)):
            self.assertEqual(call[1][:2], [e[0], e[1]])
            self.assertEqual(call[1][2], 1)  # 0x2c8e3: block on registration
            self.assertEqual(call[2], 3)
        self.tick(4)  # frames 6..9: both peds sit 1..2 m away, entries stay, no re-register
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.assertEqual(self.calls_of(BLOCK_EVENTS), [])
        self.tick(30)  # frames 10..39: still near, the register scans find only dups
        pos = self.nearby_pos
        pos[0][0] = 100.0
        pos[1][0] = 100.0
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.tick()  # frame 40: both peds sit past the 40 m flush radius (rodata 0xd3950)
        blocks = self.calls_of(BLOCK_EVENTS)
        self.assertEqual(len(blocks), 2)
        for call in blocks:
            self.assertEqual(call[1][2], 0)  # 0x2c6f4: unblock on flush
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.tick()
        self.assertEqual(self.calls_of(BLOCK_EVENTS), [])  # the roster emptied

    def test_inactive_row_flushes_everything(self):
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 1
        self.set_nearby([OTHER])
        self.tick(5)
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 0
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.tick()
        # with the row off even a ped within 40 m is unblocked (0x2c6a0: no distance keep)
        blocks = self.calls_of(BLOCK_EVENTS)
        self.assertEqual(blocks, [(BLOCK_EVENTS, [OTHER[0], OTHER[1], 0, 0], 3)])

    def test_register_does_not_duplicate_entries(self):
        C.c_int.in_dll(self.lib, 'g_selfUndetectable').value = 1
        self.set_nearby([OTHER, OTHER2])
        self.tick(5)  # frame 5: the register scan
        self.assertEqual(len(self.calls_of(BLOCK_EVENTS)), 2)
        C.c_int.in_dll(self.lib, 'calls').value = 0
        self.tick(45)  # frames 15, 25, 35, 45: four more scans of the same two peds
        # the dup check keeps them out of the roster (and the 40 m keep keeps the entries)
        self.assertEqual(self.calls_of(BLOCK_EVENTS), [])


if __name__ == '__main__':
    unittest.main()
