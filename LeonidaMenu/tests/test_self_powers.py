"""Self > Abilities > "Powers": Ghost rider and "Hulk: god, jump, punch" (self_powers.c, host only).

v0.6 source: leonida06-menu.elf FUN_00199239 (.text 0x99239..0x99b79) with its helpers FUN_0019b7db
(.text 0x9b7db, start a particle effect on an entity bone), FUN_0019de55 (.text 0x9de55, keyed handle
group), FUN_0019df37 (.text 0x9df37, the engine fire flag with a saved bit) and FUN_0019b9ca (.text 0x9b9ca,
loop colour tint). Choice words from the v0.6 row table: 0x182c54 Ghost rider (p80 row 9), 0x182c40 Hulk
(p80 row 11), 0x182c5c Looped body FX, 0x11a04c FX scale, 0x184274 Loop colour. The five words Hulk owns
hang in the pointer table at vaddr 0xbe3b0. Handler addresses are the runtime values (v0.6 image
offset + 0x400000).
"""
import ctypes as C
import importlib.util
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
sys.path.insert(0, str(HERE))
import v06_evidence as ev  # noqa: E402

# runtime addresses (v0.6 image offset + 0x400000)
BONE_INDEX = 0x6f69dd0    # tsv _0x3893EDB145357016, (Entity, bone hash) -> int, 3 slots, v0.6 0x9b882
ASSET_READY = 0x70d25f0   # tsv _0x6EC70A299A448D0D, 2 slots, v0.6 0x9b99a
ASSET_SELECT = 0x6f4f880  # tsv _0x3DCB22ED5EF24F80, 2 slots, v0.6 0x9b9b1
ASSET_REQUEST = 0x70d2140 # tsv _0x43F2B1700D4DCAC4, 2 slots, v0.6 .text 0x9b9ac (mov imm, %eax)
LOOPED = 0x6f50510        # tsv _0x4F8D9BFB6F7973B3, 14 slots, v0.6 0x9b8ce
REMOVE = 0x6f4e940        # tsv _0x863676D6BA6A670A, 2 slots, v0.6 0x9b977
EXISTS = 0x6f4eaa0        # tsv _0x9E1770D5622A500A, 2 slots, v0.6 0x9deb1
TINT = 0x6f4f140          # tsv _0x9E39EF33DC678603, 5 slots, v0.6 0x9bacb
FIRE_GET = 0x6f5df30      # tsv _0x05EF7715930F2528, 2 slots, byte result, v0.6 0x9dfbd / 0x9dfed
FIRE_SET = 0x6f5ea90      # tsv _0x9076F4470511F663, 4 slots {ped, value, 0}, v0.6 0x9e03f
CONTEXT_FN = 0x2cd14d0    # direct call, v0.6 .text 0x9b836 / 0x9deda / 0x995ec (mov imm, %eax)
RESOLVE_FN = 0xaccc70     # GAME_ENTITY_FROM_HANDLE, direct tail call, v0.6 .text 0x5baf5

# v0.6 constants
CORE = 0xb7b61ed2         # ptfx asset "core", .text 0x993c4 (mov imm, %edx)
FIRE_FX = 0x64c8155a      # loop hash 1 "Fire", .text 0x993bf (mov imm, %esi); table .rodata 0x101fdc
PED_BONES = (0x34c53e77, 0xb35aba83, 0xa49bbd43)   # .rodata 0xfbd20, three of the five entries
SCALE_UNIT = 0.1          # .rodata 0xd39a0
FIRE_BIT = 0x2            # .text 0x9e002 orl, 0x9e005 andl; restore mask 0xfd at 0x9dfd4
COLOURS = ((255, 25, 25), (25, 255, 50), (25, 80, 255), (180, 25, 255), (255, 190, 25))  # .rodata 0x10224c


def f32(u):
    return struct.unpack('<f', struct.pack('<I', u & 0xFFFFFFFF))[0]


def u32(f):
    return struct.unpack('<I', struct.pack('<f', f))[0]


