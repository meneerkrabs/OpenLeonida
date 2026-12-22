"""fun_extra2.c: seven formerly blocked rows (No gravity, Black hole x3, Pinball, Blood & gore, Fly UFO teardown).

Host run over a stub game (sparse memory + recorded calls), plus pins against leonida06-menu.elf when present.
Handler = v0.6 dispatcher constant + 0x400000; tools/v06_port.py --verify must report 0 mismatches."""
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
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
BIAS = 0x400000

# (define, .text site of the movl $imm,%edi, v0.6 constant, slots)
NATIVES = [
    ('FX2_N_WAKE', 0x6c598, 0x6c8f5f0, 2), ('FX2_N_VELOCITY', 0x6c5de, 0x6b61490, 4),
    ('FX2_N_BH_EFFECT', 0x6b195, 0x6b55d00, 8), ('FX2_N_IN_VEHICLE', 0x6e821, 0x6aeeb50, 3),
    ('FX2_N_PED_FLAG', 0x3962b, 0x6c374d0, 2), ('FX2_N_COORDS', 0x6af5c, 0x6b5d2e0, 3),
    ('FX2_N_CAMERA', 0x67dac, 0x6b1b410, 0), ('FX2_N_DECAL_A', 0x34b87, 0x6c43c40, 2),
    ('FX2_N_DECAL_B', 0x34bbc, 0x6c55e90, 4), ('FX2_N_BLOOD_BONE', 0x350c8, 0x6c3d8f0, 3),
    ('FX2_N_BLOOD_SET', 0x6cb7f, 0x6c3ee80, 4), ('FX2_N_BLOOD_WIPE', 0x35057, 0x6b4f920, 2),
    ('FX2_N_UFO_DETACH', 0x6486e, 0x6b5b310, 4),
]
# plain functions: (define, site of the `movl $imm,%eax`, value)
PLAIN = [('FX2_F_PED_PHYS', 0x6c63a, 0x4113b0), ('FX2_F_VEH_PHYS', 0x6c691, 0x574910),
         ('FX2_F_VEH_OK', 0x65d08, 0x422430), ('FX2_F_PED_OK_A', 0x5c065, 0x4226d0),
         ('FX2_F_PED_OK_B', 0x5c09c, 0x897140), ('FX2_F_OBJ_HANDLE', 0x5c0e2, 0xc962f0),
         ('FX2_F_PED_CLASS', 0x69ae6, 0x8d3e50), ('FX2_F_DELETE_OBJECT', 0x5e882, 0x20748c0),
         ('FX2_F_DELETE_VEHICLE', 0x639c3, 0x2cca6b0)]
FLOATS = {0xd3810: 20.0, 0xd3a60: 4900.0, 0xd39c0: 3.0, 0xd36e4: 1.5, 0xd3608: 64.0, 0xd3858: 0.01,
          0xd3700: 6.0, 0xd37a4: 33.0, 0xd3790: 0.5, 0xd39dc: 80.0, 0xd3a80: 12.0, 0xd37bc: 2.0,
          0xd3650: 1.0, 0xd3808: 0.2, 0xd36f4: 25.0, 0xd3654: 10.0, 0xd3688: 2025.0, 0xd3708: 0.8}


def rd(data, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return data[off + va - v:off + va - v + n]


def dis(va, n=8):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(va)}',
                           f'--stop-address={hex(va + n)}', str(ELF)], capture_output=True, text=True).stdout


