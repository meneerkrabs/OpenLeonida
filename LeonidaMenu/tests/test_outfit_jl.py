"""Load this slot on Jason / Lucia: claim, request gate, ped choice and model-first machine of outfit_jl.c (host).

v0.6 source pinned here: leonida06-menu.elf, action-52 case .text 0xab926, FUN_001ac907 (.text 0xac907), the
alt-ped sampler .text 0x260c1, the outfits request gate .text 0x1a21, the jump table 0xd4eb4 entries for
requests 2 and 12, the machine .text 0x2334b / 0x184b / 0x18ea and FUN_0015f20f, FUN_001604de, FUN_0015cdff,
FUN_0015bae8. Handler addresses are the runtime values (v0.6 image offset + 0x400000). The C stub serves the
game side from scripted words; the model table linked into the test is the port's own kModels, and the last
tests read every address, constant and branch back from the v0.6 binary.

Mutation check: outfit_jl.mutations.json next to this file (156 deviations, run with the skill's
scripts/mutate_port.py); 155 turn this file red. The survivor "begin skip wear status" only changes the
diagnostic status word of a negative argument, and no routed request (12 or 2) starts the machine with one.
"""
import ctypes as C
import json
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parents[1]
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import v06_evidence as ev  # noqa: E402

ALT_PED = 0x707c390        # hash _0xDA47D31E9BE29968, v0.6 0x26122 and 0x222d3, 0 slots -> Entity
FROM_HANDLE = 0xaccc70     # game Entity -> object, naked call v0.6 0x5baf5 inside FUN_0015bae8
LUCIA = (0xe472b687, 0x6b13b6b43f959856)    # model table row 0: name hash, model id
JASON = (0xae2449ef, 0xfbf1dae41545b75d)    # model table row 1
ROW350 = (0xbfb47f6e, 0x4b5b3483dc519808)   # "cs_tal_kb", the row tests/test_playermodel_effects.c uses too
ARG_JASON, ARG_LUCIA, FLAG_ROW = 20, 21, -2
REQ_LOAD, REQ_ALT, SLOT_BOTH, UNDO_SLOT = 2, 12, 21, 20
MODEL_ROWS = 1664
PLAYER = (0x1111, 0x2222)
ALT = (0x3333, 0x4444)


def status_enum():
    """the JL_ST_* values, read from the module header so the test cannot drift from the enum"""
    header = (SRC / 'outfit_jl.h').read_text()
    body = header[header.index('enum {') + len('enum {'):header.index('};', header.index('enum {'))]
    values, next_value = {}, 0
    for item in re.sub(r'/\*.*?\*/', '', body, flags=re.S).split(','):
        item = item.strip()
        if not item:
            continue
        name, _, number = item.partition('=')
        next_value = int(number) if number.strip() else next_value
        values[name.strip().replace('JL_ST_', '')] = next_value
        next_value += 1
    return values


ST = status_enum()
IDLE, CLAIMED, REFUSED_BUSY, REFUSED_PLAYER, UNBOUND, EMPTY_SLOT, NO_ALT, MODEL_MISMATCH, WEAR_ALT, NO_MODEL, \
    WEAR, MODEL, TIMEOUT, WRONG_MODEL, NO_PLAYER, DONE, WEAR_REFUSED = (
        ST[n] for n in ('IDLE', 'CLAIMED', 'REFUSED_BUSY', 'REFUSED_PLAYER', 'UNBOUND', 'EMPTY_SLOT', 'NO_ALT', 'MODEL_MISMATCH',
                        'WEAR_ALT', 'NO_MODEL', 'WEAR', 'MODEL', 'TIMEOUT', 'WRONG_MODEL', 'NO_PLAYER', 'DONE', 'WEAR_REFUSED'))


def model_rows():
    """the six words of every kModels row, in order, from the port's table"""
    text = (SRC / 'tables' / 'decoded.c').read_text()
    start = text.index('const ModelRow kModels[%d]' % MODEL_ROWS)
    body = text[text.index('{', start) + 1:text.index('\n};', start)]
    rows = [[int(w, 16) for w in re.findall(r'0x([0-9a-f]+)u', r)] for r in re.findall(r'\{[^{}]*\}', body)]
    return rows


STUB_HEAD = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "tables.h"
#include "globals.h"
#include "playermodel_effects.h"
#include "playermodel_menu.h"
#include "outfit_jl.h"

int32_t g_frame, g_page, g_mdlIdx, g_pmSlot;
volatile int32_t g_mdlReq;
ModelState g_mdl;
PmSlotRecord g_pmSlots[PM_SLOT_COUNT + 1];

typedef struct { uintptr_t addr; uint64_t value; } Word;
static Word g_word[256];
static int g_word_n, g_reads64, g_reads32, g_fail, g_wear_n, g_undo_n, g_avail_n, g_native_n, g_call_n;
static uintptr_t g_last_read;
static FxEntity g_player = {{0x1111, 0x2222}}, g_alt = {{0, 0}};
static int g_has_player = 1, g_wear_ret = 1, g_avail_ret = 1;
static struct { uint64_t h[2]; int obj; } g_handle[8];
static int g_handle_n;
static uint64_t g_wear_ped[16][2], g_avail_ped[16][2];
static int32_t g_wear_arg[16], g_avail_slot[16], g_undo_slot;

void stub_reset(void)
{
	memset(g_word, 0, sizeof g_word);
	g_word_n = g_reads64 = g_reads32 = g_fail = g_wear_n = g_undo_n = g_avail_n = g_native_n = g_call_n = 0;
	g_last_read = 0;
	g_player = (FxEntity){{0x1111, 0x2222}};
	g_alt = (FxEntity){{0, 0}};
	g_has_player = 1;
	g_wear_ret = g_avail_ret = 1;
	memset(g_handle, 0, sizeof g_handle);
	g_handle_n = 0;
	memset(&g_jl, 0, sizeof g_jl);
	memset(g_pmSlots, 0, sizeof g_pmSlots);
	memset(&g_mdl, 0, sizeof g_mdl);
	g_frame = g_page = g_mdlIdx = 0;
	g_mdlReq = 0;
	g_pmSlot = 1;
	jl_bind(0, 0, 0);
}

void stub_word(uintptr_t addr, uint64_t value)
{
	for (int i = 0; i < g_word_n; ++i)
		if (g_word[i].addr == addr) { g_word[i].value = value; return; }
	g_word[g_word_n].addr = addr;
	g_word[g_word_n].value = value;
	++g_word_n;
}

/* the game side */
uint64_t fx_read64(uintptr_t addr)
{
	++g_reads64;
	g_last_read = addr;
	for (int i = 0; i < g_word_n; ++i)
		if (g_word[i].addr == addr) return g_word[i].value;
	return 0;
}
uint32_t fx_read32(uintptr_t addr)
{
	++g_reads32;
	g_last_read = addr;
	for (int i = 0; i < g_word_n; ++i) {
		if (g_word[i].addr == addr) return (uint32_t)g_word[i].value;
		if (g_word[i].addr + 4 == addr) return (uint32_t)(g_word[i].value >> 32);
	}
	return 0;
}
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	const uint64_t* h;
	++g_call_n;
	if (fn != 0xaccc70 || n != 1 || !args) return 0;
	h = (const uint64_t*)(uintptr_t)args[0];
	for (int i = 0; i < g_handle_n; ++i)
		if (g_handle[i].h[0] == h[0] && g_handle[i].h[1] == h[1]) return 0x200000u + (uint64_t)g_handle[i].obj * 0x1000u;
	return 0;
}
void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	++g_native_n;
	if (handler != 0x707c390u || slots != 0 || args) return;   /* v0.6 0x26127 / 0x26129: no argument buffer, 0 slots */
	if (!out) return;
	out[0] = g_alt.slot[0];
	out[1] = g_alt.slot[1];
	out[2] = out[3] = 0;
}
int fx_player(FxEntity* out)
{
	*out = g_player;
	return g_has_player && (g_player.slot[0] | g_player.slot[1]) != 0;
}
void fx_sound_fail(void) { ++g_fail; }

static int stub_wear(FxEntity ped, int32_t arg)
{
	if (g_wear_n < 16) { g_wear_ped[g_wear_n][0] = ped.slot[0]; g_wear_ped[g_wear_n][1] = ped.slot[1]; g_wear_arg[g_wear_n] = arg; }
	++g_wear_n;
	return g_wear_ret;
}
static int stub_undo(int32_t slot) { g_undo_slot = slot; ++g_undo_n; return 1; }
static int stub_available(int32_t slot, FxEntity ped)
{
	if (g_avail_n < 16) { g_avail_ped[g_avail_n][0] = ped.slot[0]; g_avail_ped[g_avail_n][1] = ped.slot[1]; g_avail_slot[g_avail_n] = slot; }
	++g_avail_n;
	return g_avail_ret;
}
void stub_hooks(int wear, int undo, int available)
{
	jl_bind(wear ? stub_wear : 0, undo ? stub_undo : 0, available ? stub_available : 0);
}

