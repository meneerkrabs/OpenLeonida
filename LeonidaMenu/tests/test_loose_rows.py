"""loose_rows.c: addresses, slots, lanes and constants of twelve loose v0.6 rows (host only).

Pinned against leonida06-menu.elf. Runtime handler = dispatcher immediate + 0x400000. When the ELF is
present (~/.hermes/cache/scratch/leonida06-menu.elf) the pins are also checked against the disassembly,
and tools/v06_port.py --verify must report 0 mismatches for loose_rows.h."""
import ctypes as C
import json
import os
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ROOT = HERE.parent.parent
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
BIAS = 0x400000

# ---- pinned handlers (runtime) with the .text offset of the "movl $imm,%edi" that loads them ----
HANDLERS = {
    'LR_H_SET_POS': (0x6f753e0, 0x5e849), 'LR_H_COLLISION': (0x6f76c60, 0x6accc),
    'LR_H_IS_SWIMMING': (0x70393b0, 0x404ca), 'LR_H_SPEED_VECTOR': (0x6f64340, 0x40514),
    'LR_H_GET_COORDS': (0x6f5d2e0, 0x405bf), 'LR_H_PLACE': (0x6f69ae0, 0x406b1),
    'LR_H_RAY_START': (0x70d06f0, 0x5ec4d), 'LR_H_RAY_RESULT': (0x70cf0a0, 0x5ecbb),
    'LR_H_PROOF_GET': (0x6f5df30, 0x6e9c1), 'LR_H_PROOF_GET2': (0x6f64fb0, 0x6e9d4),
    'LR_H_PROOF_SET': (0x6f5ea90, 0x6eaae), 'LR_H_CAN_BE_DAMAGED': (0x6f65820, 0x6ead3),
    'LR_H_PIN_FLAG': (0x703b800, 0x6eb06), 'LR_H_EXPLOSION': (0x6f54b00, 0x6ea58),
    'LR_H_BONE_INDEX': (0x6f69dd0, 0x9b882), 'LR_H_FX_START': (0x6f50510, 0x9b8ce),
    'LR_H_FX_STOP': (0x6f4e940, 0x9b977), 'LR_H_FX_ALIVE': (0x6f4eaa0, 0x9deb1),
    'LR_H_ASSET_READY': (0x70d25f0, 0x9b99a), 'LR_H_ASSET_SELECT': (0x6f4f880, 0x9b9b1),
    'LR_H_DETACH': (0x6f5b310, 0x6486e), 'LR_H_UFO_ATTACH': (0x6f63bb0, 0x5f08),
    'LR_H_UFO_PROP': (0x6f641e0, 0x5ef0), 'LR_H_UFO_BANK': (0x70d1e10, 0x5972),
    'LR_H_HUD_WEAPON_ID': (0x717d7e0, 0x5c1c2), 'LR_H_DECAL_A': (0x7043c40, 0x34b87),
    'LR_H_DECAL_B': (0x7055e90, 0x34bbc),
}
PLAIN = {  # plain game functions: address, call site in the menu ELF
    'LR_F_CONTEXT_GATE': 0x2cd14d0, 'LR_F_CROUCH_RESOLVE': 0x411500, 'LR_F_CROUCH_SET': 0x2b2b600,
    'LR_H_FX_START_NOVEH': 0x6f50fe0, 'LR_H_ASSET_REQUEST': 0x70d2140,
}
H = {k: v[0] for k, v in HANDLERS.items()}


def f32(u):
    return struct.unpack('<f', struct.pack('<I', u & 0xFFFFFFFF))[0]


def u32(f):
    return struct.unpack('<I', struct.pack('<f', f))[0]


def header_defines():
    out = {}
    for m in re.finditer(r'#define\s+(LR_\w+)\s+(0x[0-9a-fA-F]+|\d+)u?\b', (SRC / 'loose_rows.h').read_text()):
        out[m.group(1)] = int(m.group(2), 0)
    return out


STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "weapon_inventory2.h"
#include "loose_rows.h"

int ncalls; uint64_t ch[64]; int cs[64]; uint64_t ca[64][16];
int nrays; float rayv[8][6]; uint32_t rayflags[8]; uint64_t rayign[8][2];
uint64_t world_result[4]; int swimming = 1; int ray_hit = 0; float vel[3] = {2.f, 0.f, 0.f}, pos[3] = {10.f, 20.f, 5.f};
uint8_t mem[1 << 16]; uintptr_t membase = 0x10000;
int ctx = 1; int ready = 1; uint64_t crouch_calls;