STUB = r"""
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
#include "fun_menu.h"
#include "weapon_menu.h"
WeaponMenuState g_weapon;
#include <math.h>
#include "fun_extra2.h"
#include "loose_rows.h"
typedef struct { uintptr_t h; int slots; uint64_t a[14]; } Call;
Call calls[256]; int ncalls;
typedef struct { uintptr_t fn; uint64_t a[6]; int n; } Plain;
Plain plain[256]; int nplain;
static uint64_t mem_a[8192]; static uint32_t mem_v[8192]; static int mem_n;
static uint32_t* slot(uint64_t a) { for (int i = 0; i < mem_n; i++) if (mem_a[i] == a) return &mem_v[i]; mem_a[mem_n] = a; mem_v[mem_n] = 0; return &mem_v[mem_n++]; }
void W32(uint64_t a, uint32_t v) { *slot(a) = v; }
void W64(uint64_t a, uint64_t v) { W32(a, (uint32_t)v); W32(a + 4, (uint32_t)(v >> 32)); }
void WF(uint64_t a, float f) { uint32_t u; memcpy(&u, &f, 4); W32(a, u); }
uint32_t fx_read32(uintptr_t a) { return *slot(a); }
uint64_t fx_read64(uintptr_t a) { return (uint64_t)*slot(a) | (uint64_t)*slot(a + 4) << 32; }
void fx_write32(uintptr_t a, uint32_t v) { W32(a, v); }
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; }
void fx_write8(uintptr_t a, uint8_t v) { (void)a; (void)v; }
uint64_t nat_ret[4]; /* result of the next fx_native, by handler */
uintptr_t ret_h; uint64_t ret_v[4];
void fx_native(uintptr_t h, const uint64_t* a, int s, uint64_t o[4]) { Call* c = &calls[ncalls++]; c->h = h; c->slots = s; for (int i = 0; i < s; i++) c->a[i] = a[i]; if (o) { memset(o, 0, 32); if (h == ret_h) memcpy(o, ret_v, 32); } }
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n) { Plain* p = &plain[nplain++]; p->fn = f; p->n = n; for (int i = 0; i < n && i < 6; i++) p->a[i] = a[i];
	if (f == 0x4113b0 || f == 0x574910) return a[0] == 7 ? 0x300000 : 0x400000; if (f == 0x4226d0 || f == 0x897140 || f == 0x422430) return 1; return 0; }
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { uint32_t a, b; memcpy(&a, &x, 4); memcpy(&b, &y, 4); return (uint64_t)b << 32 | a; }
FxVec3 fx_vec3(const uint64_t o[4]) { FxVec3 v; float f[4]; memcpy(f, o, 16); v.x = f[0]; v.y = f[1]; v.z = f[2]; return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
uintptr_t ent_for[8][3]; int nent;
uintptr_t fx_entity_from_handle(const uint64_t* h) { for (int i = 0; i < nent; i++) if (ent_for[i][0] == h[0]) return ent_for[i][1]; return 0; }
int ray_hit; float ray_pos[3]; float ray_args[6]; uint32_t ray_flags;
int fx_ray(float ax, float ay, float az, float bx, float by, float bz, const uint64_t* ig, uint32_t fl, float* hp) {
	ray_args[0] = ax; ray_args[1] = ay; ray_args[2] = az; ray_args[3] = bx; ray_args[4] = by; ray_args[5] = bz; ray_flags = fl;
	if (ray_hit && hp) memcpy(hp, ray_pos, 12); return ray_hit; }
void bind(uint64_t h, uintptr_t o) { ent_for[nent][0] = h; ent_for[nent][1] = o; nent++; }
void mkobj(uint64_t o, int type, int id, float x, float y, float z) { W32(o + 0x30, type); W32(o + 0x9c, id); WF(o + 0x70, x); WF(o + 0x74, y); WF(o + 0x78, z); W32(o + 0x7c, 0); W32(o + 0x38, 0); }
static uint32_t f32(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
int32_t g_funBlackHole, g_funBlackHoleAim, g_funBlackHoleStrength, g_funNoGravity, g_funNearbyRadius = 30;
static int missing, scan_count, nearby_ped;
int fx_player(FxEntity* e) { *e = (FxEntity){{71,72}}; return !missing; }
int fx_coords(FxEntity e, FxVec3* p) { *p = (FxVec3){0,0,0}; return e.slot[0] == 71; }
int fx_nearby_peds(float r, FxEntity* dst, int max) {
    assert(max > 0 && r > 0);
    dst[0] = (FxEntity){{71,72}}; /* local must be excluded */
    ++scan_count;
    if (!nearby_ped) return 1;
    assert(max >= 2);
    dst[1] = (FxEntity){{77,78}};
    return 2;
}
int fx_nearby_vehicles(float r, FxEntity* dst, int max) {
    assert(max >= 3 && r > 0);
    dst[0] = (FxEntity){{73,74}}; /* player's vehicle */
    dst[1] = dst[2] = (FxEntity){{75,76}};
    return 3;
}
static void hole(void) {
    nent = mem_n = ncalls = nplain = 0;
    fx2_hole_tick();
    assert(!ncalls && !scan_count);
    bind(71, 0x100000); bind(73, 0x200000); bind(75, 0x300000);
    mkobj(0x100000, 3, 1, 0, 0, 0);
    mkobj(0x200000, 2, 2, 0, 0, 0);
    mkobj(0x300000, 2, 3, 0, 0, 10);
    W64(0x200038, 0x500000); W64(0x300038, 0x500000);
    WF(FX2_G_CAM_DIR, 1);
    ret_h = FX2_N_IN_VEHICLE; ret_v[0] = 73; ret_v[1] = 74;
    g_funBlackHole = 1; g_funBlackHoleStrength = 1;
    fx2_hole_tick();
    assert(ncalls == 3 && calls[0].h == FX2_N_IN_VEHICLE && calls[1].h == FX2_N_WAKE);
    assert(calls[2].h == FX2_N_VELOCITY && calls[2].a[0] == 75 && calls[2].a[1] == 76);
    assert(fx_vec3(calls[2].a + 2).x > 5.9f && fx_vec3(calls[2].a + 2).x < 6);
    ncalls = 0; g_funBlackHoleStrength = 10; g_funBlackHoleAim = 1; ray_hit = 0;
    fx2_hole_tick();
    assert(ncalls == 4 && ray_flags == 31 && ray_args[3] == 80);
    assert(calls[3].h == FX2_N_VELOCITY && fx_vec3(calls[3].a + 2).x > 32);
    ncalls = 0; missing = 1;
    fx2_hole_tick();
    assert(!ncalls);
    missing = 0; g_funBlackHole = 0;
    fx2_hole_tick();
    assert(!ncalls);
    g_funBlackHole = 1; g_funBlackHoleAim = 0;
    WF(FX2_G_CAM_DIR, -1);
    fx2_hole_tick();
    assert(ncalls == 3 && fx_vec3(calls[2].a + 2).x < -32);
    ncalls = 0; nent = 2; /* disappeared car */
    fx2_hole_tick();
    assert(ncalls == 1);
    ncalls = 0; nent = 3;
    g_weapon.blackHole = 1; g_weapon.blackHoleStrength = 1;
    fx2_hole_tick(); /* Fun still owns the field: one pull, not two. */
    assert(ncalls == 3 && fx_vec3(calls[2].a + 2).x < -32);
    g_funBlackHole = 0; ncalls = 0; WF(FX2_G_CAM_DIR, 1);
    fx2_hole_tick(); /* handoff starts a new field using the weapon slider */
    assert(ncalls == 3 && fx_vec3(calls[2].a + 2).x > 5.9f && fx_vec3(calls[2].a + 2).x < 6);
    g_weapon.blackHoleStrength = 10; ncalls = 0;
    fx2_hole_tick();
    assert(ncalls == 3 && fx_vec3(calls[2].a + 2).x > 32);
    g_weapon.blackHole = 0; ncalls = 0;
    fx2_hole_tick();
    assert(!ncalls);
    puts("hole OK");
    W64(0x200038, 0x600000);
    WF(0x400438, 9.5f);
    W32(0x500018, 2);
    fx2_nearby_gravity();
    assert(!ncalls && fx_read32(0x500018) == 2);
    g_funNoGravity = 1;
    fx2_nearby_gravity();
    assert(fx_read32(0x500018) == 0x42 && !fx_read32(0x400438));
    assert(!fx_read32(0x600018)); /* own car */
    fx2_nearby_gravity(); /* do not save forced state */
    WF(0x300078, 60.f); /* outside radius */
    fx2_nearby_gravity();
    assert(fx_read32(0x500018) == 2 && fx_read32(0x400438) == f32(9.5f));
    WF(0x300078, 10.f);
    fx2_nearby_gravity();
    assert(fx_read32(0x500018) == 0x42);
    WF(0x400438, 7.f); /* another writer owns scalar */
    g_funNoGravity = 0;
    fx2_nearby_gravity();
    assert(fx_read32(0x500018) == 2 && fx_read32(0x400438) == f32(7.f));
    nearby_ped = 1;
    bind(77, 0x700000);
    mkobj(0x700000, 3, 7, 0, 0, 5);
    W32(0x300228, 4);
    g_funNoGravity = 1;
    fx2_nearby_gravity();
    assert(fx_read32(0x300228) == 0x10000004);
    /* Restore owned fields independently. A later flags update must
       neither block the scalar restore nor lose unrelated bits. */
    W32(0x500018, 6);
    missing = 1;
    fx2_nearby_gravity();
    assert(fx_read32(0x300228) == 4 && fx_read32(0x500018) == 6);
    assert(fx_read32(0x400438) == f32(7.f));
    missing = 0;
    W32(0x300228, 0x10000004); /* pre-existing bit, never ours */
    W32(0x500018, 2);
    fx2_nearby_gravity();
    W32(0x30009c, 99); /* reused handle */
    g_funNoGravity = 0;
    fx2_nearby_gravity();
    assert(fx_read32(0x500018) == 0x42 && !fx_read32(0x400438));
    assert(fx_read32(0x300228) == 0x10000004);
    puts("nearby gravity OK");
}
int main(void) {
	/* ---- bh step table */
	printf("step %g %g %g %g %g %g\n", fx2_bh_step(-3), fx2_bh_step(0), fx2_bh_step(1), fx2_bh_step(5), fx2_bh_step(10), fx2_bh_step(11));
	/* ---- bh init + aim */
	Fx2Hole h; memset(&h, 0, sizeof h);
	float pl[3] = {100, 200, 30}, cd[3] = {0.6f, 0.8f, 0.f};
	fx2_bh_init(&h, pl, cd);
	printf("init %d %.3f %.3f %.3f\n", h.active, h.target[0], h.target[1], h.target[2]);
	float tg[3] = {0, 0, 0}, cp[3] = {10, 10, 10}, dr[3] = {1, 0, 0}, hp[3] = {50, 10, 10};
	fx2_bh_aim_target(tg, cp, dr, 1.0f, 1, hp); printf("aim_hit %g %g %g\n", tg[0], tg[1], tg[2]);
	tg[0] = tg[1] = tg[2] = 0; fx2_bh_aim_target(tg, cp, dr, 0.2f, 0, hp); printf("aim_miss %g %g %g\n", tg[0], tg[1], tg[2]);
	tg[0] = tg[1] = tg[2] = 0; hp[0] = 12; fx2_bh_aim_target(tg, cp, dr, 1.0f, 1, hp); printf("aim_near %g %g %g\n", tg[0], tg[1], tg[2]);
	/* ---- bh aim with the ray: camera native returns pos, direction in memory */
	ret_h = 0x6f1b410; { float f[4] = {10, 10, 10, 0}; memcpy(ret_v, f, 16); }
	WF(0xdc26980, 1); WF(0xdc26984, 0); WF(0xdc26988, 0); ray_hit = 0;
	uint64_t player[2] = {0x11, 0x22}; h.target[0] = h.target[1] = h.target[2] = 0;
	int hit = fx2_bh_aim(&h, player, 0.2f);
	printf("rayaim %d %g %g %g | %g %g %g -> %g %g %g flags %u\n", hit, h.target[0], h.target[1], h.target[2], ray_args[0], ray_args[1], ray_args[2], ray_args[3], ray_args[4], ray_args[5], ray_flags);
	ret_h = 0;
	/* ---- bh force lanes */
	ncalls = 0; h.target[0] = 10; h.target[1] = 0; h.target[2] = 0;
	uint64_t hd[2] = {0xaa, 0xbb}; float ps[3] = {0, 0, 0};
	Fx2Vec3 v = fx2_bh_force(&h, 6.0f, hd, ps, 1);
	printf("force %.4f %.4f %.4f calls %d\n", v.x, v.y, v.z, ncalls);
	for (int i = 0; i < ncalls; i++) { printf("call %lx %d", (unsigned long)calls[i].h, calls[i].slots); for (int k = 0; k < calls[i].slots; k++) printf(" %lx", (unsigned long)calls[i].a[k]); printf("\n"); }
	ncalls = 0; ps[0] = 9; v = fx2_bh_force(&h, 6.0f, hd, ps, 0);
	printf("near %.4f %.4f %.4f calls %d\n", v.x, v.y, v.z, ncalls);
	/* ---- no gravity: ped (id 7), vehicle (id 9) */
	static Fx2Grav g; memset(&g, 0, sizeof g);
	mkobj(0x1000, 3, 7, 0, 0, 0); mkobj(0x2000, 2, 9, 0, 0, 0); W64(0x2038, 0x600000); W32(0x600018, 0);
	W32(0x400438, f32(2.5f)); W32(0x300215, 0);
	float ctr[3] = {0, 0, 0};
	printf("in_range %d %d\n", fx2_grav_in_range(5, 0x1000, ctr), fx2_grav_in_range(0.1f, 0x1000, ctr));
	mkobj(0x1000, 3, 7, 3, 4, 0); printf("in_range5 %d %d\n", fx2_grav_in_range(5, 0x1000, ctr), fx2_grav_in_range(4.9f, 0x1000, ctr));
	ncalls = nplain = 0;
	int a1 = fx2_grav_add(&g, 0x1000), a2 = fx2_grav_add(&g, 0x2000), a3 = fx2_grav_add(&g, 0x1000);
	printf("add %d %d %d count %d ped228 %x veh18 %x veh438 %x saved %g\n", a1, a2, a3, g.count, fx_read32(0x300228), fx_read32(0x600018), fx_read32(0x400438), g.e[1].saved);
	fx2_grav_remove(&g, 0);
	printf("rm count %d ped228 %x veh18 %x id %d\n", g.count, fx_read32(0x300228), fx_read32(0x600018), g.e[0].id);
	fx2_grav_tick(&g, 0, 0, 30, ctr, 0);
	printf("off count %d veh18 %x veh438 %g\n", g.count, fx_read32(0x600018), *(float*)&(uint32_t){fx_read32(0x400438)});
	/* identity mismatch: object reused by another id -> nothing restored */
	fx2_grav_add(&g, 0x2000); W32(0x2000 + 0x9c, 99); W32(0x600018, 0x40); fx2_grav_remove(&g, 0);
	printf("stale veh18 %x count %d\n", fx_read32(0x600018), g.count);
	/* ---- blood */
	static Fx2Blood b; memset(&b, 0, sizeof b);
	for (int i = 0; i < 3; i++) printf("bone%d %x\n", i, fx2_blood_bones[i]);
	b.roster[2].obj = 0x5000; b.roster[2].id = 5; b.roster[2].handle[0] = 0x77; b.roster[2].bones = 5; mkobj(0x5000, 3, 5, 0, 0, 0); bind(0x77, 0x5000);
	ncalls = 0; fx2_decal_set(&b, 2, 0);
	for (int i = 0; i < ncalls; i++) printf("bset %lx %d %lx %lx %lx\n", (unsigned long)calls[i].h, calls[i].slots, (unsigned long)calls[i].a[0], (unsigned long)calls[i].a[2], (unsigned long)calls[i].a[3]);
	ncalls = 0; fx2_decal_set(&b, 2, 1); printf("bclear %lx %lx %lx\n", (unsigned long)calls[0].a[3], (unsigned long)calls[1].a[3], (unsigned long)calls[2].a[3]);
	printf("valid %d\n", fx2_decal_valid(&b, 2)); W32(0x5000 + 0x9c, 6); printf("valid_stale %d\n", fx2_decal_valid(&b, 2)); W32(0x5000 + 0x9c, 5);
	float pc[2] = {0, 0}; ncalls = 0; int owned = fx2_blood_expire(&b, pc);
	printf("expire near owned %d calls %d %lx %lx\n", owned, ncalls, ncalls ? (unsigned long)calls[0].h : 0, ncalls > 1 ? (unsigned long)calls[1].h : 0);
	WF(0x5070, 60); ncalls = 0; for (int i = 0; i < 32; i++) fx2_blood_expire(&b, pc);
	printf("expire far owned %d obj %lx\n", fx2_blood_expire(&b, pc), (unsigned long)b.roster[2].obj);
	b.roster[2].obj = 0x5000; W32(0x5000 + 0x9c, 5); WF(0x5070, 1); ncalls = 0; fx2_blood_release_all(&b);
	printf("release calls %d obj %lx\n", ncalls, (unsigned long)b.roster[2].obj);
	/* ---- pinball */
	static LrSwap sw; memset(&sw, 0, sizeof sw); uint64_t pH[2] = {0x31, 0x32}, tH[2] = {0x77, 0x0};
	ret_h = 0x6f5d2e0; { float f[4] = {1, 2, 3, 0}; memcpy(ret_v, f, 16); }
	ncalls = 0; int r = fx2_pinball_hit(&sw, pH, tH, 0, 0, 100);
	r = fx2_pinball_hit(&sw, pH, (uint64_t[2]){0x99, 0}, 0, 0, 100); (void)r;
	memset(&sw, 0, sizeof sw); mkobj(0x10000, 3, 1, 0, 0, 0); W64(0xe0dbcb0, 0x10000); ncalls = 0; r = fx2_pinball_hit(&sw, pH, tH, 0, 0, 100);
	printf("pinball %d active %d until %u pin_flag %d calls %d\n", r, sw.active, sw.until, sw.pin_flag, ncalls);
	ncalls = 0; r = fx2_pinball_hit(&sw, pH, (uint64_t[2]){0x99, 0}, 0, 0, 100); printf("pinball_unbound %d calls %d\n", r, ncalls);
	/* ---- ufo teardown */
	static Fx2Ufo u; memset(&u, 0, sizeof u);
	u.vehicle[0] = 0xa1; u.prop[0] = 0xb1; u.prop[1] = 9; u.state = 4; u.active = 1; u.latch = 1; u.table[3][0] = 0xb1; u.table[3][1] = 9;
	mkobj(0x7000, 2, 1, 0, 0, 0); mkobj(0x8000, 4, 2, 0, 0, 0); W64(0x7000, 0x9000); W64(0x9000 + 0x1e8, 0x123400);
	bind(0xa1, 0x7000); bind(0xb1, 0x8000);
	ncalls = nplain = 0; ret_h = 0x6eeeb50; memset(ret_v, 0, 32);
	uint64_t pl2[2] = {0x31, 0x32}; fx2_ufo_teardown(&u, pl2);
	printf("ufo calls %d first %lx a %lx %lx %lx %lx\n", ncalls, (unsigned long)calls[0].h, (unsigned long)calls[0].a[0], (unsigned long)calls[0].a[1], (unsigned long)calls[0].a[2], (unsigned long)calls[0].a[3]);
	printf("ufo cleared state %d active %d veh %lx prop %lx table %lx\n", u.state, u.active, (unsigned long)u.vehicle[0], (unsigned long)u.prop[0], (unsigned long)u.table[3][0]);
	for (int i = 0; i < nplain; i++) printf("plain %lx %d\n", (unsigned long)plain[i].fn, plain[i].n);
	for (int i = 0; i < FX2_ROWS; i++) printf("blocker %d %zu\n", i, fx2_row_blocker(i) ? strlen(fx2_row_blocker(i)) : 999);
	hole();
	return 0;
}
"""