/* handles and scripted words */
int stub_object(int obj, uint64_t h0, uint64_t h1)
{
	g_handle[g_handle_n].h[0] = h0;
	g_handle[g_handle_n].h[1] = h1;
	g_handle[g_handle_n].obj = obj;
	++g_handle_n;
	return 1;
}
void stub_ped(int which, uint64_t h0, uint64_t h1)
{
	FxEntity e = {{h0, h1}};
	if (which == 0) g_player = e; else g_alt = e;
}
void stub_alt(uint64_t h0, uint64_t h1) { stub_ped(1, h0, h1); }
/* object -> info -> (raw model, name hash) */
void stub_look(int obj, uint64_t raw_model, uint32_t name_hash)
{
	stub_word(0x200000u + (uint64_t)obj * 0x1000u + 0x20u, 0x300000u + (uint64_t)obj * 0x1000u);
	stub_word(0x300000u + (uint64_t)obj * 0x1000u + 0x60u, raw_model);
	if (name_hash) stub_word(0x300000u + (uint64_t)obj * 0x1000u + 0x68u, name_hash);
	else stub_word(0x300000u + (uint64_t)obj * 0x1000u + 0x68u, 0);
}
void stub_info_word(int obj, uint64_t info) { stub_word(0x200000u + (uint64_t)obj * 0x1000u + 0x20u, info); }
void stub_slot(int slot, uint64_t model, uint16_t first, uint16_t count)
{
	g_pmSlots[slot].model = model;
	g_pmSlots[slot].first = first;
	g_pmSlots[slot].count = count;
	g_pmSlots[slot].extra = 0;
}
void stub_set(int what, int32_t value)
{
	switch (what) {
	case 0: g_frame = value; break;
	case 1: g_page = value; break;
	case 2: g_jl.presets_busy = value; break;
	case 3: g_mdl.state = value; break;
	case 4: g_mdl.outfit_active = value; break;
	case 5: g_mdlReq = value; break;
	case 6: g_mdlIdx = value; break;
	case 7: g_pmSlot = value; break;
	case 8: g_jl.latched = (uint32_t)value; break;
	case 9: g_has_player = value; break;
	case 10: g_wear_ret = value; break;
	case 11: g_avail_ret = value; break;
	case 12: g_jl.request = value; break;                     /* the mailbox, for requests of other rows */
	case 17: g_jl.arg = value; break;                          /* the wear state's argument, for a branch no routed request reaches */
	case 18: g_jl.state = value; break;                        /* the machine state, entered directly for the same reason */
	}
}
int32_t stub_get(int what)
{
	switch (what) {
	case 0: return g_frame;
	case 3: return g_mdl.state;
	case 5: return g_mdlReq;
	case 6: return g_mdlIdx;
	case 7: return g_pmSlot;
	case 8: return (int32_t)g_jl.latched;
	case 12: return g_jl.request;
	case 13: return g_jl.status;
	case 14: return g_jl.state;
	case 15: return g_jl.arg;
	case 16: return (int32_t)g_jl.wait;
	}
	return -1;
}
int stub_count(int what)
{
	switch (what) {
	case 0: return g_native_n;
	case 1: return g_call_n;
	case 2: return g_reads64;
	case 3: return g_reads32;
	case 4: return g_fail;
	case 5: return g_wear_n;
	case 6: return g_undo_n;
	case 7: return g_avail_n;
	}
	return -1;
}
uintptr_t stub_last_read(void) { return g_last_read; }
uint64_t stub_ped_word(int kind, int call, int half) { return kind == 0 ? g_wear_ped[call][half] : g_avail_ped[call][half]; }
int32_t stub_call_arg(int call) { return g_wear_arg[call]; }
int32_t stub_undo_slot(void) { return g_undo_slot; }
int32_t stub_avail_slot(int call) { return g_avail_slot[call]; }
/* the model helpers take a struct by value: these wrappers take the two handle words instead */
uint64_t stub_effective(uint64_t a, uint64_t b) { FxEntity p = {{a, b}}; return jl_effective_model(p); }
uint64_t stub_raw(uint64_t a, uint64_t b) { FxEntity p = {{a, b}}; return jl_raw_model(p); }
int32_t stub_matches(uint64_t a, uint64_t b, uint64_t model) { FxEntity p = {{a, b}}; return jl_model_matches(p, model); }
"""


def build(tmp, source=SRC / 'outfit_jl.c'):
    rows = model_rows()
    table = pathlib.Path(tmp) / 'kmodels.inc'
    table.write_text(',\n'.join('\t{0x%08xu, 0x%08xu, 0x%08xu, 0x%08xu, 0x%08xu, 0x%08xu}' % tuple(r) for r in rows))
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB_HEAD + '\nconst ModelRow kModels[%d] = {\n#include "%s"\n};\n' % (MODEL_ROWS, table))
    lib = pathlib.Path(tmp) / 'jl.so'
    p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I' + str(SRC),
                        '-shared', '-fPIC', str(source), str(stub), '-o', str(lib)],
                       capture_output=True, text=True, timeout=120)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class OutfitJl(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        for name in ('jl_action', 'jl_latched_is', 'jl_page_samples', 'jl_slot_of', 'jl_code_of', 'jl_busy',
                     'jl_wear_arg', 'jl_pointer_ok', 'jl_slot_empty', 'jl_model_matches', 'jl_model_index', 'stub_get', 'stub_count',
                     'stub_object', 'stub_call_arg', 'stub_undo_slot', 'stub_avail_slot'):
            getattr(cls.lib, name).restype = C.c_int32
        cls.lib.stub_last_read.restype = C.c_uint64
        cls.lib.stub_ped_word.restype = C.c_uint64
        cls.lib.jl_pointer_ok.argtypes = [C.c_uint64]
        cls.lib.jl_slot_empty.argtypes = [C.c_int32]
        cls.lib.jl_model_index.argtypes = [C.c_uint64]
        cls.lib.stub_effective.argtypes = cls.lib.stub_raw.argtypes = [C.c_uint64, C.c_uint64]
        cls.lib.stub_effective.restype = cls.lib.stub_raw.restype = C.c_uint64
        cls.lib.stub_matches.argtypes = [C.c_uint64, C.c_uint64, C.c_uint64]
        cls.lib.stub_word.argtypes = [C.c_uint64, C.c_uint64]
        for name in ('stub_object', 'stub_ped', 'stub_alt'):
            getattr(cls.lib, name).argtypes = [C.c_int, C.c_uint64, C.c_uint64]
        cls.lib.stub_slot.argtypes = [C.c_int, C.c_uint64, C.c_uint16, C.c_uint16]
        cls.lib.stub_look.argtypes = [C.c_int, C.c_uint64, C.c_uint32]
        cls.lib.stub_info_word.argtypes = [C.c_int, C.c_uint64]

    def setUp(self):
        self.lib.stub_reset()

    # ---- scripting helpers (indices match stub_set / stub_get / stub_count in the C stub) -------------
    def set(self, what, value):
        self.lib.stub_set(what, value)

    def get(self, what):
        return self.lib.stub_get(what)

    def count(self, what):
        return self.lib.stub_count(what)

    def last_read(self):
        return self.lib.stub_last_read()

    def hooks(self, wear=0, undo=0, available=0):
        self.lib.stub_hooks(wear, undo, available)

    def player(self, raw_model, name_hash=0, handle=PLAYER, obj=0):
        """the player ped: handle -> object -> info -> raw model and name hash"""
        self.lib.stub_object(obj, handle[0], handle[1])
        self.lib.stub_ped(0, handle[0], handle[1])
        self.lib.stub_look(obj, raw_model, name_hash)

    def alt(self, raw_model, name_hash=0, handle=ALT, obj=1):
        self.lib.stub_object(obj, handle[0], handle[1])
        self.lib.stub_ped(1, handle[0], handle[1])
        self.lib.stub_look(obj, raw_model, name_hash)

    def effective(self, handle=PLAYER):
        return self.lib.stub_effective(handle[0], handle[1])

    def raw(self, handle=PLAYER):
        return self.lib.stub_raw(handle[0], handle[1])

    def matches(self, model, handle=PLAYER):
        return self.lib.stub_matches(handle[0], handle[1], model)

    def tick(self, n=1):
        for _ in range(n):
            self.lib.jl_tick()

    def frame(self, n=1):
        """n frames of 16 ticks each starting at a multiple of 16"""
        for k in range(n):
            self.set(0, 16 * k)
            self.tick(1)

    def act(self, arg):
        return self.lib.jl_action(arg)

    def status(self):
        return self.get(13)

    # ---- the claim (.text 0xab926) and FUN_001ac907 ----------------------------------------------------
    def test_claim_maps_the_two_rows_on_request_12_or_2(self):
        self.assertEqual(self.lib.jl_claim(ARG_JASON, 1), REQ_ALT)
        self.assertEqual(self.lib.jl_claim(ARG_JASON, 0), REQ_LOAD)
        self.assertEqual(self.lib.jl_claim(ARG_LUCIA, 1), REQ_ALT)
        self.assertEqual(self.lib.jl_claim(ARG_LUCIA, 0), REQ_LOAD)

    def test_claim_leaves_the_flag_row_and_passes_other_arguments_through(self):
        self.assertEqual(self.lib.jl_claim(40, 1), FLAG_ROW)       # "Favorite current model": the flag row
        self.assertEqual(self.lib.jl_claim(40, 0), FLAG_ROW)
        for arg in (0, 1, 2, 3, 4, 5, 6, 7, 13, 14, 19, 22, 30, 39, 41, 100):
            self.assertEqual((self.lib.jl_claim(arg, 1), self.lib.jl_claim(arg, 0)), (arg, arg), arg)

    def test_latched_needs_a_nonzero_word_equal_to_the_row_hash(self):
        self.assertEqual(self.lib.jl_latched_is(0, 0), 0)
        self.assertEqual(self.lib.jl_latched_is(LUCIA[0], LUCIA[0]), 1)
        self.assertEqual(self.lib.jl_latched_is(JASON[0], LUCIA[0]), 0)
        self.assertEqual(self.lib.jl_latched_is(LUCIA[0], JASON[0]), 0)

    def test_the_jason_row_tests_model_row_0_and_the_lucia_row_row_1(self):
        """edi = arg - 20 at the call (0xab929): "Jason" reads row 0 = Lucia, "Lucia" reads row 1 = Jason."""
        self.set(8, LUCIA[0])
        self.assertEqual(self.act(ARG_JASON), 1)
        self.assertEqual((self.get(12), self.status()), (REQ_ALT, CLAIMED))
        self.assertEqual(self.act(ARG_LUCIA), 1)
        self.assertEqual(self.get(12), REQ_LOAD)
        self.set(8, JASON[0])
        self.assertEqual(self.act(ARG_JASON), 1)
        self.assertEqual(self.get(12), REQ_LOAD)
        self.assertEqual(self.act(ARG_LUCIA), 1)
        self.assertEqual(self.get(12), REQ_ALT)

    def test_an_unlatched_word_always_claims_the_load(self):
        self.assertEqual(self.act(ARG_JASON), 1)
        self.assertEqual(self.get(12), REQ_LOAD)

    def test_rows_with_another_request_are_not_claimed(self):
        for arg in (40, 2, 1, 3, 4, 6, 14, 22, 30):
            self.assertEqual(self.act(arg), 0, arg)
        self.assertEqual((self.get(12), self.status()), (0, IDLE))
    # ---- the sampler (.text 0x260c1) --------------------------------------------------------------------
    def test_nothing_is_read_while_idle_on_another_page(self):
        self.set(1, 17)
        self.tick(64)
        self.assertEqual([self.count(k) for k in (0, 1, 2, 3, 4)], [0, 0, 0, 0, 0])

    def test_the_sampler_runs_on_the_three_pages_only(self):
        for page in (136, 138, 141, 0, 17, 20):
            self.assertEqual(self.lib.jl_page_samples(page), 0, page)
        for page in (137, 139, 140):
            self.assertEqual(self.lib.jl_page_samples(page), 1, page)

    def test_while_the_word_is_zero_the_sampler_asks_the_alt_ped_native_on_every_frame(self):
        """0x26110 je takes a 16th frame straight to the native; on any other frame 0x26119 jne lets a zero word through."""
        self.set(1, 139)
        asked = 0
        for frame in (0, 1, 2, 3, 15, 16, 17, 30, 31, 32, 47):
            self.set(0, frame)
            self.tick()
            asked += 1
            self.assertEqual(self.count(0), asked, frame)       # native 0x707c390, 0 slots (the stub refuses any other shape)
        self.assertEqual(self.count(1), 0)                      # a zero handle resolves nothing (.text 0x5bae8)
        self.assertEqual(self.get(8), 0)

    def test_with_a_word_the_sampler_asks_only_on_a_16th_frame(self):
        self.alt(LUCIA[1], LUCIA[0])
        self.set(1, 139)
        for frame in range(0, 49):
            self.set(0, frame)
            self.tick()
            self.assertEqual(self.count(0), 1 + frame // 16, frame)   # frames 16, 32 and 48 ask again, no other
        self.assertEqual(self.get(8) & 0xffffffff, LUCIA[0])

    def test_a_zero_alt_handle_leaves_the_word_zero_and_is_sampled_again(self):
        self.set(1, 139)
        self.frame(3)
        self.assertEqual((self.count(0), self.get(8)), (3, 0))

    def test_the_word_is_the_name_hash_of_the_alt_ped_info(self):
        self.alt(LUCIA[1], LUCIA[0])
        self.set(1, 139)
        self.set(0, 0)
        self.tick()
        self.assertEqual(self.count(0), 1)
        self.assertEqual(self.count(1), 1)                         # FUN_0015bae8: handle -> object
        self.assertEqual(self.get(8) & 0xffffffff, LUCIA[0])
        self.assertEqual((self.count(2), self.count(3)), (1, 1))   # object + 0x20 (64-bit), then the dword at info + 0x68
        self.assertEqual(self.last_read(), 0x300000 + 1 * 0x1000 + 0x68)
    def test_the_word_follows_the_alt_ped(self):
        """The 16th-frame sample runs whatever the word holds (0x26110 je lands before the word is read), so once
        the alt ped changes model the Jason and Lucia rows claim the other request within 16 frames."""
        self.alt(LUCIA[1], JASON[0])                                # the alt ped is model row 1
        self.set(1, 139)
        self.set(0, 0)
        self.tick()
        self.assertEqual(self.get(8) & 0xffffffff, JASON[0])
        self.assertEqual((self.act(ARG_JASON), self.get(12)), (1, REQ_LOAD))   # row 0 is not the alt ped: on the player
        self.set(12, 0)
        self.assertEqual((self.act(ARG_LUCIA), self.get(12)), (1, REQ_ALT))    # row 1 is: on the alt ped
        self.set(12, 0)
        self.alt(LUCIA[1], LUCIA[0])                                # the alt ped is model row 0 now
        for frame in range(1, 16):
            self.set(0, frame)
            self.tick()
            self.assertEqual(self.get(8) & 0xffffffff, JASON[0], frame)   # not a 16th frame: the old word stays
        self.assertEqual((self.act(ARG_JASON), self.get(12)), (1, REQ_LOAD))
        self.set(12, 0)
        self.set(0, 16)
        self.tick()
        self.assertEqual((self.count(0), self.get(8) & 0xffffffff), (2, LUCIA[0]))
        self.assertEqual((self.act(ARG_JASON), self.get(12)), (1, REQ_ALT))  # row 0: the slot goes on the alt ped
        self.set(12, 0)
        self.assertEqual((self.act(ARG_LUCIA), self.get(12)), (1, REQ_LOAD))

    def test_an_alt_object_without_object_keeps_sampling(self):
        self.lib.stub_ped(1, ALT[0], ALT[1])                        # no object behind the handle
        self.set(1, 140)
        self.frame(3)
        self.assertEqual((self.count(0), self.count(1), self.get(8)), (3, 3, 0))
        self.assertEqual(self.count(2), 0)                          # no object: nothing is read through it

    def test_an_unreadable_info_pointer_is_not_read_through(self):
        self.lib.stub_object(1, ALT[0], ALT[1])
        self.lib.stub_ped(1, ALT[0], ALT[1])
        self.set(1, 139)
        for bad in (0, 0xfff8, 0x10001, 0x800000000000, 0x800000000008, 0xFFFFFFFFFFFFFFFF):
            self.lib.stub_info_word(1, bad)
            self.frame(1)
            self.assertEqual(self.get(8), 0, hex(bad))
        self.assertEqual(self.count(3), 0)                          # the dword at + 0x68 is never touched

    def test_a_sample_that_cannot_read_the_alt_info_clears_the_word_again(self):
        """r14d stays 0 when the info pointer fails the test and 0x26178 stores it either way: the word is not kept."""
        self.alt(LUCIA[1], LUCIA[0])
        self.set(1, 139)
        self.set(0, 0)
        self.tick()
        self.assertEqual(self.get(8) & 0xffffffff, LUCIA[0])
        self.lib.stub_info_word(1, 0x10001)                          # the info pointer turns unreadable
        for frame in range(1, 16):
            self.set(0, frame)
            self.tick()
            self.assertEqual(self.get(8) & 0xffffffff, LUCIA[0], frame)   # not a 16th frame: nothing is asked
        self.set(0, 16)
        self.tick()
        self.assertEqual((self.count(0), self.get(8), self.count(3)), (2, 0, 1))   # the 16th frame stores r14d = 0

    def test_the_edge_pointers_of_the_test(self):
        for good in (0x10000, 0x10008, 0x800000000000 - 8):
            self.assertEqual(self.lib.jl_pointer_ok(good), 1, hex(good))
        for bad in (0, 1, 0xffff, 0x10001, 0x10004, 0x10007, 0x800000000000, 0xFFFFFFFFFFFFFFF8, (1 << 64) - 1):
            self.assertEqual(self.lib.jl_pointer_ok(bad), 0, hex(bad))

    def test_the_info_pointer_at_the_low_edge_is_read(self):
        self.lib.stub_object(1, ALT[0], ALT[1])
        self.lib.stub_ped(1, ALT[0], ALT[1])
        self.lib.stub_word(0x200000 + 0x1000 + 0x20, 0x10000)
        self.lib.stub_word(0x10000 + 0x68, LUCIA[0])
        self.set(1, 139)
        self.set(0, 0)
        self.tick()
        self.assertEqual(self.get(8) & 0xffffffff, LUCIA[0])

    # ---- slot and code of the gate (.text 0x1a35..0x1aa8) ----------------------------------------------
    def test_slot_and_code_of_every_request(self):
        slot_of, code_of = self.lib.jl_slot_of, self.lib.jl_code_of
        for request in range(0, 64):
            want_slot = UNDO_SLOT if request == 5 else (SLOT_BOTH if 16 <= request <= 19 else 6)  # slider 7
            want_code = (REQ_LOAD if request == 16 else REQ_ALT) if want_slot == SLOT_BOTH else request
            self.assertEqual((slot_of(request, 7), code_of(request, want_slot)), (want_slot, want_code), request)
        self.assertEqual(slot_of(2, 1), 0)                          # slider 1..20 -> slot 0..19
        self.assertEqual(slot_of(2, 20), 19)
        self.assertEqual(code_of(REQ_LOAD, 0), REQ_LOAD)
        self.assertEqual(code_of(REQ_ALT, 19), REQ_ALT)

    def test_slot_emptiness_reads_the_count_word_of_slots_0_to_20(self):
        """0x21f37 / 0x22370 read record + 0xa of slots 0..20; 21 has no record in this port, as have all other numbers."""
        empty = self.lib.jl_slot_empty
        self.assertEqual([empty(s) for s in range(-2, 23)], [1] * 25)
        for slot in range(0, 21):
            self.lib.stub_slot(slot, LUCIA[1], 3, 2)
            self.assertEqual(empty(slot), 0, slot)
            self.lib.stub_slot(slot, LUCIA[1], 3, 0)                 # items without a count read as empty
            self.assertEqual(empty(slot), 1, slot)
            self.lib.stub_slot(slot, LUCIA[1], 0, 0)

    def test_any_of_the_four_words_is_busy(self):
        busy = self.lib.jl_busy
        self.assertEqual(busy(0, 0, 0, 0), 0)
        for k in range(4):
            words = [0, 0, 0, 0]
            words[k] = 1
            self.assertEqual(busy(*words), 1, k)
            words[k] = -1
            self.assertEqual(busy(*words), 1, k)

    def test_the_argument_the_machine_starts_with(self):
        wear_arg = self.lib.jl_wear_arg
        self.assertEqual(wear_arg(REQ_LOAD, 6, -2), 6)              # request 2: the slot
        self.assertEqual(wear_arg(4, 6, -2), -1)                    # Naked
        self.assertEqual(wear_arg(15, 6, -2), -6)
        self.assertEqual(wear_arg(14, 6, -2), -5)                   # Remove tattoos
        self.assertEqual(wear_arg(6, 6, -2), -2)                    # Random outfit: r14 of .text 0x1989
        for code in (1, 3, 5, 7, 8, 9, 10, 11, 12, 13, REQ_LOAD):
            self.assertEqual(wear_arg(code, 6, -2), 6, code)

    # ---- the request gate (.text 0x1a21) ----------------------------------------------------------------
    def test_an_idle_tick_makes_no_call(self):
        self.hooks(1, 1, 1)
        self.tick(40)
        self.assertEqual([self.count(k) for k in range(8)], [0] * 8)

    def test_an_idle_tick_during_a_model_change_plays_nothing(self):
        """0x1a51: test %r13d,%r13d; je 0x1c63. Without a request the busy words of 0x1abf..0x1ae1 are never read."""
        self.hooks(1, 1, 1)
        for what in (3, 4, 5):
            self.set(what, 1)
        self.tick(10)
        self.assertEqual([self.count(k) for k in range(8)], [0] * 8)
        self.assertEqual((self.status(), self.get(14)), (IDLE, 0))

    def test_a_pending_presets_file_job_keeps_the_request_waiting(self):
        self.hooks(1, 1, 1)
        self.set(2, 1)
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick(5)
        self.assertEqual((self.get(12), self.count(4), self.count(5)), (REQ_LOAD, 0, 0))
        self.set(2, 0)
        self.tick()
        self.assertEqual((self.get(12), self.status()), (0, EMPTY_SLOT))   # the port's slots are empty

    def test_without_the_wear_hook_every_request_ends_in_the_refusal_sound(self):
        """Port guard: the wardrobe engine is not ported, so nothing may change the player's model."""
        self.player(LUCIA[1])
        self.lib.stub_slot(0, JASON[1], 0, 7)
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.get(12), self.status(), self.get(14), self.count(4)), (0, UNBOUND, 0, 1))
        self.assertEqual((self.count(5), self.count(6), self.get(5), self.get(6)), (0, 0, 0, 0))

    def test_a_running_model_or_outfit_change_refuses_the_request(self):
        self.hooks(1, 1, 1)
        self.lib.stub_slot(0, LUCIA[1], 0, 7)
        refused = 0
        for what in (3, 4, 5):                                      # model state, wear state, model request
            for value in (1, -1):
                self.set(what, value)
                self.assertEqual(self.act(ARG_JASON), 1)
                self.tick()
                refused += 1
                self.assertEqual((self.status(), self.get(12), self.count(4), refused), (REFUSED_BUSY, 0, refused, refused), (what, value))
                self.assertEqual((self.count(5), self.get(14)), (0, 0))
                self.set(what, 0)
        self.assertEqual(self.count(5), 0)
    def test_a_slot_above_21_is_refused_even_when_idle(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.set(7, 7)
        self.set(12, 22)                                          # request 22 of another row: slot 6
        self.tick()
        self.assertEqual((self.status(), self.count(4)), (IDLE, 0))   # not refused, but not this module's request either
        self.set(7, 24)                                           # a stray slider value: slot 23 (.text 0x1aba)
        self.set(12, 2)
        self.tick()
        self.assertEqual((self.status(), self.get(12), self.count(4), self.count(5)), (REFUSED_BUSY, 0, 1, 0))
    def test_a_slot_below_zero_is_refused_before_any_record(self):
        """0x1aba: cmpl $0x15, %ebx; ja is unsigned, so the -1 of a slider at 0 is refused like a slot above 21."""
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, LUCIA[1], 0, 7)
        self.set(7, 0)
        self.assertEqual((self.act(ARG_JASON), self.get(12)), (1, REQ_LOAD))
        self.tick()
        self.assertEqual((self.status(), self.get(12), self.get(14), self.count(4), self.count(5), self.count(6)),
                         (REFUSED_BUSY, 0, 0, 1, 0, 0))
        self.set(8, LUCIA[0])                                   # row 0: the Jason row claims request 12
        self.assertEqual((self.act(ARG_JASON), self.get(12)), (1, REQ_ALT))
        self.tick()
        self.assertEqual((self.status(), self.count(4), self.count(5)), (REFUSED_BUSY, 2, 0))

    def test_no_player_ped_refuses_the_request(self):
        self.hooks(1, 1, 1)
        self.set(9, 0)
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.status(), self.count(4), self.count(5)), (REFUSED_PLAYER, 1, 0))

    def test_requests_of_other_rows_are_left_alone(self):
        self.hooks(1, 1, 1)
        for request in (1, 3, 4, 6, 14, 22):
            self.set(12, request)                                 # v0.6 lets every action-52 argument through
            self.tick()
            self.assertEqual((self.get(12), self.get(14), self.count(4), self.count(5)), (0, 0, 0, 0), request)
    def test_a_request_waits_while_the_machine_runs(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, LUCIA[1], 0, 7)
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.get(14), self.status()), (2, WEAR))
        self.assertEqual(self.act(ARG_LUCIA), 1)
        self.tick(4)
        self.assertEqual((self.get(12), self.get(14), self.get(16)), (REQ_LOAD, 2, 4))   # pending behind the running wear state
        self.tick(6)
        self.assertEqual((self.count(5), self.get(14), self.status()), (1, 0, DONE))      # machine frame 10 wore the first slot
        self.assertEqual(self.get(12), REQ_LOAD)                                          # that frame had no room for the dispatch
        self.tick()
        self.assertEqual((self.get(12), self.get(14), self.get(16), self.status()), (0, 2, 0, WEAR))
    # ---- request 2: load on the player (.text 0x21f14, 0x2334b, 0x184b, 0x18ea) ----------------------
    def test_an_empty_slot_is_refused_before_the_undo_snapshot(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.status(), self.count(4), self.count(6), self.count(5)), (EMPTY_SLOT, 1, 0, 0))
        self.lib.stub_slot(0, LUCIA[1], 5, 0)                       # items without a count read as empty (+ 0xa)
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual(self.status(), EMPTY_SLOT)

    def test_the_slider_selects_the_slot(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(5, LUCIA[1], 0, 3)
        self.set(7, 6)
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual(self.status(), WEAR)
        self.tick(10)
        self.assertEqual((self.lib.stub_call_arg(0), self.lib.stub_avail_slot(0)), (5, 5))

    def test_a_fitting_slot_snapshots_the_undo_slot_then_wears_after_ten_frames(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, LUCIA[1], 0, 7)
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.status(), self.get(14), self.get(15), self.get(16)), (WEAR, 2, 0, 0))   # arg = slot, wait = 0
        self.assertEqual((self.count(6), self.lib.stub_undo_slot()), (1, UNDO_SLOT))   # FUN_0016055d(0x14), once
        self.assertEqual((self.count(5), self.get(5)), (0, 0))                          # no Model Changer needed
        self.tick(9)
        self.assertEqual((self.get(16), self.count(5), self.count(7)), (9, 0, 0))      # the first nine frames only count
        self.tick()
        self.assertEqual((self.get(16), self.count(5), self.count(7), self.count(6)), (10, 1, 1, 1))   # frame 10 asks and wears
        self.assertEqual((self.lib.stub_avail_slot(0), self.lib.stub_call_arg(0)), (0, 0))
        self.assertEqual((self.lib.stub_ped_word(1, 0, 0), self.lib.stub_ped_word(1, 0, 1)), PLAYER)   # FUN_0015f24b(slot, player)
        self.assertEqual((self.lib.stub_ped_word(0, 0, 0), self.lib.stub_ped_word(0, 0, 1)), PLAYER)   # FUN_0015f39c(player, slot)
        self.assertEqual((self.status(), self.get(14), self.count(4)), (DONE, 0, 0))
        self.tick(5)
        self.assertEqual((self.count(5), self.count(6), self.count(7)), (1, 1, 1))     # one wear, one snapshot, one question
    def test_a_slot_of_another_model_goes_through_the_model_changer_first(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, ROW350[1], 0, 4)
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.status(), self.get(14), self.get(16)), (MODEL, 1, 0))
        self.assertEqual((self.get(6), self.get(5)), (350, 2))                           # g_mdlIdx / g_mdlReq
        self.assertEqual((self.count(6), self.count(5)), (1, 0))
        self.set(3, 2)                                                                   # the Model Changer is running
        self.tick(200)
        self.assertEqual((self.get(14), self.get(16), self.count(5), self.count(4)), (1, 200, 0, 0))
        self.set(3, 0)
        self.tick()
        self.assertEqual((self.get(14), self.get(16), self.count(4)), (1, 201, 0))       # the request word still holds it
        self.set(5, 0)                                                                   # the Model Changer consumed its request
        self.tick()
        self.assertEqual((self.status(), self.get(14), self.count(5), self.count(4)), (WRONG_MODEL, 0, 0, 1))   # still Lucia (.text 0x1966)
    def test_the_model_changer_path_wears_once_the_player_wears_the_slot_model(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, ROW350[1], 0, 4)
        self.act(ARG_JASON)
        self.tick()
        self.assertEqual((self.get(14), self.get(16)), (1, 0))
        self.set(3, 1)
        self.tick(50)
        self.assertEqual((self.get(16), self.count(7)), (50, 0))
        self.set(3, 0)
        self.lib.stub_look(0, ROW350[1], 0)                                              # the change landed
        self.tick()
        self.assertEqual((self.get(14), self.get(16), self.status(), self.count(7)), (1, 51, MODEL, 0))   # the request word still holds it
        self.set(5, 0)
        self.tick()
        self.assertEqual((self.get(14), self.get(16), self.status(), self.count(7)), (2, 0, WEAR, 0))
        self.tick(10)
        self.assertEqual((self.lib.stub_call_arg(0), self.count(5), self.lib.stub_avail_slot(0)), (0, 1, 0))
        self.assertEqual((self.count(6), self.count(4), self.status()), (1, 0, DONE))
    def test_a_soft_swapped_player_matches_on_the_model_it_plays(self):
        """FUN_001604de: the name hash at info + 0x68 selects the model row, the raw model stays the body."""
        self.player(LUCIA[1], ROW350[0])
        self.assertEqual(self.effective(), ROW350[1])
        self.assertEqual(self.raw(), LUCIA[1])
        self.assertEqual(self.matches(ROW350[1]), 1)
        self.assertEqual(self.matches(LUCIA[1]), 1)                      # FUN_0015f20f also takes the raw model
        self.assertEqual(self.matches(JASON[1]), 0)
        self.assertEqual(self.matches(0), 0)                             # model 0 never matches
        self.hooks(1, 1, 1)
        self.lib.stub_slot(0, ROW350[1], 0, 4)
        self.act(ARG_JASON)
        self.tick()
        self.assertEqual(self.get(14), 2)                                # no Model Changer
    def test_an_unknown_name_hash_falls_back_on_the_raw_model(self):
        self.player(LUCIA[1], 0xdeadbeef)
        self.assertEqual((self.effective(), self.raw()), (LUCIA[1], LUCIA[1]))
    def test_a_ped_without_object_has_no_model(self):
        self.lib.stub_ped(0, PLAYER[0], PLAYER[1])
        self.assertEqual((self.effective(), self.raw()), (0, 0))
        self.assertEqual(self.matches(LUCIA[1]), 0)
        self.assertEqual(self.matches(LUCIA[1], handle=(0, 0)), 0)       # a zero handle resolves nothing
    def test_model_zero_never_matches_even_on_a_ped_without_a_model(self):
        """FUN_0015f20f (.text 0x5f20f): test %rsi,%rsi; je returns 0 before any lookup."""
        self.lib.stub_ped(0, PLAYER[0], PLAYER[1])                  # no object: both models read 0
        self.assertEqual(self.matches(0), 0)
        self.player(LUCIA[1])
        self.assertEqual(self.matches(0), 0)

    def test_a_handle_with_one_zero_word_still_resolves(self):
        """FUN_0015bae8 (.text 0x5bae8): only both words zero return 0; one nonzero word goes to the resolver."""
        self.lib.stub_object(3, 0, PLAYER[1])
        self.lib.stub_look(3, LUCIA[1], 0)
        self.lib.stub_object(4, PLAYER[0], 0)
        self.lib.stub_look(4, JASON[1], 0)
        self.assertEqual((self.raw((0, PLAYER[1])), self.raw((PLAYER[0], 0))), (LUCIA[1], JASON[1]))

    def test_both_protagonist_rows_are_found_by_their_name_hash(self):
        """FUN_001604de walks from row 0 (0x60524 pushq $-0xc, 0x6052e addq $0xc per step): rows 0 and 1 both count."""
        self.player(JASON[1], LUCIA[0])                             # row 0's hash on another body
        self.assertEqual((self.effective(), self.raw()), (LUCIA[1], JASON[1]))
        self.player(LUCIA[1], JASON[0])                             # row 1's hash
        self.assertEqual((self.effective(), self.raw()), (JASON[1], LUCIA[1]))

    def test_the_model_index_is_the_first_row_with_that_model(self):
        index = self.lib.jl_model_index
        self.assertEqual((index(LUCIA[1]), index(JASON[1]), index(ROW350[1])), (0, 1, 350))
        self.assertEqual(index(0), -1)
        self.assertEqual(index(0x0123456789abcdef), -1)

    def test_a_slot_whose_model_is_in_no_row_is_refused_without_a_model_request(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, 0x0123456789abcdef, 0, 2)
        self.act(ARG_JASON)
        self.tick()
        self.assertEqual((self.status(), self.get(14), self.get(5), self.get(6), self.count(4), self.count(6)),
                         (NO_MODEL, 0, 0, 0, 1, 1))

    def test_state_one_without_a_player_ped_is_a_refusal(self):
        """0x1925: FUN_0015c598 first, 0x192c je to 0x1b16, before the model test of 0x1966."""
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, ROW350[1], 0, 4)
        self.act(ARG_JASON)
        self.tick()
        self.assertEqual(self.get(14), 1)
        self.set(5, 0)                                              # the Model Changer consumed its request
        self.set(9, 0)
        self.tick()
        self.assertEqual((self.status(), self.get(14), self.count(4), self.count(5)), (NO_PLAYER, 0, 1, 0))

    def test_state_one_also_waits_for_a_model_state_without_a_request(self):
        """0x1903: orl of the model state and the model request; either one nonzero keeps the state waiting."""
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, ROW350[1], 0, 4)
        self.act(ARG_JASON)
        self.tick()
        self.assertEqual(self.get(14), 1)
        self.set(5, 0)                                              # no request left
        self.set(3, 1)                                              # but the model state still runs
        self.tick(20)
        self.assertEqual((self.get(14), self.get(16), self.count(4)), (1, 20, 0))
        self.set(3, 0)
        self.tick()
        self.assertEqual((self.status(), self.get(14), self.count(4)), (WRONG_MODEL, 0, 1))   # still Lucia (.text 0x1966)

    def test_the_model_wait_ends_after_900_frames(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, ROW350[1], 0, 4)
        self.act(ARG_JASON)
        self.tick()
        self.assertEqual(self.get(14), 1)
        self.set(5, 2)
        self.tick(900)
        self.assertEqual((self.get(14), self.get(16), self.count(4)), (1, 900, 0))
        self.tick()
        self.assertEqual((self.status(), self.get(14), self.count(4)), (TIMEOUT, 0, 1))
        self.assertEqual(self.count(5), 0)

    def test_a_vanished_player_inside_the_machine_is_a_refusal(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, LUCIA[1], 0, 7)
        self.act(ARG_JASON)
        self.tick(10)
        self.assertEqual((self.get(14), self.get(16)), (2, 9))
        self.set(9, 0)
        self.tick()                                                                      # machine frame 10: no player, no item wait
        self.assertEqual((self.status(), self.get(14), self.count(5), self.count(7)), (NO_PLAYER, 0, 0, 0))
        self.assertEqual(self.count(4), 1)                                               # FUN_0015f39c is never reached without a player
    def test_the_wear_state_waits_for_the_slot_items_up_to_300_frames(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, LUCIA[1], 0, 7)
        self.set(11, 0)                                         # FUN_0015f24b says "not on the ped yet"
        self.act(ARG_JASON)
        self.tick(11)
        self.assertEqual((self.get(16), self.count(7), self.count(5)), (10, 1, 0))
        self.tick(288)
        self.assertEqual((self.get(16), self.count(5)), (298, 0))
        self.tick()
        self.assertEqual((self.get(16), self.count(5), self.count(7)), (299, 0, 290))   # frame 299 still asks (.text 0x1862: above 299)
        self.tick()
        self.assertEqual((self.count(5), self.get(14)), (1, 0))                         # frame 300 wears anyway
        self.assertEqual((self.status(), self.count(7)), (DONE, 290))
    def test_a_negative_argument_in_the_wear_state_does_not_wait_for_items(self):
        """0x1869: cmpl $0, 0x136554; js 0x18a6. Only request 2 arrives here from these rows (arg = the slot); the
        negative arguments belong to the Naked / Random / Tattoo rows, so the branch is entered on its own."""
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.set(11, 0)                                             # FUN_0015f24b would say "not on the ped yet"
        self.set(18, 2)                                             # the wear state
        self.set(17, -1)                                            # the argument of the Naked request
        self.tick(9)
        self.assertEqual((self.count(5), self.count(7), self.get(16)), (0, 0, 9))
        self.tick()                                                 # machine frame 10
        self.assertEqual((self.count(5), self.count(7), self.lib.stub_call_arg(0), self.status()), (1, 0, -1, DONE))

    def test_without_an_availability_hook_the_wear_state_does_not_wait(self):
        self.hooks(1, 1, 0)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, LUCIA[1], 0, 7)
        self.act(ARG_JASON)
        self.tick(11)
        self.assertEqual(self.count(5), 1)

    def test_a_refusing_wear_hook_is_a_refusal(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, LUCIA[1], 0, 7)
        self.set(10, 0)
        self.act(ARG_JASON)
        self.tick(12)
        self.assertEqual((self.status(), self.get(14), self.count(4), self.count(5)), (WEAR_REFUSED, 0, 1, 1))

    def test_the_undo_hook_is_optional(self):
        self.hooks(1, 0, 1)
        self.player(LUCIA[1])
        self.lib.stub_slot(0, LUCIA[1], 0, 7)
        self.act(ARG_JASON)
        self.tick(12)
        self.assertEqual((self.count(6), self.count(5), self.status()), (0, 1, DONE))

    def test_the_sampler_survives_a_frame_counter_wrap(self):
        self.alt(LUCIA[1], LUCIA[0])                                # a nonzero word that every sample confirms
        self.set(1, 139)
        asked = 0
        for frame, due in ((0x7ffffff0, 1), (0x7fffffff, 0), (-0x80000000, 1), (-0x7fffffff, 0), (-0x80000000 + 16, 1)):
            asked += due
            self.set(0, frame)
            self.tick()
            self.assertEqual(self.count(0), asked, frame)                                # testl $0xf on the frame word, unsigned
            self.assertEqual(self.get(8) & 0xffffffff, LUCIA[0])
    # ---- request 12: the alt ped (.text 0x22197) --------------------------------------------------------
    def test_request_12_dresses_the_alt_ped_without_a_model_change_or_undo_snapshot(self):
        self.hooks(1, 1, 1)
        self.alt(JASON[1])
        self.player(LUCIA[1])
        self.lib.stub_slot(0, JASON[1], 0, 5)
        self.set(8, LUCIA[0])
        self.assertEqual(self.act(ARG_JASON), 1)
        self.assertEqual(self.get(12), REQ_ALT)
        self.tick()
        self.assertEqual((self.status(), self.get(14)), (WEAR_ALT, 0))
        self.assertEqual((self.count(0), self.count(5), self.count(6)), (1, 1, 0))
        self.assertEqual((self.lib.stub_ped_word(0, 0, 0), self.lib.stub_ped_word(0, 0, 1), self.lib.stub_call_arg(0)),
                         (ALT[0], ALT[1], 0))                            # FUN_0015f39c(alt ped, slot)
        self.assertEqual((self.count(4), self.get(5), self.get(6)), (0, 0, 0))

    def test_request_12_needs_a_filled_slot_an_object_and_the_slots_model(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.set(8, LUCIA[0])
        self.alt(JASON[1])
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.status(), self.count(5), self.count(4)), (EMPTY_SLOT, 0, 1))         # .text 0x22370
        self.lib.stub_slot(0, JASON[1], 0, 5)
        self.lib.stub_ped(1, 0x5555, 0x6666)                                           # a handle with no object behind it
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.status(), self.count(5), self.count(4)), (NO_ALT, 0, 2))              # .text 0x22385
        self.alt(LUCIA[1])                                                             # the ped wears another model
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.status(), self.count(5), self.count(4)), (MODEL_MISMATCH, 0, 3))      # .text 0x2239f
        self.alt(0x1234, JASON[0])                                                     # soft-swapped: it plays Jason
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.status(), self.count(5), self.count(4)), (WEAR_ALT, 1, 3))
    def test_an_empty_slot_is_reported_before_a_missing_alt_object(self):
        """0x22370 (the slot's count) comes before 0x22385 (the object behind the alt handle)."""
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.set(8, LUCIA[0])
        self.lib.stub_ped(1, 0x5555, 0x6666)                        # a handle with no object behind it, and no filled slot
        self.assertEqual(self.act(ARG_JASON), 1)
        self.tick()
        self.assertEqual((self.status(), self.count(5), self.count(0)), (EMPTY_SLOT, 0, 1))

    def test_request_12_with_a_refusing_wear_hook(self):
        self.hooks(1, 1, 1)
        self.player(LUCIA[1])
        self.alt(JASON[1])
        self.lib.stub_slot(0, JASON[1], 0, 5)
        self.set(10, 0)
        self.set(12, REQ_ALT)                                     # the same request from another row
        self.tick()
        self.assertEqual((self.status(), self.get(14), self.count(4)), (WEAR_REFUSED, 0, 1))
    def test_request_12_is_refused_while_a_change_runs_or_without_a_player(self):
        self.hooks(1, 1, 1)
        self.alt(JASON[1])
        self.lib.stub_slot(0, JASON[1], 0, 5)
        self.set(8, LUCIA[0])
        self.assertEqual(self.act(ARG_JASON), 1)
        self.set(4, 1)
        self.tick()
        self.assertEqual((self.status(), self.count(5)), (REFUSED_BUSY, 0))
        self.set(4, 0)
        self.assertEqual(self.act(ARG_JASON), 1)
        self.set(9, 0)
        self.tick()
        self.assertEqual((self.status(), self.count(5), self.count(0)), (REFUSED_PLAYER, 0, 0))   # .text 0x6663 comes first

    # ---- the v0.6 binary --------------------------------------------------------------------------------
    @classmethod
    def elf(cls):
        return pathlib.Path(ev.ELF).read_bytes()

    def rip_target(self, data, site, insn_len):
        """absolute address of the disp32 of the rip-relative instruction at `site`"""
        disp = struct.unpack('<i', ev.elf_bytes(data, site + insn_len - 4, 4))[0]
        return site + insn_len + disp

    def disp_target(self, data, site, disp_at, insn_len):
        """absolute address of the disp32 that starts `disp_at` bytes into the instruction at `site`
        (an instruction with a trailing immediate: cmp/test $imm, disp32(%rip) and movl $imm, disp32(%rip))"""
        disp = struct.unpack('<i', ev.elf_bytes(data, site + disp_at, 4))[0]
        return site + insn_len + disp

    def imm32(self, data, site):
        return struct.unpack('<I', ev.elf_bytes(data, site, 4))[0]

    def call_target(self, data, site):
        """target of the near call or jump (e8/e9 rel32) at `site`"""
        rel = struct.unpack('<i', ev.elf_bytes(data, site + 1, 4))[0]
        return site + 5 + rel

    def jcc_target(self, data, site):
        """target of the conditional jump at `site`: two bytes with a rel8, six bytes with a rel32"""
        if ev.elf_bytes(data, site, 1)[0] == 0x0f:
            return site + 6 + struct.unpack('<i', ev.elf_bytes(data, site + 2, 4))[0]
        return site + 2 + struct.unpack('<b', ev.elf_bytes(data, site + 1, 1))[0]

    def test_the_handler_address_is_the_v06_immediate_plus_the_bias(self):
        data = self.elf()
        for site in (0x26122, 0x222d3):                          # the sampler and request 12
            self.assertEqual(ev.immediate(data, site, 'edi') + 0x400000, ALT_PED)
        self.assertEqual(ev.elf_bytes(data, 0x26127, 2).hex(), '31f6')   # xorl %esi,%esi
        self.assertEqual(ev.elf_bytes(data, 0x26129, 2).hex(), '31d2')   # xorl %edx,%edx: zero slots
        self.assertEqual(ev.elf_bytes(data, 0x222d8, 4).hex(), '31f631d2')
        for site in (0x26134, 0x222df):
            self.assertEqual(self.call_target(data, site), 0x5b9cf)      # the dispatcher
        # the handle resolver: naked call, no bias (.text 0x5baf5)
        self.assertEqual(ev.immediate(data, 0x5baf5, 'eax'), FROM_HANDLE)
        self.assertEqual(ev.elf_bytes(data, 0x5bafa, 2).hex(), 'ffe0')   # jmpq *%rax
        self.assertEqual((self.call_target(data, 0x2613c), self.call_target(data, 0x22385), self.call_target(data, 0x604e7),
                          self.call_target(data, 0x5ce03)), (0x5bae8,) * 4)

    def test_the_claim_and_the_predicate(self):
        data = self.elf()
        b = lambda site, n: ev.elf_bytes(data, site, n).hex()  # noqa: E731
        self.assertEqual([b(0xab926, 3), b(0xab929, 3), b(0xab92c, 3)], ['8b4304', '8d78ec', '83ff02'])
        self.assertEqual(b(0xab929, 3), '8d78ec')               # leal -0x14(%rax), %edi: the row is arg - 20
        self.assertEqual(self.jcc_target(data, 0xab92f), 0xabf36)   # (arg - 20) >= 2 -> the flag row or the pass-through
        self.assertEqual(self.call_target(data, 0xab935), 0xac907)
        self.assertEqual([b(0xab93c, 2), b(0xab93f, 2), b(0xab942, 3)], ['6a02', '6a0c', '0f44c1'])   # 2, 12, cmovel
        self.assertEqual(b(0xabf36, 3), '83f828')               # cmpl $0x28, %eax: the flag row
        self.assertEqual(self.jcc_target(data, 0xabf39), 0xabf4a)   # arg != 40 -> request = arg
        self.assertEqual((self.disp_target(data, 0xabf3b, 2, 10), self.imm32(data, 0xabf41)), (0x188e40, 1))   # movl $1, flag
        self.assertEqual(self.disp_target(data, 0xabf4a, 2, 6), 0x139630)                                  # the request mailbox
        self.assertEqual((self.disp_target(data, 0x1a21, 2, 7), self.disp_target(data, 0x1a67, 2, 10)), (0x139630, 0x139630))
        # FUN_001ac907: word 0x1289c4, table 0xea750, stride 12, the dword at + 8
        self.assertEqual((self.disp_target(data, 0xac907, 2, 7), self.disp_target(data, 0xac91a, 2, 6)), (0x1289c4, 0x1289c4))
        self.assertEqual(b(0xac92e, 2), '31c0')                 # a zero word returns 0
        self.assertEqual(self.jcc_target(data, 0xac90e), 0xac92e)
        self.assertEqual(self.disp_target(data, 0xac913, 3, 7), 0xea750)
        self.assertEqual([b(0xac910, 3), b(0xac920, 4), b(0xac926, 4), b(0xac92a, 3)],
                         ['4863c7', '486bd00c', '3b4c3208', '0f94c0'])
    def test_the_sampler(self):
        data = self.elf()
        b = lambda site, n: ev.elf_bytes(data, site, n).hex()  # noqa: E731
        self.assertEqual(self.call_target(data, 0x466), 0x260c1)          # once per frame function run
        self.assertEqual([self.disp_target(data, s, 2, 6) for s in (0x260e1, 0x260ec, 0x260f9)], [0x128760] * 3)   # the page word
        self.assertEqual([b(0x260e7, 3), b(0x260f2, 5), b(0x260ff, 5)], ['83f83e', '3dc4000000', '3dc5000000'])   # 62, 196, 197
        self.assertEqual([self.jcc_target(data, s) for s in (0x260ea, 0x260f7, 0x26104)], [0x26106, 0x26106, 0x2617f])
        self.assertEqual((b(0x26106, 6), self.disp_target(data, 0x26106, 2, 10), self.imm32(data, 0x2610c)),
                         ('f70538420f00', 0x11a348, 0xf))                # testl $0xf on the frame word
        # two ways into the sample: a 16th frame jumps over the word test (0x26110 je), a zero word falls through it;
        # 0x26119 jne is the only way out, and 0x2611b is the buffer the native answers into
        self.assertEqual((self.jcc_target(data, 0x26110), self.disp_target(data, 0x26112, 2, 7), self.jcc_target(data, 0x26119)),
                         (0x2611b, 0x1289c4, 0x2617f))
        self.assertEqual((ev.elf_bytes(data, 0x26110, 2).hex(), ev.elf_bytes(data, 0x26119, 2).hex()), ('7409', '7564'))
        self.assertEqual(ev.elf_bytes(data, 0x2611b, 7).hex(), '488d9db0feffff')   # leaq -0x150(%rbp), %rbx
        self.assertLess(0x26110, 0x26112)                           # the frame test comes first and skips the word test
        self.assertEqual((ev.elf_bytes(data, 0x2614f, 2).hex(), struct.unpack('<Q', ev.elf_bytes(data, 0x26151, 8))[0]),
                         ('48ba', 0xFFFF800000000000))                      # movabs $-0x800000000000 at 0x2614f
        self.assertEqual([b(0x26141, 5), b(0x2614b, 4), b(0x2615d, 7), b(0x26167, 3), b(0x2616a, 3), b(0x26172, 2), b(0x26174, 4)],
                         ['b900000000', '488b4820', '4881c200000100', '0f92c0', 'f6c107', '7504', '448b7168'])
        self.assertEqual((b(0x2615d, 3), self.imm32(data, 0x26160)), ('4881c2', 0x10000))   # addq $0x10000
        self.assertEqual(self.disp_target(data, 0x26178, 3, 7), 0x1289c4)
    def test_the_gate(self):
        data = self.elf()
        b = lambda site, n: ev.elf_bytes(data, site, n).hex()  # noqa: E731
        self.assertEqual((b(0x1989, 2), b(0x198b, 2), b(0x198d, 2), b(0x198f, 1)), ('6afe', '415e', '6a14', '5b'))   # r14 = -2, rbx = 20
        self.assertEqual([b(0x1a35, 4), b(0x1a3e, 3), b(0x1a41, 2), b(0x1a44, 3), b(0x1a4f, 2)],
                         ['4183fd05', '83e0fc', '6a15', '83f810', 'ffcb'])          # 5, & ~3, 21, 16, slider - 1
        self.assertEqual([self.jcc_target(data, s) for s in (0x1a39, 0x1a47)], [0x1a51, 0x1a51])
        self.assertEqual(self.disp_target(data, 0x1a49, 2, 6), 0x1186a8)           # the Slot slider
        self.assertEqual(struct.unpack('<I', ev.elf_bytes(data, 0x1186a8, 4))[0], 1)   # initial value 1
        self.assertEqual((self.disp_target(data, 0x1a5a, 2, 7), ev.elf_bytes(data, 0x1a60, 1)[0]), (0x136534, 0))   # the presets file job
        self.assertEqual((self.jcc_target(data, 0x1a54), self.jcc_target(data, 0x1a61)), (0x1c63, 0x1c63))
        self.assertEqual([b(0x1a71, 4), b(0x1a75, 2), b(0x1a7b, 2), b(0x1a7e, 4), b(0x1a9c, 3), b(0x1aa8, 4)],
                         ['4183fd10', '6a0c', '6a02', '440f44f8', '83fb15', '450f45fd'])   # 16, 12, 2, cmovel, 21, cmovnel
        self.assertEqual([self.disp_target(data, s, 2, 7) for s in (0x1abf, 0x1ac8, 0x1ad1, 0x1ada)],
                         [0x1288e8, 0x128918, 0x128978, 0x128d60])
        self.assertEqual([ev.elf_bytes(data, s + 6, 1)[0] for s in (0x1abf, 0x1ac8, 0x1ad1, 0x1ada)], [0, 0, 0, 0])   # ... $ 0
        self.assertEqual((b(0x1aba, 3), self.jcc_target(data, 0x1abd)), ('83fb15', 0x1ae7))   # slot above 21: refused
        self.assertEqual(ev.elf_bytes(data, 0x1abd, 1)[0], 0x77)                             # ja, unsigned: -1 is above 21 too
        self.assertEqual([self.jcc_target(data, s) for s in (0x1ac6, 0x1acf, 0x1ad8, 0x1ae1)], [0x1ae7, 0x1ae7, 0x1ae7, 0x664e])
        self.assertEqual(self.disp_target(data, 0x1ae7, 3, 7), 0xe6dfe)
        self.assertEqual(ev.elf_bytes(data, 0xe6dfe, 22), b'outfits req %d refused')
        self.assertEqual((self.disp_target(data, 0x1b16, 2, 7), ev.elf_bytes(data, 0x1b1c, 1)[0]), (0x136550, 0))   # refusal: state 0
        self.assertEqual((b(0x1b1d, 2), self.call_target(data, 0x1b20)), ('6a06', 0x5c645))                 # sound 6
        self.assertEqual(self.disp_target(data, 0x1a9f, 3, 7), 0xe62b8)
        self.assertEqual(ev.elf_bytes(data, 0xe62b8, 24), b'outfits req %d (slot %d,')
    def test_the_route_to_the_jump_table(self):
        data = self.elf()
        self.assertEqual((self.call_target(data, 0x665e), self.jcc_target(data, 0x6665)), (0x5c598, 0x1ae7))   # no player -> refused
        self.assertEqual((ev.elf_bytes(data, 0x666b, 4).hex(), ev.elf_bytes(data, 0x666f, 3).hex(), self.jcc_target(data, 0x6672)),
                         ('418d47f7', '83f801', 0x9337))                                # request - 9 above 1 -> on
        self.assertEqual((ev.elf_bytes(data, 0x9337, 4).hex(), self.jcc_target(data, 0x933b)), ('4183ff0b', 0x14daf))   # 11
        self.assertEqual((ev.elf_bytes(data, 0x14daf, 4).hex(), self.jcc_target(data, 0x14db3)), ('4183ff0d', 0x21ba9))  # 13
        self.assertEqual((self.imm32(data, 0x14dba), ev.elf_bytes(data, 0x14dbe, 4).hex()), (0x2180, '440fa3f8'))   # movl $0x2180; btl
        self.assertEqual([i for i in range(32) if 0x2180 >> i & 1], [7, 8, 13])    # 12 and 2 are not among them
        self.assertEqual(self.jcc_target(data, 0x14dc2), 0x21ba9)
        self.assertEqual((ev.elf_bytes(data, 0x21bab, 4).hex(), ev.elf_bytes(data, 0x21bb4, 3).hex(), self.jcc_target(data, 0x21bb7)),
                         ('418d47e2', '83f803', 0x21efb))                            # (request - 30) above 3 -> the table
        self.assertEqual(ev.elf_bytes(data, 0x21efb, 4).hex(), '418d47ff')         # leal -1: table index = request - 1
        self.assertEqual((ev.elf_bytes(data, 0x21eff, 3).hex(), self.disp_target(data, 0x21f04, 3, 7)), ('83f80b', 0xd4eb4))
        base = 0xd4eb4
        target = lambda i: base + struct.unpack('<i', ev.elf_bytes(data, base + 4 * i, 4))[0]  # noqa: E731
        self.assertEqual([target(i) for i in range(12)], [0x2216f, 0x21f14, 0x22178, 0x21f4e, 0x21f14, 0x21f4e, 0x21f4e,
                                                           0x21f4e, 0x21f4e, 0x21f4e, 0x21f4e, 0x22197])
        self.assertEqual((target(REQ_LOAD - 1), target(REQ_ALT - 1)), (0x21f14, 0x22197))
    def test_request_2_and_the_machine_start(self):
        data = self.elf()
        b = lambda site, n: ev.elf_bytes(data, site, n).hex()  # noqa: E731
        self.assertEqual([self.disp_target(data, s, 3, 7) for s in (0x21f19, 0x21f20)], [0x136d98, 0x136590])
        self.assertEqual([b(0x21f14, 5), b(0x21f27, 4), b(0x21f2b, 3), b(0x21f2e, 5), b(0x21f33, 4), b(0x21f37, 5)],
                         ['488b442440', '48c1e004', '83fb15', '488d440810', '480f45d0', '66837a0a00'])   # * 16 + 0x10, 21, count + 0xa
        self.assertEqual([self.jcc_target(data, s) for s in (0x21f3c, 0x21f48)], [0x1b16, 0x2334b])
        self.assertEqual((b(0x21f42, 2), b(0x21f44, 4), ev.elf_bytes(data, 0x21f47, 1)[0]), ('89d8', '4183ff05', 5))
        self.assertEqual((b(0x21f4e, 2), self.call_target(data, 0x21f51)), ('6a14', 0x6055d))   # the undo snapshot into slot 20
        for site, code, push_site, value in ((0x21f56, 4, 0x2333c, -1), (0x21f60, 15, 0x23340, -6), (0x21f6a, 14, 0x23344, -5)):
            self.assertEqual(ev.elf_bytes(data, site + 3, 1)[0], code)
            self.assertEqual(self.jcc_target(data, site + 4), push_site)
            self.assertEqual(ev.elf_bytes(data, push_site, 2).hex(), '6a%02x' % (value & 0xff))
        self.assertEqual([(b(s, 4), self.jcc_target(data, s + 2)) for s in (0x2333c, 0x23340)],
                         [('6affeb06', 0x23346), ('6afaeb02', 0x23346)])          # pushq $-1 / $-6 ; jmp 0x23346
        self.assertEqual((b(0x23344, 5), self.jcc_target(data, 0x23347)), ('6afb58eb02', 0x2334b))   # pushq $-5 ; popq %rax ; jmp 0x2334b
        self.assertEqual((b(0x21f74, 4), self.jcc_target(data, 0x21f78), b(0x23349, 2), b(0x21f7e, 3), self.call_target(data, 0x21f81)),
                         ('4183ff06', 0x23349, '89d8', '4489f0', 0x2334b))       # 6 -> r14, otherwise ebx
        self.assertEqual([self.disp_target(data, s, 2, n) for s, n in ((0x2334b, 6), (0x23351, 7), (0x23358, 10))],
                         [0x136554, 0x13655c, 0x136550])
        self.assertEqual((self.imm32(data, 0x2335e), self.jcc_target(data, 0x23364)), (2, 0x1c63))   # state 2; a negative arg is done here
        self.assertEqual([self.disp_target(data, s, 3, 7) for s in (0x2336f, 0x23385)], [0x136d98, 0x136590])
        self.assertEqual(self.call_target(data, 0x23398), 0x5f20f)
        self.assertEqual((self.jcc_target(data, 0x2339f), self.jcc_target(data, 0x233b7)), (0x1c63, 0x1b16))
        self.assertEqual(self.disp_target(data, 0x233a8, 3, 7), 0xea750)
        self.assertEqual((self.imm32(data, 0x233b3), b(0x233c5, 4)), (0x680, '4883c20c'))   # 0x680 rows of 12 bytes
        self.assertEqual([self.disp_target(data, s, 2, s_len) for s, s_len in ((0x233cb, 6), (0x233d1, 10), (0x233db, 10))],
                         [0x12897c, 0x128978, 0x136550])
        self.assertEqual((self.imm32(data, 0x233d7), self.imm32(data, 0x233e1)), (2, 1))     # g_mdlReq = 2, state 1
    def test_the_state_machine(self):
        data = self.elf()
        b = lambda site, n: ev.elf_bytes(data, site, n).hex()  # noqa: E731
        self.assertEqual(self.disp_target(data, 0x17be, 2, 6), 0x136550)
        self.assertEqual([self.jcc_target(data, s) for s in (0x17d1, 0x17da, 0x17df)], [0x18ea, 0x184b, 0x1989])
        # state 2
        self.assertEqual([self.disp_target(data, s, 2, 6) for s in (0x184b, 0x1853)], [0x13655c, 0x13655c])
        self.assertEqual((b(0x1859, 3), self.jcc_target(data, 0x185c), self.imm32(data, 0x1863), self.jcc_target(data, 0x1867)),
                         ('83f80a', 0x1c63, 0x12b, 0x18a6))                    # below 10: wait; above 299: wear now
        self.assertEqual((self.disp_target(data, 0x1869, 2, 7), ev.elf_bytes(data, 0x186f, 1)[0], self.jcc_target(data, 0x1870)),
                         (0x136554, 0, 0x18a6))                                 # negative arg: no item wait
        self.assertEqual((self.call_target(data, 0x1882), self.jcc_target(data, 0x1889)), (0x5c598, 0x18a6))
        self.assertEqual((self.disp_target(data, 0x188b, 2, 6), self.call_target(data, 0x1899), self.jcc_target(data, 0x18a0)),
                         (0x136554, 0x5f24b, 0x1c63))                           # not on the ped yet: keep waiting
        self.assertEqual([self.jcc_target(data, s) for s in (0x18c4, 0x18df)], [0x1b16, 0x1b16])
        self.assertEqual((self.disp_target(data, 0x18a6, 2, 7), self.disp_target(data, 0x18ca, 2, 6), self.call_target(data, 0x18d8)),
                         (0x136550, 0x136554, 0x5f39c))                         # state 0, FUN_0015f39c(player, arg)
        # state 1
        self.assertEqual((self.disp_target(data, 0x18f2, 2, 6), self.imm32(data, 0x18f9), self.jcc_target(data, 0x18fd)),
                         (0x13655c, 0x384, 0x1b16))                            # 900 frames
        self.assertEqual([self.disp_target(data, s, 2, s_len) for s, s_len in ((0x1903, 6), (0x1909, 6))], [0x1288e8, 0x128978])
        self.assertEqual((self.jcc_target(data, 0x190f), self.jcc_target(data, 0x192c)), (0x1c63, 0x1b16))
        self.assertEqual(self.disp_target(data, 0x1932, 3, 7), 0x136554)
        self.assertEqual((b(0x194f, 4), self.disp_target(data, 0x1953, 3, 7), b(0x195a, 5)), ('4883f815', 0x136d98, '488d440110'))
        self.assertEqual((self.call_target(data, 0x1966), self.jcc_target(data, 0x196d)), (0x5f20f, 0x1b16))
        self.assertEqual((self.disp_target(data, 0x1973, 2, 10), self.imm32(data, 0x1979), self.disp_target(data, 0x197d, 2, 7)),
                         (0x136550, 2, 0x13655c))
    def test_request_12(self):
        data = self.elf()
        b = lambda site, n: ev.elf_bytes(data, site, n).hex()  # noqa: E731
        self.assertEqual((b(0x22197, 4), self.jcc_target(data, 0x221b7)), ('418d45ef', 0x22268))   # leal -0x11(%r13)
        self.assertEqual((b(0x22268, 3), b(0x2226b, 3)), ('4531f6', '83f002'))          # r14 = 0; xorl $2: request 18 takes another route
        self.assertEqual((b(0x222ba, 3), b(0x222bd, 3), b(0x222c0, 4), b(0x222c4, 3), b(0x222c9, 2), self.jcc_target(data, 0x222c9)),
                         ('83fb15', '0f95c0', '4183fd12', '0f9cc1', '741b', 0x222e6))   # slot != 21, request < 18
        self.assertEqual((b(0x222d3, 5), b(0x222d8, 4), self.call_target(data, 0x222df), self.jcc_target(data, 0x222e4)),
                         ('bf90c3c706', '31f631d2', 0x5b9cf, 0x2231d))            # the alt ped native, zero arguments
        self.assertEqual([self.disp_target(data, s, 3, 7) for s in (0x22322, 0x22329)], [0x136d98, 0x136590])
        self.assertEqual((self.call_target(data, 0x22352), self.disp_target(data, 0x2235a, 3, 7)),
                         (0x604de, 0xdc7d5))                                      # effective model for the message
        self.assertEqual(ev.elf_bytes(data, 0xdc7d5, 24), b'outfits: slot %d (model ')
        self.assertEqual((b(0x22370, 7), self.jcc_target(data, 0x22377), self.call_target(data, 0x22385), self.jcc_target(data, 0x2238d),
                          self.call_target(data, 0x2239f), self.jcc_target(data, 0x223a6), self.call_target(data, 0x223b4)),
                         ('6641837c240a00', 0x1b16, 0x5bae8, 0x1b16, 0x5f20f, 0x1b16, 0x1536e))   # count, object, model, then the engine
        self.assertEqual((b(0x1536e, 2), self.call_target(data, 0x15370)), ('89de', 0x18d8))   # esi = slot, then 0x18d8
        self.assertEqual(self.call_target(data, 0x18d8), 0x5f39c)
    def test_the_model_helpers(self):
        data = self.elf()
        b = lambda site, n: ev.elf_bytes(data, site, n).hex()  # noqa: E731
        # FUN_0015f20f
        self.assertEqual((b(0x5f20f, 3), self.jcc_target(data, 0x5f212)), ('4885f6', 0x5f230))
        self.assertEqual((b(0x5f230, 3), self.call_target(data, 0x5f221), b(0x5f22b, 2), self.call_target(data, 0x5f236), b(0x5f243, 3)),
                         ('31c0c3', 0x604de, '6a01', 0x5cdff, '0f94c0'))          # model 0 -> 0; effective; else raw
        # FUN_001604de
        self.assertEqual((self.call_target(data, 0x604e7), b(0x604f1, 4)), (0x5bae8, '488b4020'))
        self.assertEqual(struct.unpack('<Q', ev.elf_bytes(data, 0x604fb, 8))[0], 0xFFFF800000000000)
        self.assertEqual((b(0x60514, 2), b(0x6051d, 3), self.jcc_target(data, 0x60522), self.disp_target(data, 0x60527, 3, 7),
                          self.imm32(data, 0x60535), b(0x6053b, 4), b(0x60544, 4), self.call_target(data, 0x60558)),
                         ('a807', '8b4068', 0x6054f, 0xea750, 0x4e00, '39440a14', '488b040e', 0x5cdff))
        self.assertEqual((b(0x60507, 7), self.jcc_target(data, 0x6051b), self.jcc_target(data, 0x60539)),
                         ('4881c900000100', 0x6054f, 0x6054f))                   # | 0x10000; unreadable or no row: the raw model
        self.assertEqual((b(0x60524, 2), b(0x6052e, 4)), ('6af4', '488d720c'))    # rdx = -0xc: 0x14(%rdx,%rcx) is row + 8
        self.assertEqual(0x4e00 // 12, MODEL_ROWS)
        # FUN_0015cdff and FUN_0015bae8
        self.assertEqual((b(0x5ce0d, 4), b(0x5ce11, 4)), ('488b4020', '488b4060'))
        self.assertEqual((b(0x5bae8, 4), self.jcc_target(data, 0x5baec), b(0x5baee, 5), self.jcc_target(data, 0x5baf3), b(0x5bafc, 3)),
                         ('48833f00', 0x5baf5, '48837f0800', 0x5bafc, '31c0c3'))   # both handle words zero -> 0
    def test_the_port_model_table_is_the_v06_table(self):
        """FUN_001ac907 reads row 0 and row 1 by position; the Model Changer gets an index into the port's own table."""
        data = self.elf()
        rows = model_rows()
        self.assertEqual(len(rows), MODEL_ROWS)
        raw = ev.elf_bytes(data, 0xea750, 12 * MODEL_ROWS)
        v06 = [struct.unpack_from('<QI', raw, 12 * i)[::-1] for i in range(MODEL_ROWS)]
        port = [(row[2], row[4] | row[5] << 32) for row in rows]
        for i in (0, 1, 350):                                       # the rows this module names are at the same index
            self.assertEqual(port[i], v06[i], 'row %d' % i)
        self.assertEqual((rows[0][2], rows[0][4] | rows[0][5] << 32), LUCIA)    # row 0 = Lucia
        self.assertEqual((rows[1][2], rows[1][4] | rows[1][5] << 32), JASON)    # row 1 = Jason
        self.assertEqual(sorted(port), sorted(v06))                 # the same 1664 (name hash, model id) pairs
        self.assertEqual(len(set(port)), MODEL_ROWS)                # no pair twice: the lookups are unambiguous
        # the 7-byte name table at 0xf8de0 (stride 7, .text 0x61394): protagonist 0 is Lucia, 1 is Jason
        names = ev.elf_bytes(data, 0xf8de0, 21)
        self.assertEqual((names[0:6], names[7:13], names[14:21]), (b'Lucia\0', b'Jason\0', b'player\0'))
        self.assertEqual(ev.elf_bytes(data, 0x61394, 4).hex(), '496bc707')     # imulq $7, %r15, %rax
    def test_the_slot_record_layout_comes_from_the_store_function(self):
        """FUN_00160814 puts the first item index at + 8 and the count at + 0xa."""
        data = self.elf()
        self.assertEqual([ev.elf_bytes(data, s, n).hex() for s, n in ((0x608be, 3), (0x608c6, 4), (0x608ca, 4), (0x608b1, 4))],
                         ['488930', '66897808', '6689500a', '83600c00'])            # model + 0, %di (start) + 8, %dx (count) + 0xa, + 0xc = 0
        self.assertEqual(ev.elf_bytes(data, 0x6082b, 6).hex(), '450fb744091a')       # old count = record + 0x1a - 0x10
        self.assertEqual((self.rip_target(data, 0x6081e, 7), 0x1a - 0x10), (0x136d98, 0xa))   # the store, and 0x1a(%r9,%rcx) is record + 0xa
        self.assertEqual(ev.elf_bytes(data, 0x21f37, 5).hex(), '66837a0a00')         # request 2 tests the word at + 0xa
        self.assertEqual(ev.elf_bytes(data, 0x22370, 7).hex(), '6641837c240a00')     # and so does request 12
        text = (SRC / 'playermodel_effects.h').read_text()
        self.assertRegex(text, r'uint16_t first;\s*\n\s*uint16_t count;')
        self.assertIn('offsetof(PmSlotRecord, count) == 0xa', (SRC / 'outfit_jl.c').read_text())
    def test_the_module_defines_the_native_with_a_verified_v06_site(self):
        text = (SRC / 'outfit_jl.c').read_text()
        self.assertRegex(text, r'#define\s+H_ALT_PED\s+0x707c390u\s*/\*.*v0\.6 0x26122')
        defines = ev.native_defines(text)
        self.assertEqual([(n, v, s) for n, v, s in defines], [('H_ALT_PED', ALT_PED, 0x26122)])
        data = self.elf()
        ev.check_module(self, SRC / 'outfit_jl.c', data)

    def test_the_verify_tool_reports_no_mismatch(self):
        verify = REPO / 'tools' / 'v06_port.py'
        elf = pathlib.Path(ev.ELF)
        out = subprocess.run([sys.executable, str(verify), '--verify', str(SRC / 'outfit_jl.c'), '--elf', str(elf)],
                             capture_output=True, text=True, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(json.loads(out.stdout)['mismatches'], [])
        # the tool really reads the define: an address off by one digit is a mismatch
        with tempfile.TemporaryDirectory() as tmp:
            bad = pathlib.Path(tmp) / 'outfit_jl.c'
            bad.write_text((SRC / 'outfit_jl.c').read_text().replace('0x707c390u', '0x707c391u'))
            out = subprocess.run([sys.executable, str(verify), '--verify', str(bad), '--elf', str(elf)],
                                 capture_output=True, text=True, timeout=120)
            mismatches = json.loads(out.stdout)['mismatches']
            self.assertEqual([(m['define'], m['bron'], m['binary']) for m in mismatches], [('H_ALT_PED', '0x707c391', '0x707c390')])

    def test_cross_compile_is_clean(self):
        clang = pathlib.Path('/opt/homebrew/opt/llvm@23/bin/clang')
        if not clang.exists():
            self.skipTest('clang 23 not on this machine')
        with tempfile.TemporaryDirectory() as tmp:
            obj = pathlib.Path(tmp) / 'outfit_jl.o'
            p = subprocess.run([str(clang), '-I' + str(SRC), '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding', '-fno-builtin',
                                '-nostdlib', '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi', '-mbmi2', '-Wall', '-Wextra',
                                '-Werror', '-DOL_TICK_RPC', '-DOL_VO_RELAY', '-c', str(SRC / 'outfit_jl.c'), '-o', str(obj)],
                               capture_output=True, text=True, timeout=120)
            self.assertEqual((p.returncode, p.stderr), (0, ''), p.stderr)
            self.assertTrue(obj.exists())
            undefined = subprocess.run([str(clang.with_name('llvm-nm')), '-u', str(obj)], capture_output=True, text=True, timeout=60)
            self.assertEqual(sorted(w for w in undefined.stdout.split() if w != 'U'),
                             sorted('fx_call fx_native fx_player fx_read32 fx_read64 fx_sound_fail g_frame g_mdl g_mdlIdx g_mdlReq '
                                    'g_page g_pmSlot g_pmSlots kModels'.split()))


if __name__ == '__main__':
    unittest.main()
