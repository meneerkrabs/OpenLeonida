"""No clip: the movement arithmetic and the exact game calls of self_noclip.c (host only)."""
import ctypes as C
import os
import pathlib
import struct
import subprocess
import tempfile
import unittest

from self_input import MENU, pad_input

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
LOADER = HERE.parent.parent / 'LeonidaLoader' / 'source'

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "self_menu.h"
#include "abilities_more.h"

int in_vehicle, old_valid, new_valid;
void toggle_superman(void) { select_row(87, 0, 1); }
int32_t g_open;
int32_t g_ui_active;
int32_t g_frame;
uint32_t g_padButtons;

FxEntity s_ped = {{11, 22}};
FxVec3 s_pos = {100.0f, 200.0f, 30.0f};
static float s_heading = 0.0f;

int calls;
uint64_t call_handler[64];
uint64_t call_args[64][8];
int call_slots[64];

/* Scripted v0.6 animation registry and script context for am_superman_pose (abilities_more.c):
 * the alias table is absent, the map has four slots and the dictionary hash lands in slot 2, entry 0
 * points at one registry object whose clip list holds the preferred clip, and the context pool has room. */
static _Alignas(16) int32_t s_reg_keys[4] = {-1, -1, 0, -1};
static _Alignas(16) uint8_t s_reg_vals[4 * 12];
static _Alignas(16) uint8_t s_reg_bits[8] = {1};
static _Alignas(16) uintptr_t s_reg_ptrs[2];
static _Alignas(16) uint32_t s_reg_obj[0x60 / 4];
static _Alignas(16) uint8_t s_reg_entry[0x18];
static _Alignas(16) uintptr_t s_reg_list[2];
static _Alignas(16) uint32_t s_pool[8];
static uint32_t s_reg_alias_count, s_reg_map_count = 4, s_reg_obj_count = 1, s_reg_stride = 8;
static int s_room = 1, s_dict_loaded, s_playing, s_clip_known = 1;