STUB = r"""
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "fx.h"
#include "self_menu.h"
#include "particles_menu.h"
#include "weapon_menu.h"

int32_t g_selfGod, g_selfNoRagdoll, g_selfSuperJump, g_selfGhostRider, g_selfHulk;
int32_t gParticlesFxScale = 10, gParticlesLoopColour, gParticlesLoopedBodyFx;
WeaponMenuState g_weapon;

typedef struct { uint64_t fn, args[16]; int slots, kind; } SpCall; /* kind 0 = native, 1 = plain call */
SpCall sp_calls[256];
int sp_count;
uint64_t sp_rule_fn[16];
int sp_rule_kind[16];
uint64_t sp_rule_out[16][4];
int sp_rules;
uint64_t sp_seq_fn[4], sp_seq_base[4], sp_seq_step[4];
int sp_seq_n[4], sp_seqs;
int sp_context = 1;
uint64_t sp_dead[8];
int sp_dead_n;
FxEntity sp_player = {{11, 22}};
int sp_no_ped;

static void record(uint64_t fn, const uint64_t* args, int slots, int kind)
{
    if (sp_count < 256) {
        SpCall* c = &sp_calls[sp_count++];
        c->fn = fn; c->slots = slots; c->kind = kind;
        memset(c->args, 0, sizeof c->args);
        for (int i = 0; i < slots && i < 16; ++i) c->args[i] = args ? args[i] : 0;
    }
}

static int answer(uint64_t fn, int kind, uint64_t out[4])
{
    for (int r = sp_rules - 1; r >= 0; --r) /* the latest rule for a handler wins */
        if (sp_rule_fn[r] == fn && sp_rule_kind[r] == kind) { memcpy(out, sp_rule_out[r], 32); return 1; }
    return 0;
}

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    record(handler, args, slots, 0);
    if (!out) return;
    memset(out, 0, 32);
    if (answer(handler, 0, out)) return;
    for (int k = 0; k < sp_seqs; ++k)
        if (handler == sp_seq_fn[k]) {
            out[0] = sp_seq_base[k] + (uint64_t)sp_seq_n[k] * sp_seq_step[k];
            ++sp_seq_n[k];
            return;
        }
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
    uint64_t out[4];
    record(fn, args, n, 1);
    memset(out, 0, sizeof out);
    if (fn == 0x2cd14d0u) {
        assert(!args && n == 0);
        return (uint64_t)(unsigned)sp_context;
    }
    assert(fn == 0xaccc70u && args && n == 1);
    const uint64_t* ent = (const uint64_t*)(uintptr_t)args[0];
    for (int i = 0; i < sp_dead_n; ++i)
        if (sp_dead[i] == ent[0]) return 0;
    return 0x20000;
}

uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { return fx_float(x) | (fx_float(y) << 32); }
FxVec3 fx_vec3(const uint64_t out[4]) { (void)out; FxVec3 v = {0, 0, 0}; return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* out) { *out = sp_player; return !sp_no_ped; }
int fx_coords(FxEntity e, FxVec3* out) { (void)e; out->x = out->y = out->z = 0; return 1; }
int fx_nearby_peds(float r, FxEntity* o, int m) { (void)r; (void)o; (void)m; return 0; }
int fx_nearby_vehicles(float r, FxEntity* o, int m) { (void)r; (void)o; (void)m; return 0; }
void fx_sound_ok(void) {}
void fx_sound_fail(void) {}

int32_t sp_melee(int which) { return which ? g_weapon.explosivePunch : g_weapon.superPunch; }
void sp_rewind(uint64_t fn) { for (int k = 0; k < sp_seqs; ++k) if (sp_seq_fn[k] == fn) sp_seq_n[k] = 0; }
uint32_t sp_div255(int channel) { return (uint32_t)fx_float((float)channel / 255.0f); }

void sp_stub_reset(void)
{
    sp_count = sp_rules = sp_seqs = 0;
    memset(sp_seq_n, 0, sizeof sp_seq_n);
    sp_context = 1;
    sp_dead_n = 0;
    sp_player.slot[0] = 11; sp_player.slot[1] = 22;
    sp_no_ped = 0;
    g_selfGod = g_selfNoRagdoll = g_selfSuperJump = g_selfGhostRider = g_selfHulk = 0;
    gParticlesFxScale = 10; gParticlesLoopColour = 0; gParticlesLoopedBodyFx = 0;
    memset(&g_weapon, 0, sizeof g_weapon);
}
"""

# the five toggles Hulk owns, in the order of the v0.6 pointer table at 0xbe3b0
def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'powers.so'
    p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', '-DSELF_POWERS_TEST',
                        str(SRC / 'self_powers.c'), str(stub), '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class Call(C.Structure):
    _fields_ = [('fn', C.c_uint64), ('args', C.c_uint64 * 16), ('slots', C.c_int), ('kind', C.c_int)]


class ParticleCall(C.Structure):
    """FxHostCall of tests/fx_host_stub.c, the record layout of the particles harness."""
    _fields_ = [('handler', C.c_uint64), ('slots', C.c_int), ('args', C.c_uint64 * 12)]


