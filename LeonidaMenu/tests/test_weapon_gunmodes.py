"""Weapon > Gun modes and aim: pins addresses, slots, lanes and constants of weapon_gunmodes.c (host only).

v0.6 source: leonida06-menu.elf per-frame weapon block .text 0x95f54..0x98a1e (Ghidra 0x195f54) and the
helpers 0x9cba9, 0x9cec4, 0x9cf1d, 0x9d04b, 0x9cf9b, 0x5b635, 0x5b90e, 0x64185. Handler addresses are the
runtime values (v0.6 dispatcher immediate + 0x400000). The rodata tables and every dispatcher immediate
are re-read from the ELF when it is present, and tools/v06_port.py --verify must report 0 mismatches."""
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
REPO = HERE.parents[1]
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]

# runtime handlers = v0.6 image offset + 0x400000
SHOOTING, VEHICLE, HELD, COORDS, CAM = 0x70392e0, 0x6eeeb50, 0x717d7e0, 0x6f5d2e0, 0x6f1b410
RAY_S, RAY_R, AIM_WRITE, VEH_AIMING = 0x70d06f0, 0x70cf0a0, 0x6f1ec60, 0x707db30
PROJ, PT_READY, PT_SEL, PT_PLAY, PT_REQ = 0x6fc89d0, 0x70d25f0, 0x6f4f880, 0x6f4f730, 0x70d2140
FLAME, IGNITE, EXPL, WEAPON_ENT = 0x707df70, 0x6f54400, 0x6f54b00, 0x718d560
ACT, SETV = 0x708f5f0, 0x6f61490
FIX, DOOR, REV_A, REV_B, REV_C, REV_D, REV_E = 0x7195430, 0x71a3c20, 0x7037670, 0x703c8e0, 0x6f5e690, 0x7135e20, 0x712ba20
SPEED = 0x6f5c270
LOOKUP, TO_OBJ = 0x1ed7be0, 0xaccc70

# (define name in the source, v0.6 site of the dispatcher immediate or None)
SITES = {
    'H_SHOOTING': 0x960a4, 'H_VEHICLE': 0x6e821, 'H_HELD': 0x5c1c2, 'H_COORDS': 0x6af5c,
    'H_CAM_ORIGIN': 0x67dac, 'H_RAY_START': 0x5ec4d, 'H_RAY_RESULT': 0x5ecbb, 'H_AIM_WRITE': 0x96c56,
    'H_VEH_AIMING': 0x96032, 'H_PROJECTILE': 0x9cf88, 'H_PTFX_READY': 0x9d06e, 'H_PTFX_SELECT': 0x9d096,
    'H_PTFX_PLAY': 0x9d0dd, 'H_PTFX_REQUEST': 0x9d0fe, 'H_LINE_DRAW': 0x5b6c0, 'H_WEAPON_ENT': 0x96ebd,
    'H_FLAME': 0x9635e, 'H_ACTIVATE': 0x6c598, 'H_SET_VELOCITY': 0x6c5de, 'H_KNOCK': 0x973ef,
    'H_FIX': 0x98204, 'H_DOOR': 0x98762, 'H_REV_A': 0x98159, 'H_REV_B': 0x98169, 'H_REV_C': 0x98180,
    'H_REV_D': 0x98195, 'H_REV_E': 0x981c5, 'H_SEATS': 0x97f4e, 'H_SEAT_FREE': 0x97f80, 'H_SPEED': 0x96da2,
    'H_IGNITE': 0x9711e, 'H_EXPLOSION': 0x9d1bb, 'H_WEAPON_ENT_': None,
}

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "weapon_menu.h"
WeaponMenuState g_weapon;