void stub_registry(void)
{
    memset(s_reg_vals, 0, sizeof s_reg_vals);
    *(uint32_t*)(s_reg_vals + 0) = AM_SUPERMAN_DICT;
    *(uint32_t*)(s_reg_vals + 4) = 0;
    s_reg_ptrs[0] = (uintptr_t)s_reg_obj;
    s_reg_obj[0x48 / 4] = (uint32_t)(uintptr_t)s_reg_list;
    s_reg_obj[0x48 / 4 + 1] = (uint32_t)((uint64_t)(uintptr_t)s_reg_list >> 32);
    s_reg_obj[0x50 / 4] = s_clip_known ? 1u : 0u;
    s_reg_list[0] = (uintptr_t)s_reg_entry;
    memset(s_reg_entry, 0, sizeof s_reg_entry);
    *(uint32_t*)(s_reg_entry + 0) = AM_SUPERMAN_CLIP_PREF;
    s_pool[3] = 1000;  /* +0xc: in use */
    s_pool[4] = 0;     /* +0x10: + 400 < in use, so there is room */
}
void stub_dict(int loaded, int playing) { s_dict_loaded = loaded; s_playing = playing; }
void stub_room(int on) { s_room = on; }
void stub_clip_known(int known) { s_clip_known = known; stub_registry(); }

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    if (handler == 0x6eeeb50) {
        assert(slots == 3 && args[2] == 0 && out);
        out[0] = in_vehicle;
    }
    if (out) {
        if (handler == 0x70d1830) out[0] = 1;       /* DOES_ANIM_DICT_EXIST */
        if (handler == 0x70d1940) out[0] = (uint64_t)s_dict_loaded; /* HAS_ANIM_DICT_LOADED */
        if (handler == 0x6f63630) out[0] = (uint64_t)s_playing;     /* IS_ENTITY_PLAYING_ANIM */
    }
    if (calls < 64) {
        call_handler[calls] = handler;
        memset(call_args[calls], 0, sizeof call_args[calls]);
        for (int i = 0; i < slots && i < 8; ++i) call_args[calls][i] = args[i];
        call_slots[calls] = slots;
        ++calls;
    }
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y)
{
    uint64_t a = fx_float(x), b = fx_float(y);
    return a | (b << 32);
}
FxVec3 fx_vec3(const uint64_t out[4]) { FxVec3 v; memcpy(&v, out, 12); return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* out) { *out = s_ped; return 1; }
uintptr_t fx_entity_from_handle(const uint64_t* handle)
{
    /* the first owner (11, 22) and the replacement after a character swap (11, 33) */
    assert(handle[0] == 11 && (handle[1] == 22 || handle[1] == 33));
    return handle[1] == 22 ? (old_valid ? 0x20000 : 0) : (new_valid ? 0x30000 : 0);
}
int fx_coords(FxEntity e, FxVec3* out) { (void)e; *out = s_pos; return 1; }
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; return 0; }
uint32_t fx_read32(uintptr_t a)
{
    if (a == AM_REG_ALIAS_COUNT) return s_reg_alias_count;
    if (a == AM_REG_MAP_COUNT) return s_reg_map_count;
    if (a == AM_REG_OBJ_COUNT) return s_reg_obj_count;
    if (a == AM_REG_OBJ_STRIDE) return s_reg_stride;
    uint32_t v; memcpy(&v, (void*)a, 4); return v;
}
uint64_t fx_read64(uintptr_t a)
{
    if (a == AM_REG_ALIAS_TABLE) return 0;
    if (a == AM_REG_MAP_KEYS) return (uintptr_t)s_reg_keys;
    if (a == AM_REG_MAP_VALS) return (uintptr_t)s_reg_vals;
    if (a == AM_REG_OBJ_BITS) return (uintptr_t)s_reg_bits;
    if (a == AM_REG_OBJ_PTRS) return (uintptr_t)s_reg_ptrs;
    if (a == AM_F_CTX_ROOM_POOL) return s_room ? (uintptr_t)s_pool : 0;
    uint64_t v; memcpy(&v, (void*)a, 8); return v;
}
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; }
void fx_write32(uintptr_t a, uint32_t v) { (void)a; (void)v; }
int fx_ray(float ax, float ay, float az, float bx, float by, float bz, const uint64_t* ignore, uint32_t flags,
           float* hit_pos) { (void)ax; (void)ay; (void)az; (void)bx; (void)by; (void)bz; (void)ignore; (void)flags; (void)hit_pos; return 0; }
