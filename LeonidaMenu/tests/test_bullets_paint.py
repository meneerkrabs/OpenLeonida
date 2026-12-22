"""kWeaponBullets (4 rows) + Paint (4 rows): pins addresses, slots, lanes and constants of bullets_paint.c (host only).

v0.6 source: leonida06-menu.elf .text 0x20a55..0x20f24 (explosion table), 0x97c57..0x97cfb (Fire ammo), 0x984b9..0x98916
(Bullet type), 0x9d113/0x9d17a/0x9cf1d/0x6b1a8/0x65cc8/0x5c049 (helpers), 0x14141..0x141a8 (page-41 replace). Handlers are
the dispatcher immediate + 0x400000. Tables and immediates are re-read from the ELF when it is present."""
import ctypes as C
import json
import os
import pathlib
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parents[1]
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]

IGNITE, EXPLOSION, PROJ, REMOVE, ADD, SPECIAL = 0x6f54400, 0x6f54b00, 0x6fc89d0, 0x71a0790, 0x7193a60, 0x707c390
TO_OBJ, LOOKUP, VEHDATA = 0xaccc70, 0x1ed7be0, 0xa9cb50
TBL_PTR, TBL_CNT, DUMMY = 0xdb455f0, 0xdb455f8, 0xdb45650

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "bullets_paint.h"
typedef struct { uintptr_t a; uint32_t v; } M;
static M mem[1024]; static int nm;
void mem_set(uintptr_t a, uint32_t v) { for (int i = 0; i < nm; ++i) if (mem[i].a == a) { mem[i].v = v; return; } mem[nm].a = a; mem[nm++].v = v; }
uint32_t mem_get(uintptr_t a) { for (int i = 0; i < nm; ++i) if (mem[i].a == a) return mem[i].v; return 0; }
void mem_clear(void) { nm = 0; }
int nwr; uintptr_t wr_a[512]; uint32_t wr_v[512];
int calls; uint64_t ch[32]; uint64_t ca[32][12]; int cs[32];
int plain; uint64_t pf[32]; uint64_t pa[32][2];
int sound_fail; int lookup_ok = 1;
void st_reset(void) { nm = 0; nwr = 0; calls = 0; plain = 0; sound_fail = 0; lookup_ok = 1; }
uint32_t fx_read32(uintptr_t a) { return mem_get(a); }
uint64_t fx_read64(uintptr_t a) { return (uint64_t)mem_get(a) | ((uint64_t)mem_get(a + 4) << 32); }
void fx_write32(uintptr_t a, uint32_t v) { if (nwr < 512) { wr_a[nwr] = a; wr_v[nwr++] = v; } mem_set(a, v); }
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; }
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4]) {
  if (calls < 32) { ch[calls] = h; cs[calls] = n; memset(ca[calls], 0, sizeof ca[calls]); for (int i = 0; i < n && i < 12; ++i) ca[calls][i] = a[i]; ++calls; }
  if (out) { out[0] = out[1] = out[2] = out[3] = 0; if (h == 0x707c390u) out[0] = 0x4242; }
}
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n) {
  if (plain < 32) { pf[plain] = f; pa[plain][0] = n > 0 ? a[0] : 0; ++plain; }
  if (f == 0xaccc70u) { const uint64_t* e = (const uint64_t*)(uintptr_t)a[0]; return e[0] ? 0x10000u + e[0] * 0x100u : 0; } /* handle -> object */
  if (f == 0x1ed7be0u) return lookup_ok;
  if (f == 0xa9cb50u) return 0x700000;                      /* vehicle data */
  if (f == 0x422430u || f == 0x4226d0u || f == 0x897140u) return 1;
  return 0;
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { uint32_t p, q; memcpy(&p, &x, 4); memcpy(&q, &y, 4); return p | ((uint64_t)q << 32); }
FxVec3 fx_vec3(const uint64_t o[4]) { (void)o; FxVec3 v = {0, 0, 0}; return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* o) { (void)o; return 0; }
void fx_sound_fail(void) { ++sound_fail; }
void fx_sound_ok(void) {}
"""


def elf_read(data, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return data[off + va - v:off + va - v + n]
    raise AssertionError(hex(va))


class Ent(C.Structure):
    _fields_ = [('slot', C.c_uint64 * 2)]


class Vec(C.Structure):
    _fields_ = [('x', C.c_float), ('y', C.c_float), ('z', C.c_float)]


class Frame(C.Structure):  # GmFrame, weapon_gunmodes.h
    _fields_ = [('ped', C.c_uint64 * 2), ('pos', C.c_float * 3), ('cam', C.c_float * 3), ('fwd', C.c_float * 3),
                ('muzzle', C.c_float * 3), ('end', C.c_float * 3), ('hit', C.c_float * 3),
                ('ped_obj', C.c_size_t), ('veh_obj', C.c_size_t), ('have_hit', C.c_int), ('dist2', C.c_float)]


class Expl(C.Structure):
    _fields_ = [('base', C.c_uint64), ('count', C.c_uint32), ('prev', C.c_uint8 * 2), ('bk', (C.c_uint32 * 128) * 2)]


class Cat(C.Structure):
    _fields_ = [('hash', C.c_uint32), ('name_off', C.c_uint16), ('group', C.c_uint8), ('kind', C.c_uint8), ('name', C.c_char_p)]


def f32(f):
    return struct.unpack('<I', struct.pack('<f', f))[0]


class BulletsPaint(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        t = tempfile.TemporaryDirectory()
        cls.addClassCleanup(t.cleanup)
        tmp = pathlib.Path(t.name)
        (tmp / 'stub.c').write_text(STUB)
        lib = tmp / 'bp.so'
        p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC), '-shared', '-fPIC',
                            str(SRC / 'bullets_paint.c'), str(tmp / 'stub.c'), '-o', str(lib)],
                           capture_output=True, text=True, timeout=120)
        if p.returncode:
            raise AssertionError(p.stderr)
        L = cls.L = C.CDLL(str(lib))
        E, F = Ent, C.POINTER(Frame)
        for n, (r, a) in {
            'bp_expl_tick': (C.c_int, [C.POINTER(Expl), C.c_int, C.c_int]),
            'bp_obj_ok': (C.c_int, [C.c_size_t]), 'bp_obj_excluded': (C.c_int, [C.c_size_t, E]),
            'bp_target_valid': (C.c_int, [C.c_size_t, E]),
            'bp_hit_object': (C.c_size_t, [F, E, C.POINTER(C.c_size_t)]),
            'bp_fire_ammo_entity': (C.c_int, [F, E, C.c_int, C.c_int]),
            'bp_fire_ammo_ground': (C.c_int, [F, E, C.c_int, C.c_int]),
            'bp_bullet_type': (C.c_int, [F, C.c_int, C.c_int]),
            'bp_paint_cat': (C.POINTER(Cat), [C.c_int]), 'bp_paint_row_arg': (C.c_int, [C.c_int]),
            'bp_paint_removable': (C.c_int, [C.c_int]), 'bp_paint_undo_recorded': (C.c_int, [C.c_int]),
            'bp_paint_token': (C.c_uint32, [C.c_size_t, C.c_uint32]),
            'bp_paint_apply': (C.c_int, [E, C.c_int, C.c_uint32]),
            'bp_blocker': (C.c_char_p, [C.c_int]), 'bp_row_count': (C.c_int, []),
            'mem_set': (None, [C.c_size_t, C.c_uint32]), 'mem_get': (C.c_uint32, [C.c_size_t]),
        }.items():
            fn = getattr(L, n)
            fn.restype, fn.argtypes = r, a
        L.st_reset.restype = None

    def setUp(self):
        self.L.st_reset()

    def g(self, name):
        return C.c_int.in_dll(self.L, name).value

    def calls(self):
        ch = (C.c_uint64 * 32).in_dll(self.L, 'ch')
        ca = (C.c_uint64 * 12 * 32).in_dll(self.L, 'ca')
        cs = (C.c_int * 32).in_dll(self.L, 'cs')
        return [(ch[i], cs[i], list(ca[i])) for i in range(self.g('calls'))]

    def frame(self, **kw):
        f = Frame()
        f.ped[0] = 0x11
        f.muzzle[:] = [1.0, 2.0, 3.0]
        f.end[:] = [4.0, 5.0, 6.0]
        f.hit[:] = [7.0, 8.0, 9.0]
        f.ped_obj, f.veh_obj, f.have_hit, f.dist2 = 0x11000, 0, 1, 400.0
        for k, v in kw.items():
            setattr(f, k, v)
        return f

    def obj(self, addr, typ=3):
        self.L.mem_set(addr + 0x30, typ)
        self.L.mem_set(addr + 0x9c, 5)
        self.L.mem_set(addr + 0x38, 0x500000)  # aligned, inside the pointer range

    # ---- rows 0, 1: explosion table ----
    def table(self, n=3, base=0x100000):
        self.L.mem_set(TBL_PTR, base)
        self.L.mem_set(TBL_PTR + 4, 0)
        self.L.mem_set(TBL_CNT, n)
        for i in range(n):
            self.L.mem_set(base + i * 0xc0 + 0xac, 0x100 + i)
            self.L.mem_set(base + i * 0xc0 + 0x70, 0x200 + i)
        self.L.mem_set(DUMMY + 0xac, 0x1ac)
        self.L.mem_set(DUMMY + 0x70, 0x170)

    def test_explosion_effects_zero_and_restore(self):
        self.table()
        s = Expl()
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 1, 0), 4)           # 3 entries + the dummy
        for i in range(3):
            self.assertEqual(self.L.mem_get(0x100000 + i * 0xc0 + 0xac), 0)
            self.assertEqual(self.L.mem_get(0x100000 + i * 0xc0 + 0x70), 0x200 + i)   # shake untouched
        self.assertEqual(self.L.mem_get(DUMMY + 0xac), 0)
        self.assertEqual((s.base, s.count, s.prev[0], s.prev[1]), (0x100000, 3, 1, 0))
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 1, 0), 0)           # steady state: no writes
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 0, 0), 4)           # off: the backups go back
        for i in range(3):
            self.assertEqual(self.L.mem_get(0x100000 + i * 0xc0 + 0xac), 0x100 + i)
        self.assertEqual(self.L.mem_get(DUMMY + 0xac), 0x1ac)

    def test_explosion_shake_uses_field_0x70(self):
        self.table()
        s = Expl()
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 0, 1), 4)
        for i in range(3):
            self.assertEqual(self.L.mem_get(0x100000 + i * 0xc0 + 0x70), 0)
            self.assertEqual(self.L.mem_get(0x100000 + i * 0xc0 + 0xac), 0x100 + i)
        self.assertEqual((s.prev[0], s.prev[1]), (0, 1))
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 0, 0), 4)
        self.assertEqual(self.L.mem_get(0x100000 + 0x70), 0x200)

    def test_explosion_bad_table_and_reload(self):
        s = Expl()
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 0, 0), 0)           # both off, nothing applied
        self.table(n=0)
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 1, 1), 0)           # count 0 rejected (0x20b56)
        self.table(n=128)
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 1, 1), 0)           # count 128 rejected
        self.table(n=3)
        self.L.mem_set(TBL_PTR, 0x100004)
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 1, 1), 0)           # misaligned pointer rejected
        self.table(n=3)
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 1, 0), 4)
        self.table(n=3, base=0x200000)                                       # the game reloaded the table
        self.assertEqual(self.L.bp_expl_tick(C.byref(s), 1, 0), 4)           # applied again on the new one
        self.assertEqual(self.L.mem_get(0x200000 + 0xac), 0)

    # ---- row 2: Fire ammo ----
    def test_fire_ammo_entity_ignite(self):
        self.obj(0x30000)  # type 3
        hit = Ent((C.c_uint64 * 2)(0x2, 0))                       # obj_of -> 0x10000 + 0x200
        self.L.mem_set(0x10200 + 0x30, 3)
        self.L.mem_set(0x10200 + 0x9c, 5)
        self.L.mem_set(0x10200 + 0x38, 0x500000)
        f = self.frame()
        self.assertEqual(self.L.bp_fire_ammo_entity(C.byref(f), hit, 1, 1), 1)
        self.assertEqual(self.calls()[-1], (IGNITE, 5, [2, 0, 0x3f800000, 0, 0] + [0] * 7))
        self.L.st_reset()
        self.L.mem_set(0x10200 + 0x30, 3)
        self.assertEqual(self.L.bp_fire_ammo_entity(C.byref(f), hit, 0, 1), 0)   # outside the shot window
        self.assertEqual(self.L.bp_fire_ammo_entity(C.byref(f), hit, 1, 0), 0)   # word off
        f2 = self.frame(have_hit=0)
        self.assertEqual(self.L.bp_fire_ammo_entity(C.byref(f2), hit, 1, 1), 0)  # no hit
        f3 = self.frame(ped_obj=0x10200)
        self.assertEqual(self.L.bp_fire_ammo_entity(C.byref(f3), hit, 1, 1), 0)  # the hit object is the ped
        self.assertEqual(self.calls(), [])

    def test_target_valid_predicates(self):
        ped = Ent((C.c_uint64 * 2)(0x11, 0))
        self.L.mem_set(0x40030, 1)
        self.assertEqual(self.L.bp_target_valid(0x40000, ped), 1)               # other types pass
        self.L.mem_set(0x40000 + 0xe8, 0x180000)
        self.assertEqual(self.L.bp_target_valid(0x40000, ped), 0)               # (flags & 0x380000) == 0x180000
        self.L.mem_set(0x40000 + 0xe8, 0x080000)
        self.assertEqual(self.L.bp_target_valid(0x40000, ped), 1)
        self.L.mem_set(0x40030, 2)                                              # type 2: needs the 0x65cc8 test
        self.L.mem_set(0x40038, 0x500000)
        self.assertEqual(self.L.bp_target_valid(0x40000, ped), 1)
        self.L.mem_set(0x40038, 0x500004)                                       # misaligned +0x38 -> not ok
        self.assertEqual(self.L.bp_target_valid(0x40000, ped), 0)

    def test_fire_ammo_ground_explosion(self):
        f = self.frame(have_hit=1, dist2=26.0)
        ground = Ent((C.c_uint64 * 2)(0, 0))                                    # empty handle: the ground
        self.assertEqual(self.L.bp_fire_ammo_ground(C.byref(f), ground, 1, 1), 1)
        h, n, a = self.calls()[-1]
        self.assertEqual((h, n), (EXPLOSION, 9))
        self.assertEqual(a[:2], [0x11, 0])
        self.assertEqual(a[2], f32(7.0) | (f32(8.0) << 32))
        self.assertEqual(a[3:9], [f32(9.0), 2, 0x3f800000, 1, 0, 0])            # type 2, scale 1.0f, audible
        self.L.st_reset()
        self.assertEqual(self.L.bp_fire_ammo_ground(C.byref(self.frame(dist2=25.0)), ground, 1, 1), 0)  # needs > 5 m
        self.assertEqual(self.L.bp_fire_ammo_ground(C.byref(self.frame(have_hit=0)), ground, 1, 1), 0)
        self.assertEqual(self.L.bp_fire_ammo_ground(C.byref(f), ground, 0, 1), 0)
        self.assertEqual(self.calls(), [])

    # ---- row 3: Bullet type ----
    def test_bullet_type_projectile(self):
        asset = [0, 0x1fef3cbd, 0x7115d13a, 0xcecd88ab, 0xf591e1d5, 0x9c7767fe]
        f = self.frame()
        for t in (1, 2, 3, 4, 5):
            self.L.st_reset()
            self.assertEqual(self.L.bp_bullet_type(C.byref(f), 1, t), 1)
            h, n, a = self.calls()[-1]
            self.assertEqual((h, n), (PROJ, 12))
            self.assertEqual(a, [f32(1.0) | (f32(2.0) << 32), f32(3.0), f32(4.0) | (f32(5.0) << 32), f32(6.0),
                                 30, 1, asset[t], 0x11, 0, 1, 0xbf800000, 1])
            self.assertEqual(self.L.pf[0] if False else (C.c_uint64 * 32).in_dll(self.L, 'pf')[0], LOOKUP)
        self.assertEqual(self.L.bp_bullet_type(C.byref(f), 1, 0), 0)
        self.assertEqual(self.L.bp_bullet_type(C.byref(f), 1, 6), 0)

    def test_bullet_type_gates(self):
        self.assertEqual(self.L.bp_bullet_type(C.byref(self.frame()), 0, 1), 0)                   # no shot window
        self.assertEqual(self.L.bp_bullet_type(C.byref(self.frame(veh_obj=0x5)), 1, 2), 0)        # types 1, 2: not in a vehicle
        self.assertEqual(self.L.bp_bullet_type(C.byref(self.frame(dist2=100.0)), 1, 1), 0)        # and > 10 m
        self.assertEqual(self.L.bp_bullet_type(C.byref(self.frame(veh_obj=0x5, dist2=1.0)), 1, 3), 1)  # types 3..5 skip both
        self.L.st_reset()
        C.c_int.in_dll(self.L, 'lookup_ok').value = 0
        self.assertEqual(self.L.bp_bullet_type(C.byref(self.frame()), 1, 1), -1)                  # asset not loaded: tone 6
        self.assertEqual(self.g('sound_fail'), 1)
        self.assertEqual(self.calls(), [])

    # ---- rows 4..7: Paint ----
    def test_paint_categories_match_elf_table(self):
        names = {114: b'Paint type', 115: b'Respray', 84: b'Livery', 116: b'Body trim'}
        want = {114: (0x1b060a0c, 0x576, 3, 10), 115: (0x45080836, 0x581, 3, 10), 84: (0x805d8f10, 0x3f3, 3, 8),
                116: (0xd2d6addc, 0x589, 3, 10)}
        for arg, w in want.items():
            c = self.L.bp_paint_cat(arg).contents
            self.assertEqual((c.hash, c.name_off, c.group, c.kind), w)
            self.assertEqual(c.name, names[arg])
        for arg in (0, 83, 85, 111, 113, 117):
            self.assertFalse(self.L.bp_paint_cat(arg))
        self.assertEqual([self.L.bp_paint_row_arg(r) for r in range(8)], [-1, -1, -1, -1, 114, 115, 84, 116])
        if ELF.exists():
            d = ELF.read_bytes()
            for arg, w in want.items():
                self.assertEqual(struct.unpack('<IHBB', elf_read(d, 0xfa250 + 8 * arg, 8)), w)
                off = 0x105830 + w[1]
                self.assertEqual(elf_read(d, off, len(names[arg]) + 1), names[arg] + b'\0')

    def test_paint_removable_and_undo(self):
        # 0x14378: group != 0, then kind & 7 must be 0 (0x1437f), then the hash must not be in .rodata 0xfc130.
        # kind 10 (arg 114..116) has bit 1 set -> not removable; arg 84 has kind 8 -> removable.
        self.assertEqual([self.L.bp_paint_removable(a) for a in (114, 115, 84, 116)], [0, 0, 1, 0])
        self.assertEqual([self.L.bp_paint_undo_recorded(a) for a in (84, 110, 111, 114)], [1, 1, 0, 0])
        for h in (0x1b060a0c, 0x45080836, 0xd2d6addc, 0x805d8f10):
            self.assertNotIn(h, list((C.c_uint32 * 10).in_dll(self.L, 'kBpNoRemove')))

    def vehicle(self, tokens):
        """vehicle data at 0x700000: list pointer +0x308, count +0x304; entry -> category (+0x10, hash at +0xc), token +0x1c."""
        self.L.mem_set(0x700000 + 0x308, 0x710000)
        self.L.mem_set(0x700000 + 0x30c, 0)
        self.L.mem_set(0x700000 + 0x304, len(tokens))
        for i, (cat, tok) in enumerate(tokens):
            ent, cp = 0x720000 + i * 0x100, 0x730000 + i * 0x100
            self.L.mem_set(0x710000 + i * 8, ent)
            self.L.mem_set(0x710000 + i * 8 + 4, 0)
            self.L.mem_set(ent + 0x10, cp)
            self.L.mem_set(ent + 0x14, 0)
            self.L.mem_set(cp + 0xc, cat)
            self.L.mem_set(ent + 0x1c, tok)
        self.L.mem_set(0x10000 + 0x100 * 0x7 + 0x9c, 77)   # veh handle 7 -> object 0x10700

    def test_paint_apply_replace_add_and_noop(self):
        veh = Ent((C.c_uint64 * 2)(0x7, 0))
        self.vehicle([(0x1111, 5), (0x1b060a0c, 0xaaa)])
        self.assertEqual(self.L.bp_paint_token(0x700000, 0x1b060a0c), 0xaaa)
        self.assertEqual(self.L.bp_paint_token(0x700000, 0x9999), 0)
        self.assertEqual(self.L.bp_paint_apply(veh, 114, 0xaaa), 0)           # already that token
        self.assertEqual(self.calls(), [])
        self.assertEqual(self.L.bp_paint_apply(veh, 114, 0xbbb), 2)           # remove the old, add the new
        self.assertEqual(self.calls(), [(REMOVE, 3, [7, 0, 0xaaa] + [0] * 9), (ADD, 3, [7, 0, 0xbbb] + [0] * 9)])
        self.L.st_reset()
        self.vehicle([(0x1111, 5)])
        self.assertEqual(self.L.bp_paint_apply(veh, 116, 0xccc), 1)           # nothing installed: add only
        self.assertEqual(self.calls(), [(ADD, 3, [7, 0, 0xccc] + [0] * 9)])
        self.assertEqual(self.L.bp_paint_apply(veh, 5, 1), -1)                # unknown arg
        self.assertEqual(self.L.bp_paint_apply(Ent((C.c_uint64 * 2)(0, 0)), 114, 1), -1)

    def test_blockers(self):
        self.assertEqual(self.L.bp_row_count(), 8)
        self.assertEqual([self.L.bp_blocker(r) for r in range(4)], [b''] * 4)
        for r in range(4, 8):
            self.assertIn(b'page-41', self.L.bp_blocker(r))

    # ---- constants against the ELF ----
    def test_elf_constants(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not present')
        d = ELF.read_bytes()

        def imm(va, op=1):
            return struct.unpack('<I', elf_read(d, va + op, 4))[0]
        for site, want in ((0x97ca2, IGNITE), (0x9d1bb, EXPLOSION), (0x9cf88, PROJ), (0x14182, REMOVE), (0x141a3, ADD),
                           (0x6b253, SPECIAL)):
            self.assertEqual(imm(site) + 0x400000, want, hex(site))
        self.assertEqual(imm(0x9851f), LOOKUP)
        self.assertEqual(imm(0x20add), DUMMY)
        self.assertEqual(imm(0x13cb2), VEHDATA)
        self.assertEqual(elf_read(d, 0x97c9f, 2), b'\x6a\x05')                      # 5 slots
        self.assertEqual(elf_read(d, 0x9d1b8, 2), b'\x6a\x09')                      # 9 slots (ADD_OWNED_EXPLOSION)
        self.assertEqual(elf_read(d, 0x98543, 2), b'\x6a\x1e')                      # damage 30
        self.assertEqual(elf_read(d, 0x14177, 2), b'\x6a\x03')                      # 3 slots
        self.assertEqual(struct.unpack('<6I', elf_read(d, 0x102330, 24))[1:], (0x1fef3cbd, 0x7115d13a, 0xcecd88ab, 0xf591e1d5, 0x9c7767fe))
        self.assertEqual(elf_read(d, 0x1024d9, 2), b'\xac\x70')                     # effects +0xac, shake +0x70
        self.assertEqual(struct.unpack('<f', elf_read(d, 0xd3a7c, 4))[0], 100.0)
        self.assertEqual(struct.unpack('<f', elf_read(d, 0xd36f4, 4))[0], 25.0)
        self.assertEqual(struct.unpack('<10I', elf_read(d, 0xfc130, 40)), tuple((C.c_uint32 * 10).in_dll(self.L, 'kBpNoRemove')))
        self.assertEqual(tuple((C.c_uint8 * 3).in_dll(self.L, 'kBpPedFlagBits')), tuple(elf_read(d, 0xfce40, 3)))
        self.assertEqual(struct.unpack('<2Q', struct.pack('<q', -0x40e251beaba48a3) + struct.pack('<Q', 0x6b13b6b43f959856)),
                         tuple((C.c_uint64 * 2).in_dll(self.L, 'kBpProtectedModel')))
        # menu words and state addresses of the 0x20a66 / 0x20a7a / 0x97c57 / 0x984c6 reads
        for va, word in ((0x20a66, 0x184a20), (0x20a7a, 0x184a24), (0x97c57, 0x182550), (0x984c6, 0x182554)):
            # rip-relative cmpl/movl: disp32 at the end of the instruction
            hit = False
            for dpos, imm in ((2, 1), (2, 0), (1, 0), (3, 0), (2, 4)):   # cmpl $imm8 / movl / movb forms
                disp = struct.unpack('<i', elf_read(d, va + dpos, 4))[0]
                hit |= va + dpos + 4 + imm + disp == word
            self.assertTrue(hit, hex(va))

    def test_verify_tool_reports_no_mismatch(self):
        tool = REPO / 'tools' / 'v06_port.py'
        if not tool.exists() or not ELF.exists():
            self.skipTest('v0.6 menu-ELF or tools/v06_port.py not checked out')
        out = subprocess.run(['python3', str(tool), '--verify', str(SRC / 'bullets_paint.c'), '--elf', str(ELF)],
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
                                str(SRC / 'bullets_paint.c'), '-o', t + '/bp.o'], capture_output=True, text=True)
            self.assertEqual(p.returncode, 0, p.stderr)


if __name__ == '__main__':
    unittest.main()