class FunExtra2(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        t = pathlib.Path(cls.tmp.name)
        (t / 'm.c').write_text(STUB)
        w = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC), '-c',
                            str(SRC / 'fun_extra2.c'), '-o', str(t / 'fe2.o')], capture_output=True, text=True)
        assert w.returncode == 0, w.stderr
        b = subprocess.run(['cc', '-std=gnu17', '-w', '-I', str(SRC), str(t / 'm.c'), str(t / 'fe2.o'),
                            str(SRC / 'loose_rows.c'), str(SRC / 'weapon_inventory2.c'), '-Wl,-undefined,dynamic_lookup', '-lm', '-o', str(t / 'm')],
                           capture_output=True, text=True)
        assert b.returncode == 0, b.stderr
        r = subprocess.run([t / 'm'], capture_output=True, text=True)
        cls.rc, cls.out = r.returncode, r.stdout + r.stderr

    def line(self, prefix):
        return next(l for l in self.out.splitlines() if l.startswith(prefix))

    def test_host_run(self):
        self.assertEqual(self.rc, 0, self.out)

    def test_bh_step_and_init(self):
        self.assertEqual(self.line('step'), 'step 6 6 6 18 33 33')
        # strength 1 -> 1*3+3 = 6, 5 -> 18, 10 -> 33 (11+ = 33 via the clamp, <=0 = 6)
        self.assertEqual(self.line('init'), 'init 1 114.851 219.802 40.000')  # 100 + 0.6/1.01*25, 200 + 0.8/1.01*25, 30 + 10

    def test_bh_aim_smoothing(self):
        # hit at 40 m: target += t * (z 2 + dist*dir + cam - target); t = 1 -> exact
        self.assertEqual(self.line('aim_hit'), 'aim_hit 50 10 12')
        # miss: dist 80 -> 0.2 * (80+10) = 18, y 2, z 0.2*(2+10)=2.4
        self.assertEqual(self.line('aim_miss'), 'aim_miss 18 2 2.4')
        # dist 2 clamps to 12
        self.assertEqual(self.line('aim_near'), 'aim_near 22 10 12')

    def test_bh_ray(self):
        self.assertEqual(self.line('rayaim'), 'rayaim 0 18 2 2.4 | 10.5 10 10 -> 90 10 10 flags 31')

    def test_bh_menu_cache_and_cleanup(self):
        self.assertEqual(self.rc, 0, self.out)
        self.assertIn("hole OK", self.out)

    def test_nearby_gravity(self):
        self.assertIn("nearby gravity OK", self.out)
        self.assertEqual(self.rc, 0, self.out)

    def test_bh_force(self):
        self.assertIn('force 5.9940 0.0000 1.0000 calls 2', self.out)  # d = 10.01, k = 6/10.01, x = 10k, z lift 1.0
        self.assertIn('call 6f61490 4 aa bb 40bfcee5 3f800000', self.out)  # xy lanes, z = 1.0f
        self.assertIn('call 708f5f0 2 aa bb', self.out)
        self.assertIn('call 6f61490 4 aa bb', self.out)
        self.assertIn('near 1.5000 0.0000 0.0000 calls 1', self.out)  # < 3 m: k = 1.5, no lift, no wake when wake = 0

    def test_gravity(self):
        self.assertIn('in_range 1 1', self.out)  # centre on the ped: distance 0
        self.assertIn('in_range5 1 0', self.out)
        self.assertIn('add 1 1 0 count 2 ped228 10000000 veh18 40 veh438 0 saved 2.5', self.out)
        self.assertIn('rm count 1 ped228 0 veh18 40 id 9', self.out)
        self.assertIn('off count 0 veh18 0 veh438 2.5', self.out)
        self.assertIn('stale veh18 40 count 0', self.out)

    def test_blood(self):
        self.assertIn('bone0 27', self.out)
        self.assertIn('bone2 f6', self.out)
        self.assertIn('bset 703ee80 4 77 27 1', self.out)
        self.assertIn('bclear 1 1 1', self.out)
        self.assertIn('valid 1', self.out)
        self.assertIn('valid_stale 0', self.out)
        self.assertIn('expire near owned 1 calls 2 7043c40 7055e90', self.out)
        self.assertIn('expire far owned 0 obj 0', self.out)
        self.assertIn('release calls 3 obj 0', self.out)

    def test_pinball(self):
        # bound hit entity: swap begins (until = 100 + 0x2d), position + 2 proof reads + proof set, can-be-damaged, pin flag + explosion = 7 natives
        self.assertIn('pinball 1 active 1 until 145 pin_flag 1 calls 7', self.out)
        self.assertIn('pinball_unbound 0 calls 1', self.out)  # position native asked, no entity -> refused

    def test_ufo_teardown(self):
        self.assertIn('ufo cleared state 0 active 0 veh 0 prop 0 table 0', self.out)
        self.assertIn('ufo calls', self.out)
        self.assertEqual(self.line('ufo calls').split()[4], '6f5b310')  # detach first, {prop, 1, 1}
        self.assertTrue(self.line('ufo calls').endswith('b1 9 1 1'))

    def test_blockers(self):
        rows = {int(l.split()[1]): int(l.split()[2]) for l in self.out.splitlines() if l.startswith('blocker')}
        self.assertEqual(len(rows), 7)
        self.assertGreater(rows[6], 100)   # Fly UFO stays inert with a precise blocker
        for k in (2, 3, 5):
            self.assertEqual(rows[k], 0)

    def test_defines_match_source_text(self):
        src = (SRC / 'fun_extra2.h').read_text()
        for name, site, const, slots in NATIVES:
            m = re.search(r'#define %s 0x([0-9a-f]+)u\s*/\* v0\.6 0x([0-9a-f]+), (\d+) slots' % name, src)
            self.assertTrue(m, name)
            self.assertEqual(int(m.group(1), 16), const + BIAS, name)
            self.assertEqual(int(m.group(2), 16), site, name)
            self.assertEqual(int(m.group(3)), slots, name)

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_natives_in_elf(self):
        for name, site, const, slots in NATIVES:
            self.assertIn('$0x%x, %%edi' % const, dis(site), name)
        for name, site, val in PLAIN:
            self.assertIn('$0x%x, %%eax' % val, dis(site), name)
            self.assertRegex(str((SRC / 'fun_extra2.h').read_text()), r'#define %s 0x%xu' % (name, val))

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_constants_in_elf(self):
        data = ELF.read_bytes()
        for va, val in FLOATS.items():
            self.assertAlmostEqual(struct.unpack('<f', rd(data, va, 4))[0], val, places=5, msg=hex(va))
        self.assertEqual(list(rd(data, 0xfbcf4, 3)), [0x27, 0xf5, 0xf6])
        self.assertEqual(struct.unpack('<2f', rd(data, 0xd47d8, 8)), (2.0, struct.unpack('<f', rd(data, 0xd3858, 4))[0]))
        self.assertEqual(struct.unpack('<2f', rd(data, 0xd4d98, 8)), (1600.0, 900.0))
        self.assertEqual(struct.unpack('<i', rd(data, 0x119404, 4))[0], 5)  # strength default
        self.assertEqual(struct.unpack('<i', rd(data, 0x1186ac, 4))[0], 40)  # gravity radius default

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_ufo_teardown_sites(self):
        # FUN_00164827 (0x64827): detach 0x6486e, forget 0x64b04, delete prop 0x64b40, clears word 0x1465d4
        d = dis(0x64827, 0xfe)
        self.assertIn('0x6b5b310', d)
        self.assertIn('0x64b04', d)
        self.assertIn('0x64b40', d)
        self.assertIn('0x1465d4', d)

    def test_verifier_clean(self):
        if not ELF.exists():
            self.skipTest('v0.6 ELF not present')
        r = subprocess.run(['python3', str(REPO / 'tools/v06_port.py'), '--elf', str(ELF), '--verify',
                            str(SRC / 'fun_extra2.h')], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('"mismatches": []', r.stdout)

    def test_freestanding_compile(self):
        t = pathlib.Path(self.tmp.name)
        r = subprocess.run(['/opt/homebrew/opt/llvm@23/bin/clang', '-I' + str(SRC), '-target', 'x86_64-pc-freebsd12-elf',
                            '-ffreestanding', '-fno-builtin', '-nostdlib', '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma',
                            '-mbmi', '-mbmi2', '-Wall', '-Wextra', '-Werror', '-DOL_TICK_RPC', '-DOL_VO_RELAY', '-c',
                            str(SRC / 'fun_extra2.c'), '-o', str(t / 'x.o')], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)


if __name__ == '__main__':
    unittest.main()