void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4])
{
	if (ncalls < 64) { ch[ncalls] = h; cs[ncalls] = n; memset(ca[ncalls], 0, sizeof ca[ncalls]);
		for (int i = 0; i < n && i < 16; i++) ca[ncalls][i] = a ? a[i] : 0;
		ncalls++;
	}
	if (!out) return;
	memset(out, 0, 32);
	if (h == 0x70393b0u) out[0] = (uint64_t)swimming;
	if (h == 0x6f64340u) { uint32_t x, y, z; memcpy(&x, &vel[0], 4); memcpy(&y, &vel[1], 4); memcpy(&z, &vel[2], 4); out[0] = x | ((uint64_t)y << 32); out[1] = z; }
	if (h == 0x6f5d2e0u) { uint32_t x, y, z; memcpy(&x, &pos[0], 4); memcpy(&y, &pos[1], 4); memcpy(&z, &pos[2], 4); out[0] = x | ((uint64_t)y << 32); out[1] = z; }
	if (h == 0x70d25f0u) out[0] = (uint64_t)ready;
	if (h == 0x6f50510u) out[0] = 777;
	if (h == 0x6f4eaa0u) out[0] = 1;
	if (h == 0x6f5df30u) out[0] = 0x05;
	if (h == 0x6f64fb0u) out[0] = 0x03;
	if (h == 0x6f69dd0u) out[0] = 4;
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { return fx_float(x) | (fx_float(y) << 32); }
FxVec3 fx_vec3(const uint64_t o[4]) { FxVec3 v; uint32_t xy = (uint32_t)o[0], z = (uint32_t)o[1]; memcpy(&v.x, &xy, 4); memcpy(&v.y, (char*)&o[0] + 4, 4); memcpy(&v.z, &z, 4); return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* o) { o->slot[0] = 11; o->slot[1] = 22; return 1; }
int fx_ray(float ax, float ay, float az, float bx, float by, float bz, const uint64_t* ign, uint32_t flags, float* hp)
{
	if (nrays < 8) { float v[6] = {ax, ay, az, bx, by, bz}; memcpy(rayv[nrays], v, sizeof v); rayflags[nrays] = flags;
		rayign[nrays][0] = ign ? ign[0] : 0; rayign[nrays][1] = ign ? ign[1] : 0; nrays++; }
	(void)hp; return ray_hit;
}
uint64_t fx_call(uintptr_t fn, const uint64_t* a, int n) { (void)a; (void)n; if (fn == 0x2cd14d0u) return (uint64_t)ctx; return 0; }
uint64_t fx_read64(uintptr_t a) { uint64_t v = 0; if (a >= membase && a + 8 <= membase + sizeof mem) memcpy(&v, mem + (a - membase), 8); return v; }
uint32_t fx_read32(uintptr_t a) { uint32_t v = 0; if (a >= membase && a + 4 <= membase + sizeof mem) memcpy(&v, mem + (a - membase), 4); return v; }
void fx_write32(uintptr_t a, uint32_t v) { if (a >= membase && a + 4 <= membase + sizeof mem) memcpy(mem + (a - membase), &v, 4); ca[63][0] = a; }
void fx_write16(uintptr_t a, uint16_t v) { if (a >= membase && a + 2 <= membase + sizeof mem) memcpy(mem + (a - membase), &v, 2); }
uintptr_t fx_entity_from_handle(const uint64_t* h) { return h && (h[0] | h[1]) ? 0x1000 + (uintptr_t)h[0] : 0; }

void reset(void) { ncalls = 0; nrays = 0; memset(mem, 0, sizeof mem); ctx = 1; ready = 1; swimming = 1; ray_hit = 0; }
/* thin trampolines with flat ABIs for ctypes */
void t_fastswim(int level) { lr_fastswim_tick(level); }
int t_plan(int level, const float* v, const float* p, float* out) { LrSwimPlan pl; int r = lr_fastswim_plan(level, v, p, &pl); memcpy(out, pl.end, 12); memcpy(out + 3, pl.target, 12); return r; }
void t_place(uint64_t e0, uint64_t e1, float x, float y, float z, uint64_t* a) { lr_place_args((FxEntity){{e0, e1}}, x, y, z, a); }
void t_sup(uint64_t e0, uint64_t e1, float x, float y, float z, float hd, uint64_t* a) { lr_superman_place_args((FxEntity){{e0, e1}}, x, y, z, hd, a); }
void t_coll(uint64_t e0, uint64_t e1, int on, uint64_t* a) { lr_collision_args((FxEntity){{e0, e1}}, on, a); }
void t_anim(uint64_t e0, uint64_t e1, uint32_t anim, uint64_t* a) { lr_superman_anim_check_args((FxEntity){{e0, e1}}, anim, a); }
void t_hulk(uint32_t* owned, uint32_t* shadow, int hulk, int32_t* f) { LrHulk h = {*owned, *shadow}; int32_t* p[5] = {f, f + 1, f + 2, f + 3, f + 4}; lr_hulk_tick(&h, hulk, p); *owned = h.owned; *shadow = h.shadow; }
void t_blood(int32_t* applied, uint32_t* sv, int choice) { LrBlood b; memcpy(&b, sv, sizeof b); b.applied = *applied; lr_blood_tick(&b, choice); *applied = b.applied; memcpy(sv, &b, sizeof b); }
int t_pm(int arg, uint32_t hash) { return (int)lr_pm_slot_request(arg, hash); }
int t_crouch(void) { uint64_t h[2] = {1, 2}; return lr_crouch_set(h, 1); }
void t_expl(uint64_t o0, uint64_t o1, float x, float y, float z, uint64_t* a) { uint64_t o[2] = {o0, o1}; float p[3] = {x, y, z}; lr_explosion_args(o, p, a); }
void t_swap_begin(int ff, int pin, uint32_t tick, int vf) { static LrSwap s; uint64_t h[2] = {5, 6}; float p[3] = {1, 2, 3}; lr_swap_begin(&s, h, p, ff, pin, tick, 1, vf); }
int t_swap_tick(uint32_t tick, uint64_t p0) { static LrSwap s2; uint64_t h[2] = {5, 6}, pl[2] = {p0, 6}; float p[3] = {1, 2, 3}; if (!s2.active) lr_swap_begin(&s2, h, p, 0, 1, 100, 1, 0); int a0 = s2.active; ncalls = 0; lr_swap_tick(&s2, pl, tick); return a0 * 10 + s2.active; }
void t_ghost(int ghost, int body, int wheel, uint32_t tick) { static LrGhost g; FxEntity ped = {{11, 22}}, veh = {{33, 44}}; lr_ghost_tick(&g, ped, veh, ghost, body, wheel, 10, 0, tick); }
void t_fxargs(uint32_t eff, uint64_t e0, uint64_t e1, int64_t bone, float scale, uint64_t* a) { lr_fx_start_args(eff, (FxEntity){{e0, e1}}, bone, scale, a); }
void t_ufo(uint64_t h0, uint64_t h1, uint64_t* a) { uint64_t h[2] = {h0, h1}; lr_ufo_detach_args(h, a); }
int t_ufo_forget(void) { uint64_t t[16][2] = {{1, 2}, {3, 4}, {5, 6}}; uint64_t h[2] = {3, 4}; lr_ufo_forget(t, h); return (int)(t[0][0] + t[1][0] + t[2][0]); }
uint32_t hudw[0x400 / 4]; uint32_t* lookup(uint32_t id) { return id == 7 ? hudw : 0; }
int t_hud(WiHud* h, int choice, uint32_t tick, int have, uint32_t id) { return lr_hud_step(h, choice, tick, have, id, lookup); }
int t_san(const char* s, char* d) { return lr_console_sanitize(d, s, 0x20); }
int t_accept(const char* s) { return lr_console_name_accept(s); }
int t_probe(int tick) { static LrConsole c; c.last_probe = 0; return lr_console_gate_due(&c, (uint32_t)tick); }
const char* t_eff(const char* typed, const char* con) { static LrConsole c; memset(&c, 0, sizeof c); strcpy(c.typed, typed); strcpy(c.console, con); return lr_console_name_effective(&c); }
int t_cmd4(char* typed, char* con, uint32_t tick, uint32_t* lp) { LrConsole c; memset(&c, 0, sizeof c); strcpy(c.typed, typed); strcpy(c.console, con); lr_console_command4(&c, tick); *lp = c.last_probe; return c.typed[0] | c.console[0]; }
"""


class LooseRows(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        stub = pathlib.Path(cls.tmp.name) / 'stub.c'
        stub.write_text(STUB)
        so = pathlib.Path(cls.tmp.name) / 'lr.so'
        p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I' + str(SRC),
                            '-shared', '-fPIC', str(SRC / 'loose_rows.c'), str(SRC / 'weapon_inventory2.c'), str(stub),
                            '-lm', '-o', str(so)], capture_output=True, text=True, timeout=120)
        if p.returncode:
            raise AssertionError(p.stderr)
        cls.lib = C.CDLL(str(so))
        cls.d = header_defines()

    def setUp(self):
        self.lib.reset()

    def rec(self):
        n = C.c_int.in_dll(self.lib, 'ncalls').value
        h = (C.c_uint64 * 64).in_dll(self.lib, 'ch')
        s = (C.c_int * 64).in_dll(self.lib, 'cs')
        a = (C.c_uint64 * 16 * 64).in_dll(self.lib, 'ca')
        return [(h[i], s[i], list(a[i])) for i in range(n)]

    def args(self, n):
        return (C.c_uint64 * n)()

    # ---- header pins ----
    def test_handler_defines_match_pins(self):
        for name, (addr, _site) in HANDLERS.items():
            self.assertEqual(self.d[name], addr, name)
        for name, addr in PLAIN.items():
            self.assertEqual(self.d[name], addr, name)

    def test_constants(self):
        d = self.d
        self.assertEqual(d['LR_K_SWIM_RAY_FLAGS'], 19)
        self.assertEqual(d['LR_K_PLACE_FLAGS'], 1)
        self.assertEqual(d['LR_K_EXPLOSION_SHAKE'], 0x3ecccccd)
        self.assertEqual(d['LR_K_EXPLOSION_DAMAGE'], 0x3f800000)
        self.assertEqual(d['LR_K_PROOF_ON_VALUE'], 0xff)
        self.assertEqual(d['LR_K_FX_BANK'], 0xb7b61ed2)
        self.assertEqual(d['LR_K_FX_FIRE'], 0x64c8155a)
        self.assertEqual((d['LR_K_GROUP_PERIOD'], d['LR_K_GROUP_HANDLES']), (30, 4))
        self.assertEqual((d['LR_K_HUD_PERIOD'], d['LR_K_HUD_FIELD_A'], d['LR_K_HUD_FIELD_B']), (10, 0x254, 0x258))
        self.assertEqual((d['LR_K_PM_ACTION'], d['LR_K_PM_ARG_JASON'], d['LR_K_PM_ARG_LUCIA']), (52, 20, 21))
        self.assertEqual((d['LR_K_PM_REQ_LOADED'], d['LR_K_PM_REQ_OTHER']), (12, 2))
        self.assertEqual((d['LR_K_PM_HASH_JASON'], d['LR_K_PM_HASH_LUCIA']), (0xe472b687, 0xae2449ef))
        self.assertEqual((d['LR_K_CONSOLE_ACTION'], d['LR_K_CONSOLE_ARG'], d['LR_K_CONSOLE_PERIOD']), (57, 4, 300))
        self.assertEqual(d['LR_K_SUPERMAN_DICT'], 0x7acdb4fa)
        self.assertEqual((d['LR_K_CROUCH_CTRL_ID'], d['LR_K_CROUCH_CTRL_PTR'], d['LR_K_CROUCH_CTRL_OBJ'],
                          d['LR_K_CROUCH_OBJ_FLAG'], d['LR_K_CROUCH_CTRL_MODE'], d['LR_K_CROUCH_CTRL_TIMER']),
                         (0x6628, 0x6630, 0x1eb0, 0x48a, 0x18, 0x54))
        self.assertEqual((d['LR_BLOOD_ADDR_F1'], d['LR_BLOOD_ADDR_F2'], d['LR_BLOOD_ADDR_B1'], d['LR_BLOOD_ADDR_B2']),
                         (0xdb733f4, 0xd1c6644, 0xdb733f8, 0xdb733f9))
        self.assertEqual((d['LR_CONSOLE_FLAGS'], d['LR_CONSOLE_LOGIN'], d['LR_CONSOLE_SLOTS'], d['LR_F_USER_OBJECT'],
                          d['LR_K_USER_NAME']), (0xaf21100, 0xe827340, 0xe826d80, 0x478880, 0x14c))

    def test_call_table(self):
        n = C.c_uint.in_dll(self.lib, 'lr_call_count').value
        self.assertEqual(n, 24)
        tab = (C.c_uint8 * 12 * n).in_dll(self.lib, 'lr_calls')
        rows = []
        for i in range(n):
            raw = bytes(tab[i])
            rows.append((raw[0], raw[1], struct.unpack('<I', raw[4:8])[0], struct.unpack('<I', raw[8:12])[0]))
        self.assertIn((1, 8, 0x406b9, 0x6f69ae0), rows)        # Fast swim placement, 8 slots
        self.assertIn((1, 3, 0x4051f, 0x6f64340), rows)
        self.assertIn((2, 14, 0x9b8e7, 0x6f50510), rows)       # Ghost rider fx start, 14 slots
        self.assertIn((5, 9, 0x6ea60, 0x6f54b00), rows)        # Pinball explosion, 9 slots
        self.assertIn((7, 14, 0x5f13, 0x6f63bb0), rows)        # UFO attach, 14 slots
        self.assertIn((8, 5, 0x5c1ca, 0x717d7e0), rows)

    def test_row_info_inert_blockers(self):
        self.lib.lr_row_info.restype = C.c_void_p
        self.lib.lr_row_info.argtypes = [C.c_int]
        self.assertIsNone(self.lib.lr_row_info(99))
        # {u8 row, u8 state, pad, 3 pointers}: state byte at offset 1
        states = [C.cast(self.lib.lr_row_info(i), C.POINTER(C.c_uint8))[1] for i in range(12)]
        self.assertEqual(states, [1, 2, 1, 2, 0, 1, 1, 0, 1, 0, 0, 1])
        for i in range(12):
            blocker = C.cast(self.lib.lr_row_info(i) + 24, C.POINTER(C.c_char_p))[0]
            if states[i] != 2:
                self.assertTrue(blocker and len(blocker) > 20, i)

    # ---- Superman / No clip wrappers ----
    def test_superman_place_and_collision_lanes(self):
        a = self.args(8)
        self.lib.t_sup(11, 22, C.c_float(1.5), C.c_float(2.5), C.c_float(3.5), C.c_float(0.25), a)
        self.assertEqual(list(a)[:2], [11, 22])
        self.assertEqual(a[2], u32(1.5) | (u32(2.5) << 32))
        self.assertEqual(a[3], u32(3.5))
        self.assertEqual(a[4], u32(0.25))
        self.assertEqual(list(a)[5:], [0, 0, 0])
        b = self.args(4)
        self.lib.t_coll(11, 22, 0, b)
        self.assertEqual(list(b), [11, 22, 1, 0])  # toggle 0 -> ecx = 1 (collision off)
        self.lib.t_coll(11, 22, 1, b)
        self.assertEqual(list(b), [11, 22, 0, 0])

    def test_superman_pose_check_lanes(self):
        a = self.args(5)
        self.lib.t_anim(11, 22, 0x1234, a)
        self.assertEqual(list(a), [11, 22, 0x7acdb4fa, 0x1234, 1])

    def test_flight_gate(self):
        g = self.lib.lr_flight_gate
        self.assertEqual([g(0, 0, 1), g(1, 0, 1), g(0, 1, 1), g(1, 1, 0)], [0, 1, 1, 0])

    # ---- Fast swim ----
    def test_fastswim_placement_slots_follow_the_elf(self):
        a = self.args(8)
        self.lib.t_place(11, 22, C.c_float(1.0), C.c_float(2.0), C.c_float(3.0), a)
        # vmovss 0xd38b4 (not a broadcast): slot 4 = 1, slots 5..7 = 0
        self.assertEqual(list(a)[4:], [1, 0, 0, 0])

    def test_fastswim_plan_math(self):
        out = (C.c_float * 6)()
        v = (C.c_float * 3)(2.0, 0.0, 0.0)
        p = (C.c_float * 3)(10.0, 20.0, 5.0)
        self.assertEqual(self.lib.t_plan(1, v, p, out), 1)
        t = f32(0x3d088889)
        self.assertAlmostEqual(out[0], 10.0 + 1.5 * t * 2.0, places=5)  # 1.5x reach on xy only
        self.assertAlmostEqual(out[3], 10.0 + t * 2.0, places=5)
        v2 = (C.c_float * 3)(100.0, 0.0, 0.0)                           # cap: at most 1 m per tick
        self.lib.t_plan(3, v2, p, out)
        self.assertAlmostEqual(out[3], 11.0, places=4)
        v3 = (C.c_float * 3)(0.3, 0.0, 0.0)
        self.assertEqual(self.lib.t_plan(1, v3, p, out), 0)             # |v| < 0.5 skips
        self.assertEqual(self.lib.t_plan(0, v, p, out), 0)
        self.assertEqual(self.lib.t_plan(4, v, p, out), 0)

    def test_fastswim_tick_call_sequence(self):
        self.lib.t_fastswim(2)
        rec = self.rec()
        self.assertEqual([r[0] for r in rec], [H['LR_H_IS_SWIMMING'], H['LR_H_SPEED_VECTOR'], H['LR_H_GET_COORDS'], H['LR_H_PLACE']])
        self.assertEqual([r[1] for r in rec], [2, 3, 3, 8])
        self.assertEqual(rec[1][2][2], 0)   # GET_ENTITY_SPEED_VECTOR {ped, 0}
        self.assertEqual(rec[2][2][2], 1)   # GET_ENTITY_COORDS {ped, 1}
        self.assertEqual(C.c_int.in_dll(self.lib, 'nrays').value, 1)
        self.assertEqual(C.c_uint32.in_dll(self.lib, 'rayflags').value, 19)
        C.c_int.in_dll(self.lib, 'ray_hit').value = 1
        self.lib.reset.restype = None
        C.c_int.in_dll(self.lib, 'ncalls').value = 0
        C.c_int.in_dll(self.lib, 'ray_hit').value = 1
        self.lib.t_fastswim(2)
        self.assertNotIn(H['LR_H_PLACE'], [r[0] for r in self.rec()])  # a ray hit rejects the step
        C.c_int.in_dll(self.lib, 'ncalls').value = 0
        C.c_int.in_dll(self.lib, 'swimming').value = 0
        C.c_int.in_dll(self.lib, 'ray_hit').value = 0
        self.lib.t_fastswim(2)
        self.assertEqual([r[0] for r in self.rec()], [H['LR_H_IS_SWIMMING']])

    # ---- Ghost rider / Hulk ----
    def test_fx_start_lanes(self):
        a = self.args(14)
        self.lib.t_fxargs(0x64c8155a, 11, 22, 7, C.c_float(1.0), a)
        self.assertEqual(list(a), [0x64c8155a, 11, 22, 7, 0, 0, 0, 0, u32(1.0), 0, 0, 0, 0, 0])

    def test_ghost_tick_starts_ped_and_wheel_groups(self):
        self.lib.t_ghost(1, 0, 0, 0)
        rec = self.rec()
        starts = [r for r in rec if r[0] == H['LR_H_FX_START']]
        self.assertEqual(len(starts), 7)  # 3 ped bones + 4 wheel bones
        self.assertTrue(all(r[1] == 14 and r[2][0] == 0x64c8155a for r in starts))
        self.assertEqual([r[2][1] for r in starts], [11] * 3 + [33] * 4)
        self.assertEqual(starts[0][2][8], u32(1.0))  # scale word 10 * 0.1
        sets = [r for r in rec if r[0] == H['LR_H_PROOF_SET']]
        self.assertEqual(len(sets), 1)
        self.assertEqual(sets[0][2][2], 0x05 | 2)    # fireproof bit 2 or-ed in, low byte only
        self.assertEqual(sets[0][1], 4)

    def test_ghost_off_does_nothing(self):
        self.lib.t_ghost(0, 0, 0, 0)
        self.assertEqual([r for r in self.rec() if r[0] == H['LR_H_FX_START']], [])

    def test_hulk_owns_and_returns_the_flags(self):
        owned, shadow = C.c_uint32(0), C.c_uint32(0)
        f = (C.c_int32 * 5)(0, 1, 0, 0, 0)   # no ragdoll already on: not owned, must stay on
        self.lib.t_hulk(C.byref(owned), C.byref(shadow), 1, f)
        self.assertEqual(list(f), [1, 1, 1, 1, 1])
        self.assertEqual((owned.value, shadow.value), (0b11101, 0x1f))
        self.lib.t_hulk(C.byref(owned), C.byref(shadow), 0, f)
        self.assertEqual(list(f), [0, 1, 0, 0, 0])
        self.assertEqual((owned.value, shadow.value), (0, 0))

    def test_hulk_user_switch_off_is_respected(self):
        owned, shadow = C.c_uint32(0), C.c_uint32(0)
        f = (C.c_int32 * 5)(0, 0, 0, 0, 0)
        self.lib.t_hulk(C.byref(owned), C.byref(shadow), 1, f)
        f[0] = 0                                             # the user turns God off by hand
        self.lib.t_hulk(C.byref(owned), C.byref(shadow), 1, f)
        self.assertEqual(owned.value & 1, 0)
        self.assertEqual(f[0], 0)                            # not forced back on while Hulk stays on

    # ---- Stance ----
    def test_crouch_is_blocked(self):
        self.assertEqual(self.lib.t_crouch(), -2)            # LR_BLOCKED until the callable ABI is proven

    # ---- Pinball ----
    def test_explosion_lanes(self):
        a = self.args(9)
        self.lib.t_expl(5, 6, C.c_float(1.0), C.c_float(2.0), C.c_float(3.0), a)
        self.assertEqual(list(a), [5, 6, u32(1.0) | (u32(2.0) << 32), u32(3.0), 0, 0x3f800000, 1, 0, 0x3ecccccd])

    def test_swap_begin_sets_proof_damage_pin(self):
        self.lib.t_swap_begin(0, 0, 100, 0)  # forcefield 0 and pinball 0 -> pin flag set (0x258940 = (0x24f0d4 == 0))
        rec = self.rec()
        self.assertEqual([r[0] for r in rec], [H['LR_H_PROOF_GET'], H['LR_H_PROOF_GET2'], H['LR_H_PROOF_SET'],
                                              H['LR_H_CAN_BE_DAMAGED'], H['LR_H_PIN_FLAG'], H['LR_H_EXPLOSION']])
        self.assertEqual([r[1] for r in rec], [2, 2, 4, 3, 3, 9])
        self.assertEqual(rec[2][2][2], 0xff)       # proof all on
        self.assertEqual(rec[3][2][2], 0)          # cannot be damaged
        self.assertEqual(rec[4][2][2], 0)          # (on | veh_flag) != 0 -> 0

    def test_swap_tick_expires_when_player_changes(self):
        self.assertEqual(self.lib.t_swap_tick(110, 5), 11)   # still inside the 0x2d window, same ped
        self.assertEqual(self.lib.t_swap_tick(110, 9), 10)   # other ped -> restored, inactive

    # ---- Blood & gore ----
    def test_blood_tick_writes_and_restores_four_fields(self):
        applied, saved = C.c_int32(0), (C.c_uint32 * 4)()
        mem = (C.c_uint8 * 65536).in_dll(self.lib, 'mem')
        base = C.c_size_t.in_dll(self.lib, 'membase')
        base.value = 0xdb733f0 - 0x100   # map the game words into the scratch memory
        off = 0x100
        struct.pack_into('<ff', mem, off + 4, 7.0, 8.0)
        mem[off + 8] = 0; mem[off + 9] = 1
        self.lib.t_blood(C.byref(applied), saved, 1)
        self.assertEqual(applied.value, 1)
        self.assertEqual(struct.unpack_from('<I', mem, off + 4)[0], u32(0.01))
        self.assertEqual(mem[off + 8], 1)
        self.assertEqual(mem[off + 9], 1)
        self.lib.t_blood(C.byref(applied), saved, 0)
        self.assertEqual(struct.unpack_from('<f', mem, off + 4)[0], 7.0)
        self.assertEqual((mem[off + 8], mem[off + 9]), (0, 1))
        self.lib.t_blood(C.byref(applied), saved, 2)
        self.assertEqual(struct.unpack_from('<I', mem, off + 4)[0], u32(2.0))
        self.assertEqual((mem[off + 8], mem[off + 9]), (0, 0))

    # ---- Fly UFO ----
    def test_ufo_detach_lanes_and_table(self):
        a = self.args(4)
        self.lib.t_ufo(3, 4, a)
        self.assertEqual(list(a), [3, 4, 1, 1])
        self.assertEqual(self.lib.t_ufo_forget(), 1 + 0 + 5)

    # ---- Crosshair style ----
    def test_hud_hash_table(self):
        tab = (C.c_uint32 * 11).in_dll(self.lib, 'lr_hud_hash')
        self.assertEqual(list(tab), [0, 0x1d632ba1, 0x113fffbe, 0xaa2b639b, 0x797ef586, 0xb56e9e7a,
                                     0xb4868845, 0x94638209, 0xbc47d58a, 0x1937ef50, 0x9a6411e7])

    def test_hud_claims_and_restores_the_widget_fields(self):
        class WiHud(C.Structure):
            _fields_ = [('widget', C.c_void_p), ('id', C.c_uint32), ('value', C.c_uint32),
                        ('s254', C.c_uint32), ('s258', C.c_uint32)]
        w = (C.c_uint32 * (0x400 // 4)).in_dll(self.lib, 'hudw')
        w[0x254 // 4], w[0x258 // 4] = 111, 222
        h = WiHud()
        self.lib.t_hud.argtypes = [C.POINTER(WiHud), C.c_int, C.c_uint32, C.c_int, C.c_uint32]
        self.assertEqual(self.lib.t_hud(C.byref(h), 3, 10, 1, 7), 1)
        self.assertEqual((w[0x254 // 4], w[0x258 // 4]), (0xaa2b639b, 0xaa2b639b))   # "Simple"
        self.assertEqual((h.s254, h.s258, h.id), (111, 222, 7))
        self.assertEqual(self.lib.t_hud(C.byref(h), 3, 11, 1, 7), 0)                 # off-period, unchanged: no work
        self.assertEqual(self.lib.t_hud(C.byref(h), 0, 12, 1, 7), 1)                 # "Game": restore only
        self.assertEqual((w[0x254 // 4], w[0x258 // 4]), (111, 222))
        self.assertFalse(h.widget)

    # ---- Jason / Lucia ----
    def test_pm_slot_request(self):
        self.assertEqual(self.lib.t_pm(20, 0xe472b687), 12)   # already Jason
        self.assertEqual(self.lib.t_pm(20, 0x1234), 2)
        self.assertEqual(self.lib.t_pm(21, 0xae2449ef), 12)   # already Lucia
        self.assertEqual(self.lib.t_pm(21, 0), 2)
        self.assertEqual(self.lib.t_pm(22, 0), 0)

    # ---- ViceOnline: use console name ----
    def test_console_sanitize_accept_effective(self):
        out = C.create_string_buffer(0x20)
        self.assertEqual(self.lib.t_san(b'  Sander~<x>  ', out), 7)
        self.assertEqual(out.value, b'Sanderx')
        self.assertEqual(self.lib.t_accept(b''), 0)
        self.assertEqual(self.lib.t_accept(b'*hidden'), 0)
        self.assertEqual(self.lib.t_accept(b'Sander'), 1)
        self.lib.t_eff.restype = C.c_char_p
        self.assertEqual(self.lib.t_eff(b'Typed', b'Console'), b'Typed')
        self.assertEqual(self.lib.t_eff(b'', b'Console'), b'Console')
        self.assertEqual(self.lib.t_eff(b'', b''), b'Player')

    def test_console_command4_clears_and_forces_a_probe(self):
        lp = C.c_uint32()
        self.assertEqual(self.lib.t_cmd4(b'abc', b'def', 1000, C.byref(lp)), 0)
        self.assertEqual(lp.value, 700)                       # tick - 300: the next gate check is due at once
        self.assertEqual(self.lib.t_probe(299), 0)
        self.assertEqual(self.lib.t_probe(300), 1)

    # ---- the ELF itself ----
    @unittest.skipUnless(ELF.exists(), 'v0.6 menu ELF not available')
    def test_handlers_match_the_elf_disassembly(self):
        for name, (addr, site) in HANDLERS.items():
            dis = subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(site)}',
                                  f'--stop-address={hex(site + 8)}', str(ELF)], capture_output=True, text=True).stdout
            m = re.search(r'movl?\s+\$0x([0-9a-f]+),\s*%edi', dis)
            self.assertIsNotNone(m, name)
            self.assertEqual(int(m.group(1), 16) + BIAS, addr, name)

    @unittest.skipUnless(ELF.exists(), 'v0.6 menu ELF not available')
    def test_verifier_reports_zero_mismatches(self):
        for f in ('loose_rows.h', 'loose_rows.c'):
            p = subprocess.run(['python3', str(ROOT / 'tools/v06_port.py'), '--elf', str(ELF), '--verify', str(SRC / f)],
                               capture_output=True, text=True)
            self.assertEqual(json.loads(p.stdout)['mismatches'], [], f)

    @unittest.skipUnless(ELF.exists(), 'v0.6 menu ELF not available')
    def test_rodata_constants_in_the_elf(self):
        data = ELF.read_bytes()
        segs = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]

        def rd(va, n):
            for v, o, sz in segs:
                if v <= va < v + sz:
                    return data[o + va - v:o + va - v + n]
        self.assertEqual(struct.unpack('<f', rd(0xd3790, 4))[0], 0.5)
        self.assertEqual(struct.unpack('<f', rd(0xd3650, 4))[0], 1.0)
        self.assertEqual(struct.unpack('<f', rd(0xd36e4, 4))[0], 1.5)
        self.assertEqual(rd(0xd4abc, 4), struct.pack('<I', 0x3d088889))
        self.assertEqual(rd(0xd38b4, 4), struct.pack('<I', 1))
        self.assertEqual(struct.unpack('<4Q', rd(0xd3bc0, 32)), (0, 0x3f800000, 1, 0))
        self.assertEqual(struct.unpack('<2f', rd(0xd47d8, 8)), (2.0, f32(u32(0.01))))
        self.assertEqual(struct.unpack('<11I', rd(0x1024e0, 44)), tuple((C.c_uint32 * 11).in_dll(self.lib, 'lr_hud_hash')))
        self.assertEqual(struct.unpack('<16I', rd(0x101fdc, 64)), tuple((C.c_uint32 * 16).in_dll(self.lib, 'lr_fx_loop')))
        self.assertEqual(struct.unpack('<3I', rd(0xfbd20, 12)), (0x34c53e77, 0xb35aba83, 0xa49bbd43))
        self.assertEqual(struct.unpack('<4I', rd(0xd44c0, 16)), (0xc5632281, 0x07f7a965, 0x6512e1d6, 0x638be088))
        self.assertEqual(struct.unpack('<I', rd(0xea750 + 8, 4))[0], 0xe472b687)
        self.assertEqual(struct.unpack('<I', rd(0xea750 + 20, 4))[0], 0xae2449ef)


if __name__ == '__main__':
    unittest.main()