float nc_test_heading(FxEntity ped) { (void)ped; return s_heading; }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(pad_input() + STUB)
    lib = pathlib.Path(tmp) / 'noclip.so'
    # self_noclip.c calls am_superman_pose (abilities_more.c); its module set comes along like in
    # test_abilities_more.py so every symbol resolves on hosts that refuse undefined ones in a library.
    p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                        '-I' + str(SRC), '-I' + str(LOADER), '-shared', '-fPIC', '-DSELF_NOCLIP_TEST', '-D__attribute__(x)=',
                        *MENU, str(SRC / 'self_noclip.c'), str(SRC / 'abilities_more.c'), str(SRC / 'weapon_funguns.c'),
                        str(SRC / 'loose_rows.c'), str(SRC / 'weapon_inventory2.c'), str(stub), '-o', str(lib)],
                       capture_output=True, text=True, timeout=120)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class Noclip(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        cls.step = cls.lib.self_noclip_step
        cls.step.argtypes = [C.c_void_p, C.c_float, C.c_int, C.c_int, C.c_int, C.c_int, C.c_int, C.c_int, C.c_int,
                             C.c_float, C.c_float]
        cls.step.restype = C.c_int

    def state(self, what):
        return C.c_int32.in_dll(self.lib, what)

    def calls(self):
        return C.c_int.in_dll(self.lib, 'calls').value

    def handlers(self):
        return list((C.c_uint64 * 64).in_dll(self.lib, 'call_handler')[:self.calls()])

    def args(self, i):
        return list((C.c_uint64 * 8 * 64).in_dll(self.lib, 'call_args')[i])

    def reset(self):
        C.c_int.in_dll(self.lib, 'calls').value = 0

    def vec(self, x=0.0, y=0.0, z=0.0):
        return (C.c_float * 3)(x, y, z)

    def test_heading_zero_moves_along_y(self):
        v = self.vec(0, 0, 5)
        self.assertEqual(self.step(v, 0.0, 1, 0, 0, 0, 0, 0, 0, 6.0, 1.0 / 60), 1)
        self.assertAlmostEqual(v[0], 0.0, places=4)
        self.assertAlmostEqual(v[1], 0.1, places=4)
        self.assertAlmostEqual(v[2], 5.0, places=4)

    def test_heading_ninety_moves_along_x(self):
        v = self.vec()
        self.step(v, 1.57079633, 1, 0, 0, 0, 0, 0, 0, 6.0, 1.0 / 60)
        self.assertAlmostEqual(v[0], 0.1, places=4)
        self.assertAlmostEqual(v[1], 0.0, places=3)   # Taylor cos is exact to about 1e-4

    def test_diagonal_is_not_faster(self):
        v = self.vec()
        self.step(v, 0.0, 1, 0, 0, 1, 0, 0, 0, 6.0, 1.0 / 60)
        self.assertAlmostEqual(v[0] ** 2 + v[1] ** 2, 0.01, places=5)

    def test_vertical_fast_and_idle(self):
        v = self.vec()
        self.step(v, 0.0, 0, 0, 0, 0, 1, 0, 0, 6.0, 1.0 / 60)
        self.assertAlmostEqual(v[2], 0.1, places=5)
        self.step(v, 0.0, 0, 0, 0, 0, 0, 1, 0, 6.0, 1.0 / 60)
        self.assertAlmostEqual(v[2], 0.0, places=5)
        w = self.vec()
        self.step(w, 0.0, 1, 0, 0, 0, 0, 0, 1, 6.0, 1.0 / 60)
        self.assertAlmostEqual(w[1], 0.4, places=4)
        u = self.vec(1, 2, 3)
        self.assertEqual(self.step(u, 0.0, 0, 0, 0, 0, 0, 0, 0, 6.0, 1.0 / 60), 0)
        self.assertEqual(list(u), [1, 2, 3])

    def test_tick_collides_moves_and_restores(self):
        lib = self.lib
        self.reset()
        self.state('g_selfNoClip').value = 0
        lib.self_noclip_tick()
        self.assertEqual(self.calls(), 0)                                   # off: no game call at all

        self.state('g_selfNoClip').value = 1
        C.c_int32.in_dll(lib, 'g_selfNoClipSpeed').value = 1   # Normal = 6 m/s
        C.c_uint32.in_dll(lib, 'g_padButtons').value = 0
        lib.self_noclip_tick()                                              # enable: collision off, then hold
        self.assertEqual(self.handlers(), [0x6f76c60, 0x6f753e0])
        self.assertEqual(self.args(0)[:3], [11, 22, 0])                     # collision off
        hold = self.args(1)
        self.assertEqual((hold[0], hold[1]), (11, 22))
        holdf = [struct.unpack('<f', struct.pack('<I', (hold[2] >> (32 * k)) & 0xffffffff))[0] for k in (0, 1)]
        holdz = struct.unpack('<f', struct.pack('<I', hold[3] & 0xffffffff))[0]
        self.assertEqual([round(v, 2) for v in holdf] + [round(holdz, 2)], [100.0, 200.0, 30.0])

        self.reset()
        C.c_uint32.in_dll(lib, 'g_padButtons').value = 0x0010               # D-pad up: forward, heading 0 = +Y
        lib.self_noclip_tick()
        self.assertEqual(self.handlers(), [0x6f753e0])                     # one absolute position per tick
        a = self.args(0)
        x, y = (struct.unpack('<f', struct.pack('<I', (a[2] >> (32 * k)) & 0xffffffff))[0] for k in (0, 1))
        z = struct.unpack('<f', struct.pack('<I', a[3] & 0xffffffff))[0]
        self.assertAlmostEqual(x, 100.0, places=3)
        self.assertAlmostEqual(y, 200.3, places=3)   # dt = 1/20 s (20 scriptticks per seconde, op de console gemeten)
        self.assertAlmostEqual(z, 30.0, places=3)
        self.reset()
        lib.self_noclip_tick()                                             # no input still sets the held position
        self.assertEqual(self.handlers(), [0x6f753e0])
        self.assertEqual(lib.self_noclip_state(), 1)

        self.reset()
        self.state('g_selfNoClip').value = 0
        lib.self_noclip_tick()                                              # undo: collision back on
        self.assertEqual(self.handlers(), [0x6f76c60])
        self.assertEqual(self.args(0)[:3], [11, 22, 1])
        self.assertEqual(lib.self_noclip_state(), 0)


    def test_superman_fallback_is_on_foot_only(self):
        tick = self.lib.self_noclip_tick
        self.reset()
        self.lib.toggle_superman()
        self.state('in_vehicle').value = 1
        tick()
        self.assertEqual(self.handlers(), [0x6eeeb50])
        self.state('in_vehicle').value = 0
        self.reset()
        self.state('g_padButtons').value = 0x0800  # R1
        tick()
        self.assertEqual(self.handlers(), [0x6eeeb50, 0x6f76c60, 0x6f753e0])
        self.assertEqual(self.args(1)[:3], [11, 22, 0])
        self.assertAlmostEqual(self.height(2), 30.6, places=3)
        self.reset()
        self.state('g_padButtons').value = 0x0402  # L1 + L3
        tick()
        self.assertEqual(self.handlers(), [0x6eeeb50, 0x6f753e0])
        self.assertAlmostEqual(self.height(1), 28.2, places=3)
        self.reset()
        self.state('in_vehicle').value = 1
        tick()
        self.assertEqual(self.handlers(), [0x6eeeb50, 0x6f76c60])
        self.assertEqual(self.args(1)[:3], [11, 22, 1])
        self.reset()
        self.lib.toggle_superman()
        tick()
        self.assertEqual(self.handlers(), [])

    def test_superman_reanchors_after_character_swap(self):
        tick = self.lib.self_noclip_tick
        self.lib.toggle_superman()
        tick()
        self.reset()
        tick()  # holding position without input
        self.assertEqual(self.handlers(), [0x6eeeb50, 0x6f753e0])
        self.assertAlmostEqual(self.height(1), 30.0)
        self.reset()
        self.state('old_valid').value = 1
        self.ped[1] = 33
        self.pos[2] = 90
        tick()
        self.assertEqual(self.handlers(), [0x6eeeb50, 0x6f76c60, 0x6f76c60, 0x6f753e0])
        self.assertEqual(self.args(1)[:3], [11, 22, 1])
        self.assertEqual(self.args(2)[:3], [11, 33, 0])
        self.assertAlmostEqual(self.height(3), 90.0)
        self.reset()
        self.lib.toggle_superman()
        tick()
        tick()
        self.assertEqual(self.handlers(), [0x6f76c60])
        self.assertEqual(self.args(0)[:3], [11, 33, 1])

    def test_superman_off_does_not_restore_on_replacement(self):
        self.lib.toggle_superman()
        self.lib.self_noclip_tick()
        self.reset()
        self.ped[0] = 55
        self.lib.toggle_superman()
        self.lib.self_noclip_tick()
        self.assertEqual(self.handlers(), [])  # old handle no longer resolves

    # ---- Superman pose: v0.6 FUN_0019a193 through am_superman_pose, coupled to the fallback flight ----
    DICT_EXISTS, DICT_REQUEST, DICT_LOADED, PLAYING, TASK_PLAY, CLEAR_TASKS, DICT_RELEASE = (
        0x70d1830, 0x70d12e0, 0x70d1940, 0x6f63630, 0x713e140, 0x711db30, 0x70d0d30)

    def pose_setup(self):
        lib = self.lib
        lib.stub_registry()
        lib.stub_dict(0, 0)
        lib.stub_room(1)
        self.pose = lib.self_superman_pose_tick

    def test_superman_pose_follows_the_flight_and_releases_on_the_same_ped(self):
        self.pose_setup()
        lib, tick, pose = self.lib, self.lib.self_noclip_tick, self.pose
        pose()
        self.assertEqual(self.handlers(), [])  # no flight: no pose call at all
        self.state('g_selfNoClip').value = 1                   # No clip only: the pose is Superman's
        tick()
        self.reset()
        pose()
        self.assertEqual(self.handlers(), [])
        self.state('g_selfNoClip').value = 0
        tick()
        self.reset()

        lib.toggle_superman()
        tick()                                                  # flight applies on the ped (11, 22)
        self.reset()
        pose()                                                  # state 0: the dictionary exists -> request it
        self.assertEqual(self.handlers(), [self.DICT_EXISTS, self.DICT_REQUEST])
        self.assertEqual(self.args(0)[:2], [0x7acdb4fa, 0])
        self.assertEqual(self.args(1)[:2], [0x7acdb4fa, 0])
        self.assertEqual(lib.self_superman_pose_state(), 1)
        for _ in range(14):                                     # frames 2..15: one loaded query at frame 2
            pose()
        self.assertEqual(self.handlers(), [self.DICT_EXISTS, self.DICT_REQUEST, self.DICT_LOADED])
        self.assertEqual(self.args(2)[:2], [0x7acdb4fa, 0])
        self.assertEqual(lib.self_superman_pose_state(), 1)    # not loaded: keep waiting

        lib.stub_dict(1, 0)                                     # frame 17: loaded, registry, not playing -> play
        self.reset()
        for _ in range(15):
            pose()
        self.assertEqual(self.handlers(), [self.DICT_LOADED, self.PLAYING, self.TASK_PLAY])
        self.assertEqual(self.args(1)[:5], [11, 22, 0x7acdb4fa, 0x44e21c90, 1])   # {ped, dict, preferred clip, 1}
        self.assertEqual(self.args(2)[:2], [11, 22])                            # TASK_PLAY_ANIM {ped, &block}
        self.assertEqual(lib.self_superman_pose_state(), 2)
        block = self.args(2)[2]
        self.assertEqual([C.c_uint32.from_address(block + o).value for o in (0x08, 0x0c)], [0x7acdb4fa, 0x44e21c90])
        self.assertEqual([C.c_uint32.from_address(block + o).value for o in (0x14, 0x18)], [0x3f800000, 0x3f800000])
        self.assertEqual([C.c_uint32.from_address(block + o).value for o in (0x20, 0x24, 0x50)], [0x3e800000, 0x3e800000, 0x3e800000])
        self.assertEqual(C.c_uint64.from_address(block + 0x38).value, 1)        # looped

        lib.stub_dict(1, 1)                                     # frame 32: already playing -> no second task
        self.reset()
        for _ in range(15):
            pose()
        self.assertEqual(self.handlers(), [self.DICT_LOADED, self.PLAYING])

        self.state('old_valid').value = 1                       # off: clear the task on the owner, release the dict
        lib.toggle_superman()
        tick()
        self.reset()
        pose()
        self.assertEqual(self.handlers(), [0x6eeeb50, self.CLEAR_TASKS, self.DICT_RELEASE])
        self.assertEqual(self.args(0)[:3], [11, 22, 0])         # the owner's vehicle query
        self.assertEqual(self.args(1)[:4], [11, 22, 0, 0])      # CLEAR_PED_TASKS {owner, 0, 0}
        self.assertEqual(self.args(2)[:2], [0x7acdb4fa, 0])
        self.assertEqual(lib.self_superman_pose_state(), 0)
        self.reset()
        pose()
        self.assertEqual(self.handlers(), [])                   # released once

    def test_superman_pose_without_room_or_clip_waits_and_a_vehicle_skips_the_clear(self):
        self.pose_setup()
        lib, tick, pose = self.lib, self.lib.self_noclip_tick, self.pose
        lib.stub_dict(1, 0)
        lib.toggle_superman()
        tick()
        self.reset()
        pose()                                                  # frame 1: request
        self.reset()
        lib.stub_room(0)                                        # no script context room
        for _ in range(16):                                     # frames 2..17: two loaded queries, both without a task
            pose()
        self.assertEqual(self.handlers(), [self.DICT_LOADED, self.PLAYING] * 2)
        self.assertEqual(lib.self_superman_pose_state(), 1)
        self.reset()
        for _ in range(15):                                     # frames 18..32: the frame-32 check only
            pose()
        self.assertEqual(self.handlers(), [self.DICT_LOADED, self.PLAYING])   # registry and context checked, no task

        lib.stub_clip_known(0)                                  # the dictionary has no clips at all
        lib.stub_room(1)
        lib.toggle_superman()                                   # off: state 1 only releases the dictionary
        tick()
        self.reset()
        pose()
        self.assertEqual(self.handlers(), [self.DICT_RELEASE])

        lib.toggle_superman()                                   # on again: a fresh flight, a fresh frame word
        tick()
        self.reset()
        pose()                                                  # frame 1: request
        self.reset()
        for _ in range(16):                                     # frames 2..17: two queries, no clip to choose
            pose()
        self.assertEqual(self.handlers(), [self.DICT_LOADED] * 2)
        self.assertEqual(lib.self_superman_pose_state(), 1)

        lib.stub_clip_known(1)                                  # frame 32: the clip is there again, the task starts
        self.reset()
        for _ in range(15):                                     # frames 18..32
            pose()
        self.assertEqual(self.handlers(), [self.DICT_LOADED, self.PLAYING, self.TASK_PLAY])
        self.assertEqual(lib.self_superman_pose_state(), 2)

        self.state('old_valid').value = 1
        self.state('in_vehicle').value = 1                      # the owner entered a vehicle: no task clear
        tick()                                                  # the fallback ends the flight
        self.reset()
        pose()
        self.assertEqual(self.handlers(), [0x6eeeb50, self.DICT_RELEASE])
        self.assertEqual(self.args(0)[:3], [11, 22, 0])

    def test_superman_pose_never_moves_to_a_replacement_ped(self):
        self.pose_setup()
        lib, tick, pose = self.lib, self.lib.self_noclip_tick, self.pose
        lib.stub_dict(1, 0)
        lib.toggle_superman()
        tick()
        pose()
        for _ in range(16):                                     # frame 17: playing on (11, 22)
            pose()
        self.assertEqual(lib.self_superman_pose_state(), 2)
        self.reset()
        self.state('old_valid').value = 1
        self.ped[1] = 33                                        # character swap: (11, 22) -> (11, 33)
        tick()                                                  # the fallback restores the old owner and flies the new one
        self.reset()
        pose()
        self.assertEqual(self.handlers(), [0x6eeeb50, self.CLEAR_TASKS, self.DICT_RELEASE, self.DICT_EXISTS,
                                          self.DICT_REQUEST])
        self.assertEqual(self.args(0)[:2], [11, 22])            # the clear goes to the posed ped
        self.assertEqual(self.args(3)[:2], [0x7acdb4fa, 0])     # the request restarts for the new flight
        self.assertEqual(lib.self_superman_pose_state(), 1)
        self.reset()
        self.state('old_valid').value = 0
        self.ped[0] = 55                                        # the replacement itself disappears
        self.state('in_vehicle').value = 1
        tick()
        self.reset()
        pose()
        self.assertEqual(self.handlers(), [self.DICT_RELEASE])  # a dead owner gets no task clear at all

    def height(self, index):
        return struct.unpack('<f', struct.pack('<I', self.args(index)[3] & 0xffffffff))[0]

    def setUp(self):
        self.state('g_selfSuperman').value = 0
        self.state('g_selfNoClip').value = 0
        self.ped = (C.c_uint64 * 2).in_dll(self.lib, 's_ped')
        self.ped[:] = (11, 22)
        self.pos = (C.c_float * 3).in_dll(self.lib, 's_pos')
        self.pos[2] = 30
        self.state('old_valid').value = 0
        self.state('new_valid').value = 0
        self.state('in_vehicle').value = 0
        self.state('g_padButtons').value = 0
        self.lib.self_noclip_tick()
        self.lib.self_superman_pose_tick()   # releases a pose an earlier test left on its owner
        self.lib.stub_dict(0, 0)
        self.lib.stub_room(1)
        self.lib.stub_clip_known(1)
        self.lib.stub_registry()
        self.reset()

if __name__ == '__main__':
    unittest.main()