class Powers(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        cls.lib.self_powers_tick.restype = None
        cls.lib.self_powers_reset.restype = None
        cls.lib.self_powers_hulk_step.restype = C.c_uint32
        cls.lib.self_powers_hulk_step.argtypes = [C.POINTER(C.POINTER(C.c_int32)), C.POINTER(C.c_uint32),
                                                  C.POINTER(C.c_uint32), C.c_int32]
        cls.lib.self_powers_fire_owned.restype = C.c_int
        cls.lib.self_powers_flame_ids.restype = None
        cls.lib.self_powers_flame_ids.argtypes = [C.POINTER(C.c_uint32)]
        cls.lib.sp_stub_reset.restype = None
        cls.lib.sp_melee.restype = C.c_int32
        cls.lib.sp_melee.argtypes = [C.c_int]
        cls.lib.sp_rewind.restype = None
        cls.lib.sp_rewind.argtypes = [C.c_uint64]
        cls.lib.sp_div255.restype = C.c_uint32
        cls.lib.sp_div255.argtypes = [C.c_int]

    def setUp(self):
        self.lib.sp_stub_reset()
        self.lib.self_powers_reset()

    def set(self, name, value):
        C.c_int32.in_dll(self.lib, name).value = value

    def get(self, name):
        return C.c_int32.in_dll(self.lib, name).value

    def melee(self):
        """(superPunch, explosivePunch): the two Weapon > Fun guns > Melee toggles Hulk owns."""
        return (self.lib.sp_melee(0), self.lib.sp_melee(1))

    def calls(self):
        n = C.c_int.in_dll(self.lib, 'sp_count').value
        return [(c.fn, list(c.args)[:c.slots], c.slots, c.kind)
                for c in (Call * 256).in_dll(self.lib, 'sp_calls')[:n]]

    def flame_calls(self):
        """The recorded calls without the engine fire flag, which runs after the flames (0x996a6)."""
        return [c for c in self.calls() if c[0] not in (FIRE_GET, FIRE_SET, RESOLVE_FN)]

    def rule(self, fn, *out, kind=0):
        n = C.c_int.in_dll(self.lib, 'sp_rules')
        (C.c_uint64 * 16).in_dll(self.lib, 'sp_rule_fn')[n.value] = fn
        (C.c_int * 16).in_dll(self.lib, 'sp_rule_kind')[n.value] = kind
        rows = (C.c_uint64 * 4 * 16).in_dll(self.lib, 'sp_rule_out')
        rows[n.value][:] = [*out, *([0] * (4 - len(out)))]
        n.value += 1

    def seq(self, fn, base, step):
        """Every call of this handler answers base + n * step (n counts from zero)."""
        k = C.c_int.in_dll(self.lib, 'sp_seqs').value
        (C.c_uint64 * 4).in_dll(self.lib, 'sp_seq_fn')[k] = fn
        (C.c_uint64 * 4).in_dll(self.lib, 'sp_seq_base')[k] = base
        (C.c_uint64 * 4).in_dll(self.lib, 'sp_seq_step')[k] = step
        C.c_int.in_dll(self.lib, 'sp_seqs').value = k + 1

    def clear(self):
        C.c_int.in_dll(self.lib, 'sp_count').value = 0

    def rewind(self, fn):
        """Start the scripted answer sequence of this handler over from its base."""
        self.lib.sp_rewind(fn)

    def flame_ids(self):
        ids = (C.c_uint32 * 4)()
        self.lib.self_powers_flame_ids(ids)
        return list(ids)

    def start_plan(self, ids=101):
        """Scripted answers for a clean start: bone indices 5, 6, 7, asset loaded, looped effect handles."""
        self.seq(BONE_INDEX, 5, 1)
        self.seq(LOOPED, ids, 1)
        self.rule(ASSET_READY, 1)

    def starts(self, ped=(11, 22), first=0, ids=101, scale=1.0, bone0=5, bone_ids=PED_BONES):
        """The v0.6 FUN_0019b7db sequence per bone: the context gate, the bone index, the asset probe and
        select, the looped start (14 slots)."""
        out = []
        for i, bone in enumerate(bone_ids):
            out += [(CONTEXT_FN, [], 0, 1),
                    (BONE_INDEX, [ped[0], ped[1], bone], 3, 0), (ASSET_READY, [CORE, 0], 2, 0),
                    (ASSET_SELECT, [CORE, 0], 2, 0),
                    (LOOPED, [FIRE_FX, ped[0], ped[1], bone0 + i, 0, 0, 0, 0, u32(scale), 0, 0, 0, 0, 0], 14, 0)]
        return out

    def stops(self, ids=(101, 102, 103)):
        """The stop path of v0.6 FUN_0019de55: one context probe per live handle, then each handle removed."""
        return [(CONTEXT_FN, [], 0, 1)] * len(ids) + [(REMOVE, [i, 0], 2, 0) for i in ids]

    def hulk(self, words, owned, last, value):
        arr = (C.POINTER(C.c_int32) * 5)(*[C.pointer(w) for w in words])
        return self.lib.self_powers_hulk_step(arr, C.pointer(owned), C.pointer(last), value)

    # ---- Hulk: the five-word ownership loop of v0.6 .text 0x99702..0x9979c ----

    def test_hulk_turns_the_five_toggles_on_and_owns_them(self):
        words = [C.c_int32(v) for v in (0, 0, 0, 0, 0)]
        owned, last = C.c_uint32(0), C.c_uint32(0)
        self.assertEqual(self.hulk(words, owned, last, 1), 0x1f)        # pushq $0x1f at 0x9970a
        self.assertEqual([w.value for w in words], [1, 1, 1, 1, 1])
        self.assertEqual((owned.value, last.value), (0x1f, 0x1f))

    def test_hulk_off_releases_only_what_it_owns(self):
        words = [C.c_int32(v) for v in (1, 0, 0, 0, 0)]                 # God mode was already the user's
        owned, last = C.c_uint32(0), C.c_uint32(0)
        self.hulk(words, owned, last, 1)
        self.assertEqual(owned.value, 0x1e)                             # bit 0 is not ours
        self.assertEqual(self.hulk(words, owned, last, 0), 0)
        self.assertEqual([w.value for w in words], [1, 0, 0, 0, 0])     # God mode stays on

    def test_hulk_releases_a_word_the_user_switched_off(self):
        words = [C.c_int32(v) for v in (0, 0, 0, 0, 0)]
        owned, last = C.c_uint32(0), C.c_uint32(0)
        self.hulk(words, owned, last, 1)
        words[2].value = 0                                               # the user's own Super jump row went off
        self.assertEqual(self.hulk(words, owned, last, 1), 0x1b)
        words[2].value = 1                                               # and on again by hand: no longer ours
        self.hulk(words, owned, last, 0)
        self.assertEqual([w.value for w in words], [0, 0, 1, 0, 0])

    def test_hulk_is_on_for_any_nonzero_value_and_writes_nothing_on_steady_ticks(self):
        words = [C.c_int32(v) for v in (0, 0, 0, 0, 0)]
        owned, last = C.c_uint32(0), C.c_uint32(0)
        self.hulk(words, owned, last, 2)
        self.assertEqual([w.value for w in words], [1, 1, 1, 1, 1])
        words[4].value = 5                                               # a foreign write is left alone
        self.hulk(words, owned, last, 2)
        self.assertEqual(words[4].value, 5)

    def test_hulk_through_the_tick_drives_the_port_toggles_without_game_calls(self):
        lib = self.lib
        self.set('g_selfHulk', 1)
        lib.self_powers_tick()
        self.assertEqual([self.get('g_selfGod'), self.get('g_selfNoRagdoll'), self.get('g_selfSuperJump'),
                          *self.melee()], [1, 1, 1, 1, 1])
        self.set('g_selfHulk', 0)
        lib.self_powers_tick()
        self.assertEqual([self.get('g_selfGod'), self.get('g_selfNoRagdoll'), self.get('g_selfSuperJump'),
                          *self.melee()], [0, 0, 0, 0, 0])
        self.set('g_selfGod', 1)                                         # the user's own God mode survives Hulk
        self.set('g_selfHulk', 1)
        lib.self_powers_tick()
        self.set('g_selfHulk', 0)
        lib.self_powers_tick()
        self.assertEqual(self.get('g_selfGod'), 1)
        self.assertEqual(self.flame_calls(), [])


    # ---- Ghost rider: v0.6 group 1, three looped Fire effects on the player (.text 0x99366..0x993dc) ----

    def test_ghost_rider_starts_the_fire_loop_on_three_ped_bones(self):
        self.set('g_selfGhostRider', 1)
        self.start_plan()
        self.lib.self_powers_tick()
        # per bone (.text 0x9b7db): the context gate, the bone index {ped, hash}, the asset probe and select,
        # then the looped start: effect, entity, bone index, zero transform, scale at slot 8 (10 x 0.1)
        self.assertEqual(self.flame_calls(), self.starts())
        self.assertEqual(self.flame_ids(), [101, 102, 103, 0])     # 0x993d1 stores all three, slot 3 stays 0
        self.assertEqual(self.flame_calls()[4][2], 14)                   # pushq $0xe at 0x9b8e4

    def test_ghost_rider_group_probes_liveness_on_every_30th_frame_only(self):
        self.set('g_selfGhostRider', 1)
        self.start_plan()
        self.rule(EXISTS, 1)                                       # every handle still alive
        self.lib.self_powers_tick()
        self.clear()
        for _ in range(27):
            self.lib.self_powers_tick()                             # frames 2..28: same key, nothing to do
        self.assertEqual(self.flame_calls(), [])
        self.lib.self_powers_tick()                                 # frame 29: (1 + frame) % 30 == 0 (0x9de7f)
        self.assertEqual(self.flame_calls(), [(EXISTS, [101, 0], 2, 0), (EXISTS, [102, 0], 2, 0), (EXISTS, [103, 0], 2, 0)])
        self.assertEqual(self.flame_ids(), [101, 102, 103, 0])     # all alive: no restart

    def test_ghost_rider_group_restarts_when_every_effect_is_gone(self):
        self.set('g_selfGhostRider', 1)
        self.start_plan()
        self.rule(EXISTS, 0)
        self.lib.self_powers_tick()
        self.clear()
        self.rewind(BONE_INDEX)
        for _ in range(28):
            self.lib.self_powers_tick()
        self.lib.self_powers_tick()                                 # frame 29: all three dead
        self.assertEqual(self.flame_calls()[:6],
                         [(EXISTS, [101, 0], 2, 0), (EXISTS, [102, 0], 2, 0), (EXISTS, [103, 0], 2, 0)]
                         + [(CONTEXT_FN, [], 0, 1)] * 3)
        self.assertEqual(self.flame_calls()[6:9], [(REMOVE, [101, 0], 2, 0), (REMOVE, [102, 0], 2, 0),
                                             (REMOVE, [103, 0], 2, 0)])
        self.assertEqual(self.flame_calls()[9:], self.starts(ids=104))
        self.assertEqual(self.flame_ids(), [104, 105, 106, 0])

    def test_ghost_rider_off_stops_the_three_effects(self):
        self.set('g_selfGhostRider', 1)
        self.start_plan()
        self.lib.self_powers_tick()
        self.clear()
        self.set('g_selfGhostRider', 0)
        self.lib.self_powers_tick()
        self.assertEqual(self.flame_calls(), self.stops())
        self.assertEqual(self.flame_ids(), [0, 0, 0, 0])
        self.lib.self_powers_tick()
        self.assertEqual(self.flame_calls()[:0], [])                     # silent once nothing is held

    def test_ghost_rider_keeps_its_handles_while_the_context_is_away(self):
        self.set('g_selfGhostRider', 1)
        self.start_plan()
        self.lib.self_powers_tick()
        self.clear()
        C.c_int.in_dll(self.lib, 'sp_context').value = 0
        self.set('g_selfGhostRider', 0)
        self.lib.self_powers_tick()                                 # 0x9deef..0x9defc: the first probe backs out
        self.assertEqual(self.flame_calls(), [(CONTEXT_FN, [], 0, 1)])
        self.assertEqual(self.flame_ids(), [101, 102, 103, 0])
        self.clear()
        C.c_int.in_dll(self.lib, 'sp_context').value = 1
        self.lib.self_powers_tick()                                 # the context is back: remove, then silent
        self.assertEqual(self.flame_calls(), self.stops())
        self.assertEqual(self.flame_ids(), [0, 0, 0, 0])

    def test_ghost_rider_follows_a_new_player_ped(self):
        self.set('g_selfGhostRider', 1)
        self.start_plan()
        self.lib.self_powers_tick()
        self.clear()
        player = (C.c_uint64 * 2).in_dll(self.lib, 'sp_player')
        player[0], player[1] = 33, 44
        self.rewind(BONE_INDEX)
        self.lib.self_powers_tick()                                 # the key carries the ped (0x99375)
        self.assertEqual(self.flame_calls()[:6], self.stops())
        self.assertEqual(self.flame_calls()[6:], self.starts(ped=(33, 44), ids=104))
        self.assertEqual(self.flame_ids(), [104, 105, 106, 0])

    def test_ghost_rider_restarts_when_the_fx_scale_changes(self):
        self.set('g_selfGhostRider', 1)
        self.start_plan()
        self.lib.self_powers_tick()
        self.clear()
        self.set('gParticlesFxScale', 25)
        self.rewind(BONE_INDEX)
        self.lib.self_powers_tick()                                 # the key carries the scale (0x992d7, shl 0x30)
        self.assertEqual(self.flame_calls()[:6], self.stops())
        self.assertEqual(self.flame_calls()[6:], self.starts(ids=104, scale=2.5))

    def test_ghost_rider_starts_nothing_without_a_context_or_asset(self):
        self.set('g_selfGhostRider', 1)
        C.c_int.in_dll(self.lib, 'sp_context').value = 0
        self.start_plan()
        self.lib.self_powers_tick()
        self.assertEqual(self.flame_calls(), [(CONTEXT_FN, [], 0, 1)] * 3)  # 0x9b843 once per bone, then back out
        self.assertEqual(self.flame_ids(), [0, 0, 0, 0])
        self.clear()
        C.c_int.in_dll(self.lib, 'sp_context').value = 1
        self.rule(ASSET_READY, 0)
        for _ in range(27):
            self.lib.self_powers_tick()                             # frames 2..28: same key, no new attempt
        self.assertEqual(self.flame_calls(), [])
        self.lib.self_powers_tick()                                 # frame 29: no live handle, a fresh attempt
        self.assertEqual([c[0] for c in self.flame_calls()],
                         [CONTEXT_FN, BONE_INDEX, ASSET_READY, ASSET_REQUEST] * 3)
        self.assertEqual(self.flame_calls()[1][1], [11, 22, PED_BONES[0]])
        self.assertEqual(self.flame_calls()[2][1], [CORE, 0])
        self.assertEqual(self.flame_calls()[3][1], [CORE, 0])             # 0x9b9ac: the request variant
        self.assertEqual(self.flame_ids(), [0, 0, 0, 0])

    # ---- Ghost rider: the engine fire flag with its saved bit (.text 0x996a6..0x996fd, FUN_0019df37) ----

    def fire_calls(self, ped, get, value):
        """GET {ped} (2 slots) then SET {ped, value, 0} (4 slots)."""
        return [(FIRE_GET, [ped[0], ped[1]], 2, 0), (FIRE_SET, [ped[0], ped[1], value, 0], 4, 0)]

    def resolve_of(self, call):
        """The two handle slots the resolve call points at."""
        ent = (C.c_uint64 * 2).from_address(call[1][0])
        return (ent[0], ent[1])

    def test_ghost_rider_sets_the_engine_fire_bit_and_keeps_the_old_one(self):
        self.set('g_selfGhostRider', 1)
        self.rule(FIRE_GET, 0x28)
        self.start_plan()
        self.lib.self_powers_tick()
        self.assertEqual(self.calls()[-2:], self.fire_calls((11, 22), 0x28, 0x2a))  # 0x9dfdf..0x9e044: 0x28 | 0x2
        self.assertEqual(self.lib.self_powers_fire_owned(), 1)
        self.clear()
        self.lib.self_powers_tick()
        self.assertEqual([c for c in self.calls() if c[0] in (FIRE_GET, FIRE_SET)], [])  # owned and wanted

    def test_ghost_rider_restores_the_bit_it_found(self):
        self.set('g_selfGhostRider', 1)
        self.rule(FIRE_GET, 0x32)                                      # bit 1 was already on: saved as 0x2
        self.lib.self_powers_tick()
        self.assertEqual(self.calls()[-1], (FIRE_SET, [11, 22, 0x32, 0], 4, 0))
        self.clear()
        self.rule(FIRE_GET, 0x25)                                      # the game cleared bit 1 in the meantime
        self.set('g_selfGhostRider', 0)
        self.lib.self_powers_tick()
        self.assertEqual(self.calls()[0][0], RESOLVE_FN)               # 0x9dfa4: the saved ped must still resolve
        self.assertEqual(self.resolve_of(self.calls()[0]), (11, 22))
        self.assertEqual(self.calls()[-2:], self.fire_calls((11, 22), 0x25, 0x27))  # 0x2 | (0x25 & 0xfd)
        self.assertEqual(self.lib.self_powers_fire_owned(), 0)

    def test_the_restore_clears_bit_one_of_the_current_flags_before_adding_the_saved_bit(self):
        self.set('g_selfGhostRider', 1)
        self.rule(FIRE_GET, 0x28)                                      # bit 1 off when found: saved as 0
        self.lib.self_powers_tick()
        self.clear()
        self.rule(FIRE_GET, 0x27)                                      # the game lit it itself meanwhile
        self.set('g_selfGhostRider', 0)
        self.lib.self_powers_tick()
        self.assertEqual(self.calls()[-1], (FIRE_SET, [11, 22, 0x25, 0], 4, 0))  # 0 | (0x27 & 0xfd)

    def test_fire_flag_moves_to_the_new_player_ped(self):
        self.set('g_selfGhostRider', 1)
        self.rule(FIRE_GET, 0x28)
        self.lib.self_powers_tick()
        self.clear()
        player = (C.c_uint64 * 2).in_dll(self.lib, 'sp_player')
        player[0], player[1] = 33, 44
        self.lib.self_powers_tick()                                    # 0x996af..0x996c9 then 0x996f9
        fire = [c for c in self.calls() if c[0] in (FIRE_GET, FIRE_SET, RESOLVE_FN)]
        self.assertEqual(fire[0][:1] + fire[0][2:], (RESOLVE_FN, 1, 1))  # the address of the saved handle
        self.assertEqual(fire[1:3], self.fire_calls((11, 22), 0x28, 0x28))
        self.assertEqual(fire[3:5], self.fire_calls((33, 44), 0x28, 0x2a))
        self.assertEqual(self.lib.self_powers_fire_owned(), 1)

    def test_fire_flag_release_without_a_resolvable_ped_only_drops_ownership(self):
        self.set('g_selfGhostRider', 1)
        self.rule(FIRE_GET, 0x28)
        self.lib.self_powers_tick()
        self.clear()
        dead = (C.c_uint64 * 8).in_dll(self.lib, 'sp_dead')
        dead[0] = 11
        C.c_int.in_dll(self.lib, 'sp_dead_n').value = 1
        C.c_int.in_dll(self.lib, 'sp_no_ped').value = 1
        self.lib.self_powers_tick()                                    # 0x9dfac: no restore call on a dead handle
        self.assertEqual([c[0] for c in self.calls() if c[0] != REMOVE], [RESOLVE_FN])
        self.assertEqual(self.lib.self_powers_fire_owned(), 0)

    def test_the_fire_and_bonfire_body_loops_light_the_ped_too(self):
        for body, lit in ((1, True), (7, True), (2, False), (0, False)):
            self.lib.sp_stub_reset()
            self.lib.self_powers_reset()
            self.set('gParticlesLoopedBodyFx', body)                  # 0x996dc / 0x996e7
            self.rule(FIRE_GET, 0x28)
            self.lib.self_powers_tick()
            self.assertEqual([c[0] for c in self.calls() if c[0] == FIRE_SET], [FIRE_SET] if lit else [], body)
            self.assertEqual(self.lib.self_powers_fire_owned(), 1 if lit else 0, body)

    def test_nothing_on_makes_no_game_call_at_all(self):
        self.lib.self_powers_tick()
        self.assertEqual(self.calls(), [])
        self.set('g_selfHulk', 1)
        self.set('g_selfGod', 1)
        self.lib.self_powers_tick()
        self.assertEqual(self.calls(), [])

    # ---- Ghost rider: the loop colour tint (.text 0x9b9ca..0x9bae0, called from 0x9b8f0 and 0x998be) ----

    def tint_call(self, ident, rgb):
        return (TINT, [ident, self.lib.sp_div255(rgb[0]), self.lib.sp_div255(rgb[1]), self.lib.sp_div255(rgb[2]), 0], 5, 0)

    def tints(self):
        return [c for c in self.flame_calls() if c[0] == TINT]

    def wave(self, phase):
        """FUN_0019bb39: a 180-step triangle, each channel 60 steps later, 0..255 over 90 steps."""
        out = []
        for i in range(3):
            p = (phase + 60 * i) % 180
            out.append((p if p < 90 else 180 - p) * 255 // 90)
        return tuple(out)

    def test_a_chosen_loop_colour_tints_each_effect_at_birth(self):
        self.set('g_selfGhostRider', 1)
        self.set('gParticlesLoopColour', 2)                      # Green, .rodata 0x10224f
        self.start_plan()
        self.lib.self_powers_tick()
        self.assertEqual(self.tints(), [self.tint_call(101 + i, COLOURS[1]) for i in range(3)])
        # the tint sits inside the start: right after each looped start (0x9b8f0)
        self.assertEqual([c[0] for c in self.flame_calls()][4:7], [LOOPED, TINT, CONTEXT_FN])

    def test_every_chosen_colour_uses_its_own_rodata_triple(self):
        for choice in range(1, 6):
            self.lib.sp_stub_reset()
            self.lib.self_powers_reset()
            self.set('g_selfGhostRider', 1)
            self.set('gParticlesLoopColour', choice)
            self.start_plan()
            self.lib.self_powers_tick()
            self.assertEqual(self.tints()[0], self.tint_call(101, COLOURS[choice - 1]), choice)
        self.assertEqual(COLOURS[0], (255, 25, 25))                    # Red, .rodata 0x10224c

    def test_the_rainbow_wave_peaks_at_step_90(self):
        self.set('g_selfGhostRider', 1)
        self.set('gParticlesLoopColour', 6)
        self.start_plan()
        self.rule(EXISTS, 1)                                           # keep the effects alive across frame 29/59
        for _ in range(89):
            self.lib.self_powers_tick()
        self.clear()
        self.lib.self_powers_tick()                                    # frame 90: the first channel peaks at 255
        self.assertEqual(self.tints()[0], self.tint_call(101, self.wave(90)))
        self.assertEqual(self.wave(90)[0], 255)

    def test_another_loop_colour_restarts_the_group(self):
        self.set('g_selfGhostRider', 1)
        self.start_plan()
        self.lib.self_powers_tick()
        self.clear()
        self.rewind(BONE_INDEX)
        self.set('gParticlesLoopColour', 4)                      # the key carries the colour (0x992dd, shl 0x38)
        self.lib.self_powers_tick()
        calls = self.flame_calls()
        self.assertEqual(calls[:6], self.stops())
        self.assertEqual([c for c in calls[6:] if c[0] == TINT],
                         [self.tint_call(104 + i, COLOURS[3]) for i in range(3)])

    def test_the_rainbow_loop_colour_recolours_each_third_frame(self):
        self.set('g_selfGhostRider', 1)
        self.set('gParticlesLoopColour', 6)
        self.start_plan()
        self.lib.self_powers_tick()                              # frame 1: tinted at birth
        self.assertEqual(self.tints(), [self.tint_call(101 + i, self.wave(1)) for i in range(3)])
        self.assertEqual(self.tints()[0][1][1:4], [self.lib.sp_div255(v) for v in (2, 172, 167)])
        self.clear()
        self.lib.self_powers_tick()                              # frame 2
        self.assertEqual(self.tints(), [])
        self.lib.self_powers_tick()                              # frame 3: frame % 3 == 0 (0x995c1)
        self.assertEqual(self.tints(), [self.tint_call(101 + i, self.wave(3)) for i in range(3)])
        self.assertEqual(self.tints()[0][1][1:4], [self.lib.sp_div255(v) for v in (8, 178, 161)])


def rip_target(data, va, disp_at, length):
    """Target of a rip-relative operand: the instruction at va, its disp32 at disp_at, its length."""
    code = ev.elf_bytes(data, va, length)
    return va + length + struct.unpack_from('<i', code, disp_at)[0]


def v06_image(data):
    spec = importlib.util.spec_from_file_location('vrm', HERE.parents[1] / 'tools' / 'v06_row_metadata.py')
    vrm = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(vrm)
    return vrm.Image(data)


def v06_row(data, page, index):
    """(label, value word) of one v0.6 menu row, read from the page table at vaddr 0xbe400."""
    image = v06_image(data)
    rows, _count = struct.unpack('<QQ', image.read(0xBE400 + 16 * page, 16))
    row = vrm_parse(image, rows + 64 * index)
    return row['label'], int(row['value'], 16) if row['value'] else None


def vrm_parse(image, vaddr):
    spec = importlib.util.spec_from_file_location('vrm', HERE.parents[1] / 'tools' / 'v06_row_metadata.py')
    vrm = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(vrm)
    return vrm.parse_row(image, vaddr)


class Evidence(unittest.TestCase):
    """Every constant self_powers.c transcribes, read back from the v0.6 menu-ELF."""

    @classmethod
    def setUpClass(cls):
        if not ev.ELF.exists():
            raise unittest.SkipTest('v0.6 menu-ELF missing: ' + str(ev.ELF))
        cls.data = ev.ELF.read_bytes()

    def imm(self, va, form):
        return ev.immediate(self.data, va, form)

    def test_every_dispatcher_define_matches_its_instruction(self):
        # H_ defines: the imm of `mov imm, %edi` on the cited v0.6 site, plus the 0x400000 bias
        self.assertGreaterEqual(ev.check_module(self, SRC / 'self_powers.c', self.data), 9)

    def test_plain_call_sites_and_hashes(self):
        self.assertEqual(self.imm(0x9b9ac, 'eax') + 0x400000, ASSET_REQUEST)  # the request variant (cmoveq)
        for va in (0x9b836, 0x995ec):
            self.assertEqual(self.imm(va, 'eax'), CONTEXT_FN, hex(va))
        self.assertEqual(ev.elf_bytes(self.data, 0x9deda, 6), bytes.fromhex('41bdd014cd02'))  # mov %r13d
        self.assertEqual(self.imm(0x5baf5, 'eax'), RESOLVE_FN)
        self.assertEqual(self.imm(0x993bf, 'esi'), FIRE_FX)
        self.assertEqual(self.imm(0x993c4, 'edx'), CORE)

    def test_slot_counts_are_the_pushed_values(self):
        for va, n in ((0x9b87f, 3), (0x9b8e4, 14), (0x9b970, 2), (0x5d03b, 2), (0x9bac8, 5),
                      (0x9dfb6, 2), (0x9dfe6, 2), (0x9e038, 4)):
            self.assertEqual(ev.elf_bytes(self.data, va, 2), bytes((0x6a, n)), hex(va))
        self.assertEqual(ev.elf_bytes(self.data, 0x9de87, 2), bytes((0x6a, 0x1e)))     # the 30-frame period
        self.assertEqual(ev.elf_bytes(self.data, 0x99387, 3), bytes.fromhex('6a015f'))     # group 1
        self.assertEqual(ev.elf_bytes(self.data, 0x993ac, 4), bytes.fromhex('4983fd0c'))  # three bones
        self.assertEqual(ev.elf_bytes(self.data, 0x9970a, 2), bytes((0x6a, 0x1f)))     # the Hulk mask
        self.assertEqual(ev.elf_bytes(self.data, 0x99724, 4), bytes.fromhex('4883ff05'))  # five words

    def test_rodata_tables_and_floats(self):
        self.assertEqual(struct.unpack('<3I', ev.elf_bytes(self.data, 0xfbd20, 12)), PED_BONES)
        loops = struct.unpack('<16I', ev.elf_bytes(self.data, 0x101fdc, 64))
        self.assertEqual((loops[0], loops[1], loops[7]), (0, FIRE_FX, 0x5e2416ba))   # Off, Fire, Bonfire
        self.assertAlmostEqual(struct.unpack('<f', ev.elf_bytes(self.data, 0xd39a0, 4))[0], SCALE_UNIT, places=7)
        raw = ev.elf_bytes(self.data, 0x10224c, 15)
        self.assertEqual(tuple(tuple(raw[3 * i:3 * i + 3]) for i in range(5)), COLOURS)

    def test_the_fire_bit_is_bit_one(self):
        self.assertEqual(ev.elf_bytes(self.data, 0x9e002, 3), bytes.fromhex('83c802'))   # orl $0x2, %eax
        self.assertEqual(ev.elf_bytes(self.data, 0x9e005, 3), bytes.fromhex('83e102'))   # andl $0x2, %ecx
        self.assertEqual(ev.elf_bytes(self.data, 0x9dfd4, 6), bytes.fromhex('81e1fd000000'))  # andl $0xfd
        self.assertEqual(ev.elf_bytes(self.data, 0x996dc, 3), bytes.fromhex('83f801'))   # body loop 1
        self.assertEqual(ev.elf_bytes(self.data, 0x996e7, 3), bytes.fromhex('83f807'))   # body loop 7

    def test_the_row_words_the_code_reads(self):
        d = self.data
        self.assertEqual(v06_row(d, 80, 9), ('Ghost rider', 0x182c54))
        self.assertEqual(v06_row(d, 80, 11), ('Hulk: god, jump, punch', 0x182c40))
        self.assertEqual(v06_row(d, 84, 2), ('Looped body FX', 0x182c5c))
        self.assertEqual(v06_row(d, 84, 4), ('FX scale', 0x11a04c))
        self.assertEqual(v06_row(d, 156, 5), ('Loop colour', 0x184274))
        self.assertEqual(v06_row(d, 84, 3), ('Car wheel trail', 0x182c58))
        for va in (0x99378, 0x993dc, 0x996ee):                       # the three Ghost rider tests
            self.assertEqual(rip_target(d, va, 2, 7), 0x182c54, hex(va))
        self.assertEqual(rip_target(d, 0x99702, 2, 6), 0x182c40)      # the Hulk word of the ownership loop
        self.assertEqual(rip_target(d, 0x992ff, 2, 7), 0x182c5c)      # Looped body FX in the key
        self.assertEqual(rip_target(d, 0x992d7, 2, 6), 0x11a04c)      # FX scale in the key
        self.assertEqual(rip_target(d, 0x992dd, 2, 6), 0x184274)      # loop colour in the key

    def test_hulk_owns_exactly_the_five_rows_of_the_pointer_table(self):
        image = v06_image(self.data)
        table = struct.unpack('<5Q', ev.elf_bytes(self.data, 0xbe3b0, 40))
        self.assertEqual(rip_target(self.data, 0x99716, 3, 7), 0xbe3b0)
        for i, (page, index, label, word) in enumerate((
                (49, 0, 'God mode', 0x14e9e0), (205, 2, 'No ragdoll', 0x14e9e4),
                (206, 0, 'Super jump', 0x14ea2c), (223, 12, 'Super punch', 0x158920),
                (223, 14, 'Explosive punch', 0x158924))):
            self.assertEqual(table[i], word, label)
            self.assertIn(0xbe3b0 + 8 * i, image.relocated)           # a real pointer, not data
            self.assertEqual(v06_row(self.data, page, index), (label, word))

    def test_the_wheel_trail_choice_is_forced_to_fire_by_ghost_rider(self):
        d = self.data
        self.assertEqual(rip_target(d, 0x993dc, 2, 7), 0x182c54)      # cmpl $0, Ghost rider
        self.assertEqual(ev.elf_bytes(d, 0x993e3, 3), bytes.fromhex('6a015b'))   # pushq $1; popq %rbx
        self.assertEqual(ev.elf_bytes(d, 0x993e6, 2), bytes.fromhex('7506'))     # jne: skip the row choice
        self.assertEqual(rip_target(d, 0x993e8, 2, 6), 0x182c58)      # Car wheel trail
        self.assertEqual(rip_target(d, 0x99455 + 0, 3, 7), 0xd44c0)   # lea of the wheel bone table

    def test_superman_shares_the_jetpack_flight_gate(self):
        d = self.data
        self.assertEqual(v06_row(d, 80, 0), ('Superman (R1 up, L1 down, L3 fast)', 0x182340))
        self.assertEqual(v06_row(d, 112, 2), ('Jetpack (Superman keys)', 0x182348))
        for va, word in ((0x3feb3, 0x182340), (0x3fec2, 0x182348)):
            code = ev.elf_bytes(d, va, 7)
            self.assertEqual(code[:2], b'\x83\x3d', hex(va))          # cmpl $0, [rip+disp32]
            self.assertEqual(code[6], 0, hex(va))
            self.assertEqual(rip_target(d, va, 2, 7), word, hex(va))
        self.assertEqual(ev.elf_bytes(d, 0x3fec9, 9), bytes.fromhex('0f95c0228550feffff'))  # setne; andb on-foot


WHEEL_BONES = (0xc5632281, 0x07f7a965, 0x6512e1d6, 0x638be088)
BANK = CORE


class GhostWheels(unittest.TestCase):
    """Ghost rider forces the wheel trail of particles_effects.c to Fire (.text 0x993dc..0x993e8)."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        out = pathlib.Path(tmp.name) / 'particles.so'
        table = SRC / 'tables/menu_particles.c'
        if sys.platform == 'darwin':
            sanitized = pathlib.Path(tmp.name) / table.name
            sanitized.write_text(re.sub(r'section\("\.table\.\w+"\), ', '', table.read_text()))
            table = sanitized
        p = subprocess.run(['cc', '-shared', '-fPIC', '-std=c17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC),
                            '-o', str(out), str(table), str(SRC / 'particles_effects.c'),
                            str(SRC / 'particles_menu.c'), str(HERE / 'particles_tick_fx_stub.c')],
                           capture_output=True, text=True, timeout=60)
        if p.returncode:
            raise AssertionError(p.stderr)
        self.lib = C.CDLL(str(out))
        self.lib.particles_effects_tick.restype = None
        self.lib.fx_host_reset.restype = None

    def set(self, name, value):
        C.c_int32.in_dll(self.lib, name).value = value

    def calls(self):
        count = C.c_int.in_dll(self.lib, 'fx_host_count').value
        rec = (ParticleCall * 256).in_dll(self.lib, 'fx_host_calls')[:count]
        return [(c.handler, list(c.args)[:c.slots]) for c in rec]

    def rule(self, handler, *out):
        count = C.c_int.in_dll(self.lib, 'fx_host_rules')
        (C.c_uint64 * 16).in_dll(self.lib, 'fx_host_rule_handler')[count.value] = handler
        slots = ((C.c_uint64 * 4) * 16).in_dll(self.lib, 'fx_host_rule_result')[count.value]
        slots[:] = [*out, *([0] * (4 - len(out)))]
        count.value += 1

    def plan(self):
        """Scripted answers; call after fx_host_reset, which also drops the rules."""
        self.rule(0x70d25f0, 1)                       # asset loaded
        self.rule(0x6eeeb50, 0x1234, 0x4321)         # the player's vehicle
        self.rule(0x6f69dd0, 5)                       # every wheel bone index
        self.rule(0x6f50510, 9)                       # every looped start answers handle 9

    def wheels(self, effect):
        vehicle = (0x1234, 0x4321)
        out = [(0x6eeeb50, [0x1111, 0x2222, 0])]
        for bone in WHEEL_BONES:
            out += [(0x6f69dd0, [*vehicle, bone]), (0x70d25f0, [BANK]), (0x6f4f880, [BANK]),
                    (0x6f50510, [effect, *vehicle, 5, 0, 0, 0, 0, u32(1.0), 0, 0, 0])]
        return out

    def test_ghost_rider_puts_fire_on_the_wheels_of_an_untouched_row(self):
        self.lib.fx_host_reset()
        self.plan()
        self.set('gParticlesCarWheelTrail', 0)
        self.set('g_selfGhostRider', 1)
        self.lib.particles_effects_tick()
        self.assertEqual(self.calls(), self.wheels(FIRE_FX))

    def test_ghost_rider_overrides_another_wheel_trail(self):
        self.lib.fx_host_reset()
        self.plan()
        self.set('gParticlesCarWheelTrail', 3)        # Smoke would be 0x0d2b8d34
        self.set('g_selfGhostRider', 1)
        self.lib.particles_effects_tick()
        self.assertEqual(self.calls(), self.wheels(FIRE_FX))

    def test_without_ghost_rider_the_row_choice_stands(self):
        self.lib.fx_host_reset()
        self.plan()
        self.lib.particles_effects_tick()             # both off: silent
        self.assertEqual(self.calls(), [])
        self.lib.fx_host_reset()
        self.plan()
        self.set('gParticlesCarWheelTrail', 3)
        self.lib.particles_effects_tick()
        self.assertEqual(self.calls(), self.wheels(0x0d2b8d34))


if __name__ == '__main__':
    unittest.main()