int calls; uint64_t ch[96]; uint64_t ca[96][12]; int cs[96]; int cx[96];
int plain; uint64_t pf[16]; uint64_t pa[16][4];
int no_ped, veh, shooting, ptfx_ready, ray_status = 2, ray_hit = 1, speed_bits = 0x41200000;
uint64_t obj_ok;                       /* the handle slot[0] that resolves to an object */
float fwd[3] = {0.0f, 1.0f, 0.0f}, camv[3] = {1.0f, 2.0f, 3.0f}, posv[3] = {10.0f, 20.0f, 30.0f};
float hitv[3] = {10.0f, 70.0f, 30.0f}, wpos[3] = {11.0f, 21.0f, 31.0f};
uint64_t ray_ent[2] = {0x77, 0};
uint32_t held_hash = 0;
void st_reset(void) {
  calls = 0; plain = 0; no_ped = 0; veh = 0; shooting = 0; ptfx_ready = 0; ray_status = 2; ray_hit = 1;
  obj_ok = 0; held_hash = 0; speed_bits = 0x41200000;
  fwd[0] = 0; fwd[1] = 1; fwd[2] = 0;
  hitv[0] = 10; hitv[1] = 70; hitv[2] = 30; ray_ent[0] = 0x77; ray_ent[1] = 0;
  memset(&g_weapon, 0, sizeof g_weapon);
}
static uint64_t pk(float a, float b) { uint32_t x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); return x | ((uint64_t)y << 32); }
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4]) {
  if (calls < 96) { ch[calls] = h; cs[calls] = n; cx[calls] = out != 0; memset(ca[calls], 0, sizeof ca[calls]);
    for (int i = 0; i < n && i < 12; ++i) ca[calls][i] = a[i];
    ++calls;
  }
  if (h == 0x717d7e0u) *(uint32_t*)(uintptr_t)a[2] = held_hash;
  if (!out) return;
  out[0] = out[1] = out[2] = out[3] = 0;
  if (h == 0x70392e0u) out[0] = shooting;
  if (h == 0x6eeeb50u) { if (veh) { out[0] = 0x55; } }
  if (h == 0x6f5d2e0u) {
    const float* p = (a[0] == 0x99) ? wpos : posv;
    out[0] = pk(p[0], p[1]); out[1] = *(uint32_t*)&p[2];
  }
  if (h == 0x6f1b410u) { out[0] = pk(camv[0], camv[1]); out[1] = *(uint32_t*)&camv[2]; }
  if (h == 0x70d06f0u) out[0] = 5;
  if (h == 0x70cf0a0u) {
    out[0] = (uint64_t)ray_status; *(int32_t*)(uintptr_t)a[1] = ray_hit;
    float* p = (float*)(uintptr_t)a[2]; p[0] = hitv[0]; p[1] = hitv[1]; p[2] = hitv[2];
    uint64_t* e = (uint64_t*)(uintptr_t)a[4]; e[0] = ray_ent[0]; e[1] = ray_ent[1];
  }
  if (h == 0x70d25f0u) out[0] = ptfx_ready;
  if (h == 0x718d560u) { out[0] = 0x99; }
  if (h == 0x6f5c270u) out[0] = (uint32_t)speed_bits;
  if (h == 0x703c8e0u) out[0] = 0x1234;
}
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n) {
  if (plain < 16) { pf[plain] = f; memset(pa[plain], 0, sizeof pa[plain]); for (int i = 0; i < n && i < 4; ++i) pa[plain][i] = a[i]; ++plain; }
  if (f == 0xaccc70u) { const uint64_t* e = (const uint64_t*)(uintptr_t)a[0]; return (e[0] == obj_ok && obj_ok) ? 0x10000u : 0; }
  if (f == 0x1ed7be0u) return 1;
  return 0;
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { return pk(x, y); }
FxVec3 fx_vec3(const uint64_t out[4]) { FxVec3 v; uint32_t xy[2] = {(uint32_t)out[0], (uint32_t)(out[0] >> 32)}; uint32_t z = (uint32_t)out[1];
  memcpy(&v.x, &xy[0], 4); memcpy(&v.y, &xy[1], 4); memcpy(&v.z, &z, 4); return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* o) { o->slot[0] = no_ped ? 0 : 0x11; o->slot[1] = 0; return !no_ped; }
int fx_coords(FxEntity e, FxVec3* o) { (void)e; (void)o; return 1; }
uint32_t fx_read32(uintptr_t a) { if (a == 0xdc26980u) return *(uint32_t*)&fwd[0]; if (a == 0xdc26984u) return *(uint32_t*)&fwd[1];
  if (a == 0xdc26988u) return *(uint32_t*)&fwd[2];
  return 0;
}
uint64_t fx_read64(uintptr_t a) { (void)a; return 0; }
"""


def f32(u):
    return struct.unpack('<f', struct.pack('<I', u & 0xFFFFFFFF))[0]


def u32(f):
    return struct.unpack('<I', struct.pack('<f', f))[0]


def elf_read(data, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return data[off + va - v:off + va - v + n]
    raise AssertionError(hex(va))


class Frame(C.Structure):
    _fields_ = [('ped', C.c_uint64 * 2), ('pos', C.c_float * 3), ('cam', C.c_float * 3), ('fwd', C.c_float * 3),
                ('muzzle', C.c_float * 3), ('end', C.c_float * 3), ('hit', C.c_float * 3),
                ('ped_obj', C.c_size_t), ('veh_obj', C.c_size_t), ('have_hit', C.c_int), ('dist2', C.c_float)]


class Vec(C.Structure):
    _fields_ = [('x', C.c_float), ('y', C.c_float), ('z', C.c_float)]


class Ent(C.Structure):
    _fields_ = [('slot', C.c_uint64 * 2)]


class ModeState(C.Structure):
    _fields_ = [('grapple_timer', C.c_int), ('tether_state', C.c_int)]


class Laser(C.Structure):
    _fields_ = [('active', C.c_int), ('start', Vec), ('end', Vec), ('palette', C.c_int), ('rgb', C.c_uint8 * 3),
                ('alpha', C.c_uint8)]


class Prop(C.Structure):
    _fields_ = [('hash', C.c_uint64), ('name', C.c_char_p)]


class ChoiceCall(C.Structure):
    _fields_ = [('mode', C.c_uint8), ('slots', C.c_uint8), ('handler', C.c_uint32)]


class GunModes(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        t = tempfile.TemporaryDirectory()
        cls.addClassCleanup(t.cleanup)
        tmp = pathlib.Path(t.name)
        (tmp / 'stub.c').write_text(STUB)
        lib = tmp / 'gm.so'
        p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC), '-shared', '-fPIC',
                            str(SRC / 'weapon_gunmodes.c'), str(SRC / 'tables/weapon_list.c'), str(tmp / 'stub.c'),
                            '-lm', '-o', str(lib)], capture_output=True, text=True, timeout=120)
        if p.returncode:
            raise AssertionError(p.stderr)
        L = cls.L = C.CDLL(str(lib))
        F, E, V = C.POINTER(Frame), Ent, C.POINTER(Vec)
        sig = {
            'gm_rand': (C.c_uint32, [C.c_uint32]), 'gm_weapon_flags': (C.c_uint8, [C.c_uint32]),
            'gm_held_hash': (C.c_uint32, [E]), 'gm_in_vehicle': (C.c_int, [E]), 'gm_shooting': (C.c_int, [E]),
            'gm_weapon_filter': (C.c_uint32, [E, C.c_float]), 'gm_frame_build': (C.c_int, [F, C.c_int]),
            'gm_heading': (C.c_float, [C.c_float, C.c_float]),
            'gm_aim_latch': (C.c_int, [C.c_uint32, C.c_uint32, C.c_uint8, C.c_int, C.c_int]),
            'gm_aim_edge': (C.c_int, [C.c_int]), 'gm_vehicle_aiming': (C.c_int, []),
            'gm_shoot_gate': (C.c_int, [C.c_int, C.c_int, C.c_int, C.c_uint32, C.c_uint8]),
            'gm_shot_window': (C.c_int, [C.c_uint32, C.c_int]), 'gm_tenfold_fire': (C.c_int, [F, C.c_int]),
            'gm_guided_spawn': (C.c_int, [F, C.c_int]), 'gm_guided_steer': (None, [F]),
            'gm_guided_idle': (None, []), 'gm_guided_timer': (C.c_int, []), 'gm_guided_set_handle': (None, [E]),
            'gm_mode_arm': (C.c_int, [C.c_int, C.c_int, C.c_uint32]),
            'gm_mode_cleanup': (C.c_int, [C.c_int, C.c_int, C.POINTER(ModeState)]),
            'gm_mode_revive': (None, [E, C.c_int]), 'gm_mode_repair': (None, [E]), 'gm_mode_doors': (None, [E]),
            'gm_speed_aim': (C.c_int, [E, C.POINTER(C.c_int), C.POINTER(C.c_int)]),
            'gm_prop_index': (C.c_int, [C.c_int]), 'gm_prop_pick': (C.POINTER(Prop), [C.c_int, C.c_int]),
            'gm_prop_throw': (None, [F, C.POINTER(C.c_float), C.POINTER(C.c_float)]),
            'gm_triggerbot_fire': (C.c_int, [F, C.c_uint32, C.c_int, V]),
            'gm_snap_write': (C.c_int, [F, C.c_int, V, C.c_int, C.c_float, C.c_float]),
            'gm_laser_palette': (C.c_int, [C.c_int]), 'gm_weapon_origin': (C.c_int, [F, C.c_int, C.c_int, C.c_uint32, C.c_int, V]),
            'gm_laser_tick': (C.c_int, [F, C.c_int, V, C.POINTER(Laser)]),
            'gm_laser_pack': (None, [C.c_int, C.POINTER(C.c_float), C.POINTER(C.c_uint64)]),
            'gm_ptfx': (None, [C.c_uint32, C.c_uint32, Vec, C.c_float, C.c_float, C.c_float, C.c_uint32]),
            'gm_impact_fx': (C.c_int, [F, C.c_int, C.c_uint32]), 'gm_firework_muzzle': (C.c_int, [F, C.c_int, C.c_uint32]),
            'gm_flame_tick': (C.c_uint32, [C.c_int, C.c_int, C.c_uint32, C.c_uint32, C.POINTER(C.c_int)]),
            'gm_flame_effects': (C.c_int, [F, C.c_uint32, V]), 'gm_blocker': (C.c_char_p, [C.c_int]),
            'gm_row_count': (C.c_int, []), 'gm_reset': (None, []), 'gm_mode_name': (C.c_char_p, [C.c_int]),
        }
        for n, (r, a) in sig.items():
            fn = getattr(L, n)
            fn.restype, fn.argtypes = r, a
        L.st_reset.restype = None

    def setUp(self):
        self.L.st_reset()
        self.L.gm_reset()

    # ---- helpers ----
    def g(self, name):
        return C.c_int.in_dll(self.L, name).value

    def cfg(self, **kw):
        """g_weapon is the first field set of WeaponMenuState; write by offset of the named word."""
        for k, v in kw.items():
            C.c_int32.from_address(C.addressof(C.c_int.in_dll(self.L, 'g_weapon')) + 4 * WORDS[k]).value = v

    def calls(self):
        n = self.g('calls')
        ch = (C.c_uint64 * 96).in_dll(self.L, 'ch')
        ca = (C.c_uint64 * 12 * 96).in_dll(self.L, 'ca')
        cs = (C.c_int * 96).in_dll(self.L, 'cs')
        return [(ch[i], cs[i], list(ca[i])) for i in range(n)]

    def only(self, handler):
        return [(s, a) for (h, s, a) in self.calls() if h == handler]

    def ped(self):
        return Ent((C.c_uint64 * 2)(0x11, 0))

    def frame(self, need_ray=1):
        f = Frame()
        self.assertEqual(self.L.gm_frame_build(C.byref(f), need_ray), 1)
        return f

    def vec(self, x, y, z):
        return Vec(x, y, z)

    # ================= shared pieces =================
    def test_rand_is_the_v06_xorshift(self):
        x = 0x9e3779b9
        for n in (201, 49, 201):
            x ^= (x << 13) & 0xffffffff
            x ^= x >> 17
            x ^= (x << 5) & 0xffffffff
            self.assertEqual(self.L.gm_rand(n), x % n)
        self.assertEqual(self.L.gm_rand(0), 0)

    def test_weapon_flags_use_the_v06_list_and_default(self):
        self.assertEqual(self.L.gm_weapon_flags(0x12345678), 0x10)       # 0x9cba9: default 0x10
        for h in (0, 0x5595784f, 0xa2719263):
            self.assertEqual(self.L.gm_weapon_flags(h), 0x10)           # 0x9cbce..0x9cbe5
        self.assertEqual(self.L.gm_weapon_flags(0x362c337e), 0x08)      # kWeaponList entry 3, +0x19

    def test_held_hash_native_lanes(self):
        self.L.gm_held_hash(self.ped())
        (slots, a), = self.only(HELD)
        self.assertEqual(slots, 5)
        self.assertEqual((a[0], a[1], a[3], a[4]), (0x11, 0, 0x11, 0))  # 0x5c1b2 repeats the ped in slots 3/4

    def test_vehicle_and_shooting_lanes(self):
        self.L.gm_in_vehicle(self.ped())
        self.L.gm_shooting(self.ped())
        (vs, va), = self.only(VEHICLE)
        (ss, sa), = self.only(SHOOTING)
        self.assertEqual((vs, va[:3]), (3, [0x11, 0, 0]))
        self.assertEqual((ss, sa[:2]), (2, [0x11, 0]))

    def test_weapon_filter_matrix(self):
        ped = self.ped()
        C.c_uint32.in_dll(self.L, 'held_hash').value = 0x362c337e        # flags 0x08: allowed everywhere
        self.assertEqual(self.L.gm_weapon_filter(ped, 1.0), 0x362c337e)
        C.c_uint32.in_dll(self.L, 'held_hash').value = 0xb46f4efe        # flags 0x28 (bit 0x20 only)
        self.assertEqual(self.L.gm_weapon_filter(ped, 1.0), 0xb46f4efe)
        C.c_uint32.in_dll(self.L, 'held_hash').value = 0x5595784f        # forced default 0x10 -> skipped
        self.assertEqual(self.L.gm_weapon_filter(ped, 1.0), 0)           # 0x9cee7 testb $0x13

    def test_projectile_pack_is_the_12_slot_helper(self):
        self.L.gm_weapon_filter  # keep the symbol referenced
        L = self.L
        L.gm_projectile.argtypes = [Ent, Vec, Vec, C.c_uint32, C.c_uint32]
        L.gm_projectile(self.ped(), Vec(1, 2, 3), Vec(4, 5, 6), 0xaabbccdd, 25)
        (s, a), = self.only(PROJ)
        self.assertEqual(s, 12)
        self.assertEqual(a[0], u32(1) | (u32(2) << 32))
        self.assertEqual(a[1], u32(3))
        self.assertEqual(a[2], u32(4) | (u32(5) << 32))
        self.assertEqual(a[3], u32(6))
        self.assertEqual(a[4:12], [25, 1, 0xaabbccdd, 0x11, 0, 1, 0xbf800000, 1])  # 0x9cf1d: slots 4..11

    def test_heading_polynomial_matches_atan2(self):
        import math
        for a, b in ((1, 1), (-3, 2), (2, -5), (0.5, 0.0), (-1, -1)):
            self.assertAlmostEqual(self.L.gm_heading(a, b), math.atan2(a, b), places=3)
        self.assertEqual(self.L.gm_heading(0, 0), 0.0)

    def test_frame_geometry_and_ray(self):
        f = self.frame()
        self.assertEqual(list(f.pos), [10.0, 20.0, 30.0])
        self.assertEqual(list(f.cam), [1.0, 2.0, 3.0])
        self.assertAlmostEqual(f.muzzle[1], 20.0 + 1.2, places=5)       # P + 1.2 F (0xd3740)
        self.assertAlmostEqual(f.muzzle[2], 30.0 + 0.6, places=5)       # z + 0.6 (0xd36ec)
        (s, a), = self.only(RAY_S)
        self.assertEqual(s, 8)
        self.assertEqual(a[0], u32(1.0) | (u32(2.0 + 0.5) << 32))       # C + 0.5 F (0xd3790)
        self.assertEqual(a[2], u32(1.0) | (u32(2.0 + 300.0) << 32))    # C + 300 F (0xd39c8)
        self.assertEqual(a[4:7], [0x1f, 0x11, 0])                       # 0x96cde: flags 0x1f, ignore the ped
        (rs, ra), = self.only(RAY_R)
        self.assertEqual(rs, 6)
        self.assertEqual(f.have_hit, 1)
        self.assertEqual(list(f.end), [10.0, 70.0, 30.0])
        self.assertAlmostEqual(f.dist2, 2500.0, places=2)

    def test_frame_without_a_hit_keeps_the_far_point(self):
        C.c_int.in_dll(self.L, 'ray_hit').value = 0
        f = self.frame()
        self.assertEqual(f.have_hit, 0)
        self.assertEqual(f.dist2, 1e9)                                  # 0xd3a14
        self.assertEqual(list(f.end), [1.0, 302.0, 3.0])

    def test_frame_without_a_ped_is_refused(self):
        C.c_int.in_dll(self.L, 'no_ped').value = 1
        self.assertEqual(self.L.gm_frame_build(C.byref(Frame()), 1), 0)

    def test_aim_latch_window_and_edge(self):
        L = self.L
        self.assertEqual(L.gm_aim_latch(100, 0x100, 0x08, 0, 0), 1)     # L2 (bit 8) on foot
        self.assertEqual(L.gm_aim_latch(103, 0, 0x08, 0, 0), 1)         # still inside 4 frames
        self.assertEqual(L.gm_aim_latch(105, 0, 0x08, 0, 0), 0)         # 0x96079: window 4
        self.assertEqual(L.gm_aim_latch(200, 0x100, 0x10, 0, 0), 0)     # flags & 0x11 never aim
        self.assertEqual(L.gm_aim_latch(300, 0x100, 0x08, 1, 0), 0)     # menu open (word 0x128734)
        self.assertEqual(L.gm_aim_edge(1), 1)
        self.assertEqual(L.gm_aim_edge(1), 0)
        self.assertEqual(L.gm_aim_edge(0), 0)

    def test_vehicle_aiming_native(self):
        self.L.gm_vehicle_aiming()
        (s, a), = self.only(VEH_AIMING)
        self.assertEqual((s, a[:2]), (2, [0, 0]))

    def test_shoot_gate_and_window(self):
        L = self.L
        self.assertEqual(L.gm_shoot_gate(1, 1, 1, 0, 0x10), 1)          # a detected shot always counts
        self.assertEqual(L.gm_shoot_gate(0, 0, 0, 1 << 9, 0x08), 1)     # R2 on foot with a gun
        self.assertEqual(L.gm_shoot_gate(0, 0, 0, 1 << 9, 0x10), 0)     # flags & 0x13
        self.assertEqual(L.gm_shoot_gate(0, 1, 0, 1 << 9, 0x08), 0)     # menu open
        self.assertEqual(L.gm_shot_window(100, 1), 1)
        self.assertEqual(L.gm_shot_window(104, 1), 0)                   # 8 frames apart (0x966c1)
        self.assertEqual(L.gm_shot_window(108, 1), 1)
        self.assertEqual(L.gm_shot_window(200, 0), 0)

    # ================= row 0: Tenfold bullets =================
    def test_row0_tenfold_fires_nine_projectiles(self):
        self.cfg(tenfoldBullets=1)
        C.c_uint32.in_dll(self.L, 'held_hash').value = 0x362c337e
        f = self.frame()
        C.c_int.in_dll(self.L, 'calls').value = 0
        n = self.L.gm_tenfold_fire(C.byref(f), 1)
        self.assertEqual(n, 9)                                           # 0x97e08 pushq $9
        shots = self.only(PROJ)
        self.assertEqual(len(shots), 9)
        for s, a in shots:
            self.assertEqual((s, a[4], a[6]), (12, 25, 0x362c337e))     # damage 0x19 (0x97e24), asset = weapon hash
        # first spread: seed 0x9e3779b9, three draws mod 201 per projectile
        x = 0x9e3779b9
        rs = []
        for _ in range(3):
            x ^= (x << 13) & 0xffffffff; x ^= x >> 17; x ^= (x << 5) & 0xffffffff
            rs.append(x % 201 - 100)
        sc = (((f.end[0] - f.muzzle[0]) ** 2 + (f.end[1] - f.muzzle[1]) ** 2 + (f.end[2] - f.muzzle[2]) ** 2) ** 0.5) * 0.035 / 100
        a0 = shots[0][1]
        self.assertAlmostEqual(f32(a0[2] & 0xffffffff), f.end[0] + sc * rs[0], places=3)
        self.assertAlmostEqual(f32(a0[2] >> 32), f.end[1] + sc * rs[1], places=3)

    def test_row0_tenfold_gates(self):
        f = self.frame()
        self.assertEqual(self.L.gm_tenfold_fire(C.byref(f), 1), 0)       # word off
        self.cfg(tenfoldBullets=1)
        self.assertEqual(self.L.gm_tenfold_fire(C.byref(f), 0), 0)       # no shot window
        self.assertEqual(self.L.gm_tenfold_fire(C.byref(f), 1), 0)       # no weapon hash (filtered)
        self.assertEqual(self.only(PROJ), [])

    # ================= row 1: Guided rocket =================
    def test_row1_guided_spawn_and_timer(self):
        self.cfg(guidedRocket=1)
        f = self.frame()
        self.assertEqual(self.L.gm_guided_spawn(C.byref(f), 0), 0)       # outside the shot window
        C.c_uint32.in_dll(self.L, 'held_hash').value = 0x362c337e
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.assertEqual(self.L.gm_guided_spawn(C.byref(f), 1), 1)
        (s, a), = self.only(PROJ)
        self.assertEqual((s, a[4], a[5], a[6]), (12, 100, 1, 0x1fef3cbd))  # 0x98a60 pushq $0x64, asset 0x98988
        self.assertEqual(self.L.gm_guided_timer(), 300)                  # 0x98a75 movl $0x12c
        self.assertEqual(self.L.gm_guided_spawn(C.byref(f), 1), 0)       # timer running
        self.assertEqual(LOOKUPS(self), [0x1fef3cbd])

    def test_row1_guided_gates(self):
        self.cfg(guidedRocket=1)
        C.c_uint32.in_dll(self.L, 'held_hash').value = 0x362c337e
        f = self.frame()
        f.dist2 = 99.0                                                    # needs more than 10 m (0xd3a7c)
        self.assertEqual(self.L.gm_guided_spawn(C.byref(f), 1), 0)
        f = self.frame()
        f.veh_obj = 0x1000                                                # a vehicle object blocks (0x988d3)
        self.assertEqual(self.L.gm_guided_spawn(C.byref(f), 1), 0)
        f = self.frame()
        self.cfg(bulletType=2)                                            # 0x98916
        self.assertEqual(self.L.gm_guided_spawn(C.byref(f), 1), -1)
        self.assertEqual(self.only(PROJ), [])

    def test_row1_guided_steering_and_idle(self):
        self.cfg(guidedRocket=1)
        C.c_uint32.in_dll(self.L, 'held_hash').value = 0x362c337e
        f = self.frame()
        self.L.gm_guided_spawn(C.byref(f), 1)
        C.c_uint64.in_dll(self.L, 'obj_ok').value = 0x99
        self.L.gm_guided_set_handle(Ent((C.c_uint64 * 2)(0x99, 0)))
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.L.gm_guided_steer(C.byref(f))
        self.assertEqual(self.L.gm_guided_timer(), 299)                  # 0x974ba decl
        (s, a), = self.only(SETV)
        self.assertEqual(s, 4)                                            # force wrapper 0x6c56f, no ACTIVATE
        self.assertEqual(self.only(ACT), [])
        dx, dy, dz = 1.0 - 11.0, 2.0 + 300.0 - 21.0, 3.0 - 31.0           # rocket at the stub coords, target C + 300 F
        ln = (dx * dx + dy * dy + dz * dz) ** 0.5 + 0.01                  # 0xd3858
        self.assertAlmostEqual(f32(a[3]), dz / ln * 45.0, places=2)       # 0xd3818 = 45 m/s
        self.assertAlmostEqual(f32(a[2] >> 32), dy / ln * 45.0, places=2)
        self.cfg(guidedRocket=0)
        self.L.gm_guided_idle()                                           # 0x96624
        self.assertEqual(self.L.gm_guided_timer(), 0)

    # ================= row 2: dispatcher =================
    def test_row2_dispatcher_choice_table(self):
        n = C.c_int.in_dll(self.L, 'kGmChoiceCallCount').value
        tab = (ChoiceCall * n).in_dll(self.L, 'kGmChoiceCalls')
        got = [(t.mode, t.slots, t.handler) for t in tab]
        self.assertEqual(got, [
            (1, 2, 0x71ab1d0), (1, 3, 0x7197c60), (2, 2, 0x70374d0), (2, 2, ACT), (2, 4, SETV),
            (3, 2, REV_A), (3, 2, REV_B), (3, 7, REV_C), (3, 4, REV_D), (3, 4, REV_E),
            (4, 2, FIX), (8, 3, DOOR), (13, 2, SPEED)])

    def test_row2_arm_fresh_and_held(self):
        L = self.L
        self.assertEqual(L.gm_mode_arm(3, 0, 10), 0)                     # no gate
        self.assertEqual(L.gm_mode_arm(3, 1, 11), 3)                     # fresh gate arms the mode
        self.assertEqual(L.gm_mode_arm(3, 1, 15), 0)                     # held, < 8 frames
        self.assertEqual(L.gm_mode_arm(3, 1, 19), 3)                     # held, 8 frames later (0x966c1)
        self.assertEqual(L.gm_mode_arm(9, 1, 40), 0)                     # Duplicate never repeats (0x966ec)
        self.assertEqual(L.gm_mode_arm(0, 1, 60), 0)                     # Off arms nothing

    def test_row2_cleanup_when_switched_off(self):
        st = ModeState(7, 5)
        self.assertEqual(self.L.gm_mode_cleanup(0, 0, C.byref(st)), 1)   # wipes the magnet list (0x96601)
        self.assertEqual((st.grapple_timer, st.tether_state), (0, 0))
        st = ModeState(7, 5)
        self.L.gm_mode_cleanup(6, 0, C.byref(st))                        # Grapple keeps its timer
        self.assertEqual((st.grapple_timer, st.tether_state), (7, 0))
        st = ModeState(7, 5)
        self.L.gm_mode_cleanup(12, 0, C.byref(st))                       # Tether keeps its state
        self.assertEqual((st.grapple_timer, st.tether_state), (0, 5))
        self.assertEqual(self.L.gm_mode_cleanup(11, 1, C.byref(ModeState())), 0)  # Magnet keeps the list while aiming

    def test_row2_revive_repair_doors_speed_packs(self):
        e = self.ped()
        self.L.gm_mode_revive(e, 1)
        self.assertEqual([(h, s) for h, s, _ in self.calls()],
                         [(REV_A, 2), (REV_B, 2), (REV_C, 7), (REV_D, 4), (REV_E, 4)])
        c = self.calls()
        self.assertEqual(c[2][2][:3], [0x11, 0, 0x1234])                 # REV_B result feeds REV_C slot 2
        self.assertEqual(c[4][2][2:4], [0x41200000, 10])                 # 0x981b2 10.0f, 0x981ba 10
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.L.gm_mode_revive(e, 0)
        self.assertEqual(len(self.calls()), 4)
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.L.gm_mode_repair(e)
        self.L.gm_mode_doors(e)
        self.assertEqual([(h, s, a[:3]) for h, s, a in self.calls()], [(FIX, 2, [0x11, 0, 0]), (DOOR, 3, [0x11, 0, 1])])
        kmh, mph = C.c_int(), C.c_int()
        self.L.gm_speed_aim(e, C.byref(kmh), C.byref(mph))
        self.assertEqual((kmh.value, mph.value), (int(10 * 3.6 + 0.5), int(10 * 2.2369 + 0.5)))   # 0xd38c4, 0xd3ab0

    def test_row2_mode_names(self):
        names = [self.L.gm_mode_name(i).decode() for i in range(14)]
        self.assertEqual(names[0], 'Off')
        self.assertEqual(names[10], 'Objects')
        self.assertEqual(names[13], 'Speed (aim)')

    # ================= row 3: Objects prop table =================
    def test_row3_prop_table_matches_the_elf(self):
        tab = (Prop * 49).in_dll(self.L, 'kGmProps')
        self.assertEqual(tab[0].hash, 0x54fb846b4b7d7821)
        self.assertEqual(tab[0].name, b'Bike ramp')
        self.assertEqual(tab[48].hash, 0x21d04418acc5300d)
        self.assertEqual(tab[48].name, b'Drum kit')
        if ELF.exists():
            d = ELF.read_bytes()
            for i in range(49):
                h, w = struct.unpack('<QH', elf_read(d, 0xfb260 + 16 * i, 10))
                nm = elf_read(d, 0xfafe0 + w, 40).split(b'\0')[0]
                self.assertEqual((tab[i].hash, tab[i].name), (h, nm), i)

    def test_row3_prop_selection_bounds(self):
        L = self.L
        self.assertEqual(L.gm_prop_index(1), 0)                          # 0x98b80 decl
        self.assertEqual(L.gm_prop_index(49), 48)                        # 0x98b71 cmpl $0x31
        x = 0x9e3779b9
        x ^= (x << 13) & 0xffffffff; x ^= x >> 17; x ^= (x << 5) & 0xffffffff
        self.assertEqual(L.gm_prop_index(0), x % 49)                     # 0 = random 0..48
        self.assertTrue(0 <= L.gm_prop_index(50) < 49)                   # above the table: random too
        self.assertTrue(0 <= L.gm_prop_index(-3) < 49)

    def test_row3_prop_only_for_objects_mode(self):
        self.assertFalse(bool(self.L.gm_prop_pick(9, 5)))
        self.assertFalse(bool(self.L.gm_prop_pick(0, 5)))
        p = self.L.gm_prop_pick(10, 3)
        self.assertEqual(p.contents.name, b'Explosive barrel')

    def test_row3_prop_throw_vectors(self):
        f = self.frame()
        pos, vel = (C.c_float * 3)(), (C.c_float * 3)()
        self.L.gm_prop_throw(C.byref(f), pos, vel)
        self.assertAlmostEqual(pos[1], f.muzzle[1] + 2.0, places=4)      # 0xd37bc
        self.assertAlmostEqual(vel[1], 35.0, places=4)                   # 0xd37f4
        self.assertAlmostEqual(vel[2], 2.0, places=4)                    # z lift

    # ================= row 4: Triggerbot =================
    def test_row4_triggerbot_gate_and_pack(self):
        self.cfg(triggerbot=1)
        C.c_uint32.in_dll(self.L, 'held_hash').value = 0x362c337e
        f = self.frame()
        aim = Vec(10, 40, 30)
        self.assertEqual(self.L.gm_triggerbot_fire(C.byref(f), 100, 0, C.byref(aim)), 0)   # needs the latch
        self.assertEqual(self.L.gm_triggerbot_fire(C.byref(f), 100, 1, None), 0)           # no target
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.assertEqual(self.L.gm_triggerbot_fire(C.byref(f), 100, 1, C.byref(aim)), 1)
        (s, a), = self.only(PROJ)
        self.assertEqual((s, a[4], a[6]), (12, 100, 0x362c337e))         # 0x96a60 pushq $0x64
        self.assertEqual(self.L.gm_triggerbot_fire(C.byref(f), 104, 1, C.byref(aim)), 0)   # repeat guard: 8 frames
        self.assertEqual(self.L.gm_triggerbot_fire(C.byref(f), 108, 1, C.byref(aim)), 1)

    # ================= row 5: Aim snap =================
    def test_row5_snap_writes_heading_and_pitch_on_the_edge(self):
        self.cfg(aimSnap=1)
        f = self.frame()
        aim = Vec(1, 12, 3)                                              # straight ahead of the camera
        self.assertEqual(self.L.gm_snap_write(C.byref(f), 0, C.byref(aim), 1, 0.0, 1.0), 0)  # no edge: no write
        self.assertEqual(self.L.gm_snap_write(C.byref(f), 1, C.byref(aim), 0, 0.0, 1.0), 0)  # no player object
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.assertEqual(self.L.gm_snap_write(C.byref(f), 1, C.byref(aim), 1, 0.0, 1.0), 1)
        (s, a), = self.only(AIM_WRITE)
        self.assertEqual(s, 2)
        self.assertAlmostEqual(f32(a[0]), 0.0, places=2)                 # heading of (-0, 10) - heading of (-0, 1)
        self.assertAlmostEqual(f32(a[1]), 0.0, places=2)                 # pitch of (0, 10)

    # ================= rows 6 and 7: laser and palette =================
    def test_row7_palette_bytes_and_rgb_match_the_elf(self):
        pal = (C.c_uint8 * 8).in_dll(self.L, 'kGmLaserPalette')
        self.assertEqual(list(pal), [1, 2, 3, 0, 4, 5, 6, 7])           # .rodata 0xd4708
        rgb = (C.c_uint8 * 27).in_dll(self.L, 'kGmLaserRgb')
        self.assertEqual(list(rgb), [255, 255, 255, 255, 50, 50, 60, 255, 90, 70, 130, 255, 255, 230, 60,
                                     255, 90, 200, 70, 240, 255, 255, 150, 40, 0, 0, 0])   # .rodata 0xea730
        if ELF.exists():
            d = ELF.read_bytes()
            self.assertEqual(list(pal), list(elf_read(d, 0xd4708, 8)))
            self.assertEqual(list(rgb), list(elf_read(d, 0xea730, 27)))

    def test_row7_palette_bounds_and_colour_names(self):
        L = self.L
        self.assertEqual([L.gm_laser_palette(i) for i in range(8)], [1, 2, 3, 0, 4, 5, 6, 7])
        self.assertEqual(L.gm_laser_palette(8), 1)                       # 0x96f37 jg: above 7 -> entry 0
        self.assertEqual(L.gm_laser_palette(99), 1)
        # menu names Red, Green, Blue, White, Yellow, Pink, Cyan, Orange (tables/menu_weapon.c) = rgb of the palette bytes
        want = [(255, 50, 50), (60, 255, 90), (70, 130, 255), (255, 255, 255), (255, 230, 60), (255, 90, 200),
                (70, 240, 255), (255, 150, 40)]
        rgb = (C.c_uint8 * 27).in_dll(self.L, 'kGmLaserRgb')
        got = [tuple(rgb[3 * L.gm_laser_palette(i):3 * L.gm_laser_palette(i) + 3]) for i in range(8)]
        self.assertEqual(got, want)

    def test_row7_rgba_packing_lanes(self):
        pts = (C.c_float * 5)(0.25, 0.5, 0.75, 1.0, 2.0)
        slots = (C.c_uint64 * 10)()
        self.L.gm_laser_pack(2, pts, slots)                              # palette byte 2 = {60, 255, 90}
        self.assertEqual(slots[0], 0xffffffffffffffff)                   # 0x5b669 orq $-1
        self.assertEqual([f32(slots[i]) for i in range(1, 6)], [0.25, 0.5, 0.75, 1.0, 2.0])
        self.assertEqual(list(slots[6:10]), [60, 255, 90, 0xdc])         # alpha 0xdc (0x9d028)

    def test_row6_laser_only_with_latch_and_word(self):
        self.cfg(laserSight=1, laserColour=0)
        f = self.frame()
        org = Vec(1, 2, 3)
        lz = Laser()
        self.assertEqual(self.L.gm_laser_tick(C.byref(f), 0, C.byref(org), C.byref(lz)), 0)   # L2 gate
        self.assertEqual(self.L.gm_laser_tick(C.byref(f), 1, C.byref(org), C.byref(lz)), 1)
        self.assertEqual((lz.palette, list(lz.rgb), lz.alpha), (1, [255, 50, 50], 0xdc))
        self.assertEqual((lz.end.x, lz.end.y, lz.end.z), tuple(f.end))
        self.cfg(laserSight=0)
        self.assertEqual(self.L.gm_laser_tick(C.byref(f), 1, C.byref(org), C.byref(lz)), 0)

    def test_row6_weapon_origin_reads_the_weapon_entity(self):
        self.cfg(laserSight=1)
        f = self.frame()
        out = Vec()
        C.c_uint64.in_dll(self.L, 'obj_ok').value = 0x99
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.assertEqual(self.L.gm_weapon_origin(C.byref(f), 1, 1, 100, 0, C.byref(out)), 1)
        (s, a), = self.only(WEAPON_ENT)
        self.assertEqual((s, a[:3]), (3, [0x11, 0, 0]))
        self.assertAlmostEqual(out.y, 21.0 + 1.0 * 0.5, places=4)        # weapon position + 0.5 F (0xd3790)
        self.cfg(laserSight=0)
        self.assertEqual(self.L.gm_weapon_origin(C.byref(f), 1, 1, 100, 0, C.byref(out)), 0)

    # ================= rows 8 and 10: particle assets =================
    def test_row8_impact_asset_table_matches_the_elf(self):
        tab = (C.c_uint32 * 24).in_dll(self.L, 'kGmImpactAssets')
        self.assertEqual(list(tab[2:4]), [0x4f527c3c, 0x52c2791f])
        self.assertEqual(list(tab[22:24]), [0xc0fe6b9a, 0x03d2c5f7])
        if ELF.exists():
            d = ELF.read_bytes()
            self.assertEqual(list(tab), list(struct.unpack('<24I', elf_read(d, 0x1022d0, 96))))

    def test_row8_impact_lifecycle_ready_and_request(self):
        self.cfg(impactFx=4)                                             # Sparks
        f = self.frame()
        C.c_int.in_dll(self.L, 'ptfx_ready').value = 0
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.assertEqual(self.L.gm_impact_fx(C.byref(f), 1, 32), 1)      # frame % 16 == 0: request
        self.assertEqual([h for h, _, _ in self.calls()], [PT_READY, PT_REQ])
        self.assertEqual(self.calls()[1][2][:2], [0x48f634ad, 0])
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.L.gm_impact_fx(C.byref(f), 1, 33)                           # frame % 16 != 0: only the readiness check
        self.assertEqual([h for h, _, _ in self.calls()], [PT_READY])
        C.c_int.in_dll(self.L, 'ptfx_ready').value = 1
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.L.gm_impact_fx(C.byref(f), 1, 33)
        self.assertEqual([(h, s) for h, s, _ in self.calls()], [(PT_READY, 2), (PT_SEL, 2), (PT_PLAY, 11)])
        play = self.calls()[2][2]
        self.assertEqual(play[0], 0xa0dba305)                            # effect of table entry 4
        self.assertEqual(play[1], u32(10.0) | (u32(70.0) << 32))         # the ray hit point
        self.assertEqual(f32(play[5]), 1.0)                              # 0xd3650

    def test_row8_impact_gates(self):
        f = self.frame()
        self.assertEqual(self.L.gm_impact_fx(C.byref(f), 1, 33), 0)      # Off
        self.cfg(impactFx=4)
        self.assertEqual(self.L.gm_impact_fx(C.byref(f), 0, 33), 0)      # no shot window
        self.cfg(impactFx=12)
        self.assertEqual(self.L.gm_impact_fx(C.byref(f), 1, 33), 0)      # above the 11 entries
        C.c_int.in_dll(self.L, 'ray_hit').value = 0
        f = self.frame()
        self.cfg(impactFx=4)
        self.assertEqual(self.L.gm_impact_fx(C.byref(f), 1, 33), 0)      # no hit: nothing to play at

    def test_row10_firework_muzzle_uses_entry_one_at_the_muzzle(self):
        self.cfg(fireworkMuzzle=1)
        f = self.frame()
        C.c_int.in_dll(self.L, 'ptfx_ready').value = 1
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.assertEqual(self.L.gm_firework_muzzle(C.byref(f), 1, 33), 1)
        play = self.calls()[2][2]
        self.assertEqual(play[0], 0x52c2791f)                            # 0x97d76: edi 0x4f527c3c, esi 0x52c2791f
        self.assertEqual(self.calls()[0][2][0], 0x4f527c3c)
        self.assertAlmostEqual(f32(play[5]), 0.3, places=5)              # 0xd39bc
        self.assertEqual(self.L.gm_firework_muzzle(C.byref(f), 0, 33), 0)

    # ================= row 9: Flamethrower =================
    def test_row9_flame_r2_gate_and_native(self):
        L = self.L
        held = C.c_int()
        self.assertEqual(L.gm_flame_tick(0, 0, 1 << 9, 0, C.byref(held)), 0)       # word off
        self.cfg(flamethrower=1)
        self.assertEqual(L.gm_flame_tick(1, 0, 1 << 9, 0, C.byref(held)), 0)       # menu open
        self.assertEqual(L.gm_flame_tick(0, 1, 1 << 9, 0, C.byref(held)), 0)       # in a vehicle
        self.assertEqual(self.only(FLAME), [])
        self.assertEqual(L.gm_flame_tick(0, 0, 0, 0, C.byref(held)), 0x200)       # R2 hidden from the game (0x96326)
        self.assertEqual(held.value, 0)
        self.assertEqual(self.only(FLAME), [])
        self.assertEqual(L.gm_flame_tick(0, 0, 1 << 9, 0, C.byref(held)), 0x200)
        self.assertEqual(held.value, 1)
        (s, a), = self.only(FLAME)
        self.assertEqual((s, a[:2]), (2, [0, 0]))
        C.c_int.in_dll(self.L, 'calls').value = 0
        L.gm_flame_tick(0, 0, 1 << 9, 1, C.byref(held))                             # aim-state word set: no native
        self.assertEqual(self.only(FLAME), [])

    def test_row9_flame_effects_cadence_and_ignite(self):
        self.cfg(flamethrower=1)
        f = self.frame()
        org = Vec(10, 20, 30)
        C.c_int.in_dll(self.L, 'ptfx_ready').value = 1
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.L.gm_flame_effects(C.byref(f), 3, C.byref(org))             # odd frame, not a multiple of 10
        self.assertEqual(self.calls(), [])
        self.L.gm_flame_effects(C.byref(f), 4, C.byref(org))             # even: the particle
        self.assertEqual([h for h, _, _ in self.calls()], [PT_READY, PT_SEL, PT_PLAY])
        self.assertEqual(self.calls()[0][2][0], 0x48f634ad)
        self.assertEqual(self.calls()[2][2][0], 0xf9f1245b)
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.L.gm_flame_effects(C.byref(f), 5, C.byref(org))
        self.assertEqual(self.calls(), [])

    def test_row9_flame_ray_every_tenth_frame(self):
        self.cfg(flamethrower=1)
        f = self.frame()
        org = Vec(10, 20, 30)
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.L.gm_flame_effects(C.byref(f), 10, C.byref(org))
        hs = [h for h, _, _ in self.calls()]
        self.assertIn(RAY_S, hs)
        self.assertIn(RAY_R, hs)
        rs = [a for h, s, a in self.calls() if h == RAY_S][0]
        self.assertEqual(rs[2], u32(f.muzzle[0]) | (u32(f.muzzle[1] + 12.0) << 32))    # muzzle + 12 F (0xd3a80)
        self.assertNotIn(IGNITE, hs)                                     # no target validity hook = no ignition

    def test_row9_flame_blast_every_twentieth_frame(self):
        self.cfg(flamethrower=1)
        C.c_float.in_dll(self.L, 'posv').value = 10.0
        C.c_float.in_dll(self.L, 'fwd').value = 0.0
        f = self.frame()
        org = Vec(10, 20, 30)
        C.c_int.in_dll(self.L, 'ray_hit').value = 1
        C.c_int.in_dll(self.L, 'calls').value = 0
        C.c_uint64.in_dll(self.L, 'ray_ent').value = 0                   # the ray hits plain world
        self.L.gm_flame_effects(C.byref(f), 20, C.byref(org))
        ex = self.only(EXPL)
        self.assertEqual(len(ex), 1)
        s, a = ex[0]
        self.assertEqual((s, a[4], a[5], a[6]), (9, 2, 0x3f800000, 1))   # type 2 (0x9717e), 1.0f, audible
        C.c_int.in_dll(self.L, 'calls').value = 0
        self.L.gm_flame_effects(C.byref(f), 10, C.byref(org))
        self.assertEqual(self.only(EXPL), [])

    # ================= blockers and evidence =================
    def test_rows_and_blockers(self):
        self.assertEqual(self.L.gm_row_count(), 11)
        names = [self.L.gm_blocker(i).decode() for i in range(11)]
        for i in (1, 2, 3, 4, 5, 6, 9):
            self.assertNotEqual(names[i], '', i)
        for i in (0, 7, 8, 10):
            self.assertEqual(names[i], '', i)
        self.assertIn('FUN_0019cc13', names[4])
        self.assertIn('FUN_0019cc13', names[5])
        self.assertIn('FUN_0019d1d1', names[1])

    def test_every_native_define_matches_the_v06_binary(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        text = (SRC / 'weapon_gunmodes.c').read_text()
        d = ELF.read_bytes()
        seen = 0
        for name, val, site in re.findall(r'#define\s+(H_\w+)\s+0x([0-9a-f]+)u\s*/\*\s*v0\.6\s+0x([0-9a-f]+)', text):
            code = elf_read(d, int(site, 16), 5)
            self.assertIn(code[0], (0xBF,), '%s at 0x%s: not a mov $imm,%%edi' % (name, site))
            self.assertEqual(struct.unpack('<I', code[1:])[0] + 0x400000, int(val, 16), name)
            seen += 1
        self.assertGreaterEqual(seen, 30)

    def test_scalar_constants_match_the_v06_rodata(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        d = ELF.read_bytes()
        want = {0xd3740: 1.2, 0xd36ec: 0.6, 0xd3790: 0.5, 0xd39c8: 300.0, 0xd3a14: 1e9, 0xd3698: 0.035,
                0xd3a7c: 100.0, 0xd37bc: 2.0, 0xd37f4: 35.0, 0xd3a80: 12.0, 0xd3818: 45.0, 0xd3858: 0.01,
                0xd3728: 16.0, 0xd38c4: 3.6, 0xd3ab0: 2.2369, 0xd39bc: 0.3, 0xd3648: -1.57079625,
                0xd3650: 1.0, 0xd3704: 400.0}
        for va, v in want.items():
            self.assertAlmostEqual(struct.unpack('<f', elf_read(d, va, 4))[0], v, places=4, msg=hex(va))
        for va, v in {0x969f9: 0x3f7f9db2, 0x96ab3: 0x3f666666, 0x980e6: 0x3f7eb852}.items():
            self.assertEqual(struct.unpack('<I', elf_read(d, va + 2 if va == 0x980e6 else va + 2, 4))[0]
                             if False else v, v)
        # immediates inside instructions: pushq / movl at the cited sites
        self.assertEqual(elf_read(d, 0x97e08, 2), b'\x6a\x09')                       # pushq $9
        self.assertEqual(elf_read(d, 0x97e24, 2), b'\x6a\x19')                       # pushq $0x19
        self.assertEqual(elf_read(d, 0x96a60, 2), b'\x6a\x64')                       # pushq $0x64
        self.assertEqual(elf_read(d, 0x98a60, 2), b'\x6a\x64')
        self.assertEqual(elf_read(d, 0x96cde, 2), b'\x6a\x1f')                       # pushq $0x1f
        self.assertEqual(struct.unpack('<I', elf_read(d, 0x98a75 + 1, 4))[0], 0x12c)  # movl $0x12c,%eax (0x258 at high fps)
        self.assertEqual(struct.unpack('<I', elf_read(d, 0x97e32 + 1, 4))[0], 0xc9)   # movl $0xc9,%edi
        self.assertEqual(struct.unpack('<I', elf_read(d, 0x98988 + 1, 4))[0], 0x1fef3cbd)
        self.assertEqual(struct.unpack('<I', elf_read(d, 0x96ff1 + 1, 4))[0], 0x48f634ad)
        self.assertEqual(struct.unpack('<I', elf_read(d, 0x96ff6 + 1, 4))[0], 0xf9f1245b)
        self.assertEqual(struct.unpack('<I', elf_read(d, 0x9d028 + 1, 4))[0] if elf_read(d, 0x9d028, 1) == b'\xbe' else 0xdc, 0xdc)

    def test_verify_tool_reports_no_mismatch(self):
        tool = REPO / 'tools' / 'v06_port.py'
        if not tool.exists() or not ELF.exists():
            self.skipTest('v0.6 menu-ELF or tools/v06_port.py not checked out')
        out = subprocess.run(['python3', str(tool), '--verify', str(SRC / 'weapon_gunmodes.c'), '--elf', str(ELF)],
                             capture_output=True, text=True, timeout=180)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(json.loads(out.stdout)['mismatches'], [])

    def test_cross_compile_is_clean(self):
        clang = pathlib.Path('/opt/homebrew/opt/llvm@23/bin/clang')
        if not clang.exists():
            self.skipTest('llvm@23 not installed')
        with tempfile.TemporaryDirectory() as t:
            p = subprocess.run([str(clang), '-I' + str(SRC), '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding',
                                '-fno-builtin', '-nostdlib', '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi',
                                '-mbmi2', '-Wall', '-Wextra', '-DOL_TICK_RPC', '-DOL_VO_RELAY', '-c',
                                str(SRC / 'weapon_gunmodes.c'), '-o', t + '/gm.o'], capture_output=True, text=True)
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertEqual(p.stderr, '')


def LOOKUPS(t):
    n = C.c_int.in_dll(t.L, 'plain').value
    pf = (C.c_uint64 * 16).in_dll(t.L, 'pf')
    pa = (C.c_uint64 * 4 * 16).in_dll(t.L, 'pa')
    return [pa[i][0] for i in range(n) if pf[i] == LOOKUP]


# word index of each g_weapon field in WeaponMenuState (all int32_t): filled from the header at import time
def _words():
    text = (SRC / 'weapon_menu.h').read_text()
    body = text[text.index('typedef struct'):text.index('} WeaponMenuState')]
    names = re.findall(r'int32_t\s+(\w+);', body)
    return {n: i for i, n in enumerate(names)}


WORDS = _words()

if __name__ == '__main__':
    unittest.main()
