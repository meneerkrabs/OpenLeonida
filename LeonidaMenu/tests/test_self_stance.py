"""Self > Body, look, sound > "Stance" choice 1 "Crouch" (self_stance.c, host only).

v0.6 source: leonida06-menu.elf FUN_0019c202 (.text 0x9c202..0x9c26b, the latch callback), its tail call
FUN_0008ce49 (.text 0x8ce49..0x8cee6, the setter) and FUN_0015bae8 (.text 0x5bae8, Entity -> ped object). The
latch that drives the callback is .text 0x3fcb4..0x3fce1 (choice word 0x182364 == 1, state 0x184340).
Handler addresses of the two naked calls are runtime addresses WITHOUT the 0x400000 dispatcher bias.
This is a host test: it pins what the port does against a scripted fake game. It is not console evidence.
"""
import ctypes as C
import json
import os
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
sys.path.insert(0, str(HERE))
import v06_evidence as ev  # noqa: E402
from self_input import MENU, pad_input

EBOOT = pathlib.Path.home() / '.local/share/gta6-ship/out/game/eboot.elf'

RESOLVE = 0xaccc70      # v0.6 0x5baf5  movl $0xaccc70, %eax; jmpq *%rax
CONTROLLER = 0x411500   # v0.6 0x9c21a  movl $0x411500, %eax; callq *%rax
SETTER = 0x2b2b600      # v0.6 0x8cecd  movl $0x2b2b600, %eax; callq *%rax

# field displacements of the v0.6 instructions
PED_HANDLE, STATE, LINK, DIRTY, FLAGS, ENTRY, TABLE = 0x9c, 0x18, 0x1eb0, 0x48a, 0x54, 0x6628, 0x6630

# fixture addresses (all usable: 8-aligned, 0x10000 <= p < 0x800000000000)
OBJ, CTL, TBL, LNK = 0x20000, 0x30000, 0x40000, 0x50000
HANDLE = 0x00061234

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "self_stance.h"

enum { K_CALL = 1, K_R32, K_R64, K_W8, K_W32 };
typedef struct { int kind; uint64_t addr; uint64_t v[3]; int n; } Ev;
Ev ev_log[64];
int ev_count;

typedef struct { uint64_t addr, val; } Cell;
Cell cells[32];
int cell_count;

uint64_t resolve_result, controller_result;
int setter_flag_seen = -1, setter_calls, handle_align_ok = 1, handle_valid_seen;
uint64_t handle_seen[2], setter_ped[8];
uint64_t after_set_addr, after_set_val; int after_set_enabled;   /* what the setter does to memory */
uint64_t on_w8_addr, on_w8_set_addr, on_w8_set_val; int on_w8_enabled; /* memory change when the link byte is written */
int unexpected_calls;

static void log_ev(int kind, uint64_t addr, int n, const uint64_t* v)
{
	if (ev_count < 64) {
		Ev* e = &ev_log[ev_count++];
		e->kind = kind; e->addr = addr; e->n = n;
		for (int i = 0; i < 3; ++i) e->v[i] = (v && i < n) ? v[i] : 0;
	}
}
static Cell* cell(uint64_t addr, int make)
{
	for (int i = 0; i < cell_count; ++i) if (cells[i].addr == addr) return &cells[i];
	if (!make || cell_count >= 32) return 0;
	cells[cell_count].addr = addr; cells[cell_count].val = 0;
	return &cells[cell_count++];
}
void sc_reset(void)
{
	ev_count = cell_count = 0;
	resolve_result = controller_result = 0;
	setter_flag_seen = -1; setter_calls = 0; handle_align_ok = 1; handle_valid_seen = 0;
	after_set_enabled = on_w8_enabled = 0; unexpected_calls = 0;
	memset(handle_seen, 0, sizeof handle_seen);
}
void sc_put(uint64_t addr, uint64_t val) { cell(addr, 1)->val = val; }
uint64_t sc_get(uint64_t addr) { Cell* c = cell(addr, 0); return c ? c->val : 0xfeedfacefeedfaceull; }
void sc_after_setter(uint64_t addr, uint64_t val) { after_set_addr = addr; after_set_val = val; after_set_enabled = 1; }
void sc_on_link_write(uint64_t watch, uint64_t addr, uint64_t val) { on_w8_addr = watch; on_w8_set_addr = addr; on_w8_set_val = val; on_w8_enabled = 1; }
void sc_run(uint64_t s0, uint64_t s1, int mode)
{
    FxEntity e = {{s0, s1}};
    /* Low-level release tests start with ownership; menu tests acquire it via the latch. */
    SelfCrouchOwner owner = {controller_result, (uint32_t)sc_get(resolve_result + 0x9c)};
    self_stance_crouch(e, mode, &owner);
}

int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
uint64_t fx_read64(uintptr_t a) { uint64_t v = sc_get(a); log_ev(K_R64, a, 0, 0); return v; }
uint32_t fx_read32(uintptr_t a) { uint32_t v = (uint32_t)sc_get(a); log_ev(K_R32, a, 0, 0); return v; }
void fx_write8(uintptr_t a, uint8_t v) {
	uint64_t x = v; log_ev(K_W8, a, 1, &x); sc_put(a, v);
	if (on_w8_enabled && a == on_w8_addr) sc_put(on_w8_set_addr, on_w8_set_val);
}
void fx_write32(uintptr_t a, uint32_t v) { uint64_t x = v; log_ev(K_W32, a, 1, &x); sc_put(a, v); }
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; ++unexpected_calls; }
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	uint64_t v[3] = {0, 0, 0};
	for (int i = 0; i < n && i < 3; ++i) v[i] = args[i];
	if (fn == 0xaccc70u) {
		const uint64_t* h = (const uint64_t*)(uintptr_t)args[0];
		handle_align_ok = (args[0] & 15) == 0;
		handle_seen[0] = h[0]; handle_seen[1] = h[1]; handle_valid_seen = 1;
		log_ev(K_CALL, fn, n, v);
		return resolve_result;
	}
	log_ev(K_CALL, fn, n, v);
	if (fn == 0x411500u) return controller_result;
	if (fn == 0x2b2b600u) {
		if (setter_calls < 8) setter_ped[setter_calls] = handle_seen[0];
		++setter_calls;
		setter_flag_seen = *(const uint8_t*)(uintptr_t)args[2];
		if (after_set_enabled) sc_put(after_set_addr, after_set_val);
		return 0;
	}
	++unexpected_calls;
	return 0;
}
/* Only the game boundary is scripted: table, pad, stance latches and setter are real. */
int in_vehicle, action_mode;
uint64_t player_id;
void sc_next(void) { select_row(111, 1, 1); }
void fx_native(uintptr_t h, const uint64_t* a, int s, uint64_t o[4])
{
    if (o) memset(o, 0, 4 * sizeof(*o));
    if (h == 0x6eeeb50 && s == 3 && o) o[0] = in_vehicle;
    else if (h == 0x70480b0 && s == 2 && o) o[0] = action_mode;
    else if (h == 0x704cdc0 && s == 4) action_mode = a[2];
    else ++unexpected_calls;
}
uint64_t fx_float(float v) { (void)v; return 0; }
uint64_t fx_xy(float x, float y) { (void)x; (void)y; return 0; }
FxVec3 fx_vec3(const uint64_t o[4]) { (void)o; FxVec3 v = {0, 0, 0}; return v; }
int fx_player(FxEntity* o) { *o = (FxEntity){{player_id, 22}}; return player_id != 0; }
int fx_coords(FxEntity e, FxVec3* o) { (void)e; (void)o; return 0; }
int fx_nearby_peds(float r, FxEntity* o, int m) { (void)r; (void)o; (void)m; return 0; }
int fx_nearby_vehicles(float r, FxEntity* o, int m) { (void)r; (void)o; (void)m; return 0; }
void fx_sound_ok(void) {}
void fx_sound_fail(void) {}
"""


class EvStruct(C.Structure):
    _fields_ = [('kind', C.c_int), ('addr', C.c_uint64), ('v', C.c_uint64 * 3), ('n', C.c_int)]


CALL, R32, R64, W8, W32 = 1, 2, 3, 4, 5


class Stance(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        stub = pathlib.Path(cls.tmp.name) / 'stub.c'
        stub.write_text(pad_input() + STUB)
        lib = pathlib.Path(cls.tmp.name) / 'stance.so'
        p = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC), '-shared', '-fPIC',
                            '-D__attribute__(x)=', '-DSELF_EFFECTS_TEST', *MENU, str(SRC / 'self_effects.c'),
                            str(SRC / 'self_stance.c'), str(stub), '-o', str(lib)],
                           capture_output=True, text=True, timeout=60)
        if p.returncode:
            raise AssertionError(p.stderr)
        cls.lib = C.CDLL(str(lib))
        cls.lib.sc_reset.restype = None
        cls.lib.sc_put.argtypes = [C.c_uint64, C.c_uint64]
        cls.lib.sc_get.argtypes = [C.c_uint64]
        cls.lib.sc_get.restype = C.c_uint64
        cls.lib.sc_run.argtypes = [C.c_uint64, C.c_uint64, C.c_int]
        cls.lib.sc_after_setter.argtypes = [C.c_uint64, C.c_uint64]
        cls.lib.sc_on_link_write.argtypes = [C.c_uint64, C.c_uint64, C.c_uint64]
        cls.source = (SRC / 'self_stance.c').read_text()

    def setUp(self):
        self.reset_world()

    def reset_world(self):
        self.lib.sc_reset()
        self.lib.self_effects_reset()
        C.c_uint64.in_dll(self.lib, 'player_id').value = 11
        for name in ('g_selfStance', 'in_vehicle', 'action_mode'):
            self.var(name).value = 0

    def test_menu_crouch_to_action_and_off(self):
        self.world()
        tick = self.lib.self_effects_tick
        self.lib.sc_next()  # Off -> Crouch
        self.var('in_vehicle').value = 1
        tick()
        self.assertEqual(self.var('ev_count').value, 0)
        self.var('in_vehicle').value = 0
        self.lib.sc_after_setter(CTL + STATE, 1)
        tick()
        self.assertEqual(self.var('setter_flag_seen').value, 1)
        self.assertEqual(self.lib.sc_get(CTL + STATE), 1)
        self.assertEqual(self.lib.sc_get(LNK + DIRTY), 1)
        self.assertEqual(self.lib.sc_get(CTL + FLAGS), 0x1234)
        tick()
        self.assertEqual(self.var('setter_calls').value, 1)
        self.lib.sc_next()  # Crouch -> Action mode
        self.lib.sc_after_setter(CTL + STATE, 0)
        tick()
        self.assertEqual(self.var('setter_flag_seen').value, 0)
        self.assertEqual(self.lib.sc_get(CTL + STATE), 0)
        self.assertEqual(self.var('action_mode').value, 1)
        self.lib.sc_next()  # Action mode -> Off
        tick()
        tick()
        self.assertEqual(self.var('setter_calls').value, 2)
        self.assertEqual(self.var('action_mode').value, 0)
        self.assertEqual(self.var('unexpected_calls').value, 0)

    def test_menu_never_releases_an_unowned_controller(self):
        for case in ('missing', 'already-on', 'replacement', 'recycled'):
            with self.subTest(case=case):
                self.reset_world()
                self.world(state=int(case == 'already-on'))
                if case == 'missing':
                    C.c_uint64.in_dll(self.lib, 'controller_result').value = 0
                self.lib.sc_next()
                self.lib.self_effects_tick()
                count = int(case in ('replacement', 'recycled'))
                self.assertEqual(self.var('setter_calls').value, count)
                self.world(state=1, ctl=CTL + 0x10000 if case == 'replacement' else CTL,
                           handle=HANDLE + 1 if case == 'recycled' else HANDLE)
                self.var('in_vehicle').value = 1
                self.lib.self_effects_tick()
                self.assertEqual(self.var('setter_calls').value, count)
                self.assertEqual(self.lib.sc_get(LNK + DIRTY), 0)

    def test_menu_refresh_and_player_change(self):
        self.world()
        tick = self.lib.self_effects_tick
        self.lib.sc_next()
        for _ in range(29):
            tick()
        self.assertEqual(self.var('setter_calls').value, 1)
        tick()
        self.assertEqual(self.var('setter_calls').value, 2)
        C.c_uint64.in_dll(self.lib, 'player_id').value = 33
        tick()
        self.assertEqual(self.var('setter_calls').value, 4)  # old off, new on
        self.assertEqual(list((C.c_uint64 * 8).in_dll(self.lib, 'setter_ped'))[:4], [11, 11, 11, 33])
        self.var('in_vehicle').value = 1
        tick()
        tick()
        self.assertEqual(self.var('setter_calls').value, 5)
        self.assertEqual(self.var('setter_flag_seen').value, 0)

    # ---- fixture helpers ----
    def var(self, name, ctype=C.c_int):
        return ctype.in_dll(self.lib, name)

    def world(self, state=0, entry=7, table=TBL, link=LNK, handle=HANDLE, ctl=CTL, resolve=OBJ):
        put = self.lib.sc_put
        put(OBJ + PED_HANDLE, handle)
        put(ctl + STATE, state)
        put(ctl + ENTRY, entry)
        put(ctl + TABLE, table)
        put(ctl + LINK, link)
        put(link + DIRTY, 0)
        put(ctl + FLAGS, 0x1234)
        self.var('resolve_result', C.c_uint64).value = resolve
        self.var('controller_result', C.c_uint64).value = ctl

    def run_crouch(self, mode, ped=(0x1111, 0x2222)):
        self.lib.sc_run(ped[0], ped[1], mode)
        n = self.var('ev_count').value
        log = (EvStruct * 64).in_dll(self.lib, 'ev_log')
        return [(e.kind, e.addr, list(e.v)[:e.n]) for e in log[:n]]

    # ---- the full path ----
    def test_start_walks_resolver_controller_state_entry_table_link_and_setter_in_v06_order(self):
        self.world(state=0)
        trace = self.run_crouch(1)
        self.assertEqual(trace, [
            (CALL, RESOLVE, [self.handle_ptr()]),        # 0x9c20a FUN_0015bae8 -> game 0xaccc70
            (R32, OBJ + PED_HANDLE, []),                  # 0x9c214 movl 0x9c(%rax), %edi
            (CALL, CONTROLLER, [HANDLE]),                 # 0x9c21f callq *%rax, 1 argument
            (R32, CTL + STATE, []),                       # 0x9c24d cmpl $0, 0x18(%rax): mode != 0
            (R32, CTL + ENTRY, []),                       # 0x8ce5e
            (R64, CTL + TABLE, []),                       # 0x8ce68
            (R32, CTL + STATE, []),                       # 0x8ce95 cmpl 0x18(%rbx), %r14d
            (R64, CTL + LINK, []),                        # 0x8ce9b
            (W8, LNK + DIRTY, [1]),                       # 0x8cebc movb $1, 0x48a(%rcx)
            (R32, CTL + ENTRY, []),                       # 0x8cec3 entry read again
            (CALL, SETTER, [7, TBL, self.flag_ptr()]),    # 0x8cecd..0x8ced2, 3 arguments
            (R32, CTL + STATE, []),                       # 0x8ced4
            (W32, CTL + FLAGS, [0]),                      # 0x8ceda andl $0, 0x54(%rbx)
        ])
        self.assertEqual(self.var('setter_flag_seen').value, 1)

    def handle_ptr(self):
        # the first call carries the ADDRESS of the handle, not its slots; the stub copied the two slots it saw there
        log = (EvStruct * 64).in_dll(self.lib, 'ev_log')
        return log[0].v[0]

    def flag_ptr(self):
        log = (EvStruct * 64).in_dll(self.lib, 'ev_log')
        return next(e.v[2] for e in log[:self.var('ev_count').value] if e.addr == SETTER)

    def test_resolver_gets_the_address_of_both_handle_slots(self):
        self.world()
        self.run_crouch(1, ped=(0xAAAA1111, 0xBBBB2222))
        seen = (C.c_uint64 * 2).in_dll(self.lib, 'handle_seen')
        self.assertEqual((seen[0], seen[1]), (0xAAAA1111, 0xBBBB2222))
        self.assertEqual(self.var('handle_align_ok').value, 1)  # the handle sits 16-aligned like the v0.6 stack object

    def test_zero_handle_makes_no_call_and_no_read(self):
        self.world()
        self.assertEqual(self.run_crouch(1, ped=(0, 0)), [])
        self.assertEqual(self.run_crouch(0, ped=(0, 0)), [])

    def test_a_handle_with_only_slot_one_set_is_still_resolved(self):
        self.world()
        trace = self.run_crouch(1, ped=(0, 5))
        self.assertEqual(trace[0][:2], (CALL, RESOLVE))
        self.assertEqual(self.var('setter_calls').value, 1)

    def test_resolver_answering_zero_stops_before_any_read(self):
        self.world(resolve=0)
        trace = self.run_crouch(1)
        self.assertEqual([t[:2] for t in trace], [(CALL, RESOLVE)])
        self.assertEqual(self.var('setter_calls').value, 0)

    # ---- pointer test of 0x9c225 ----
    def test_controller_pointer_must_be_aligned_and_inside_the_address_space(self):
        for bad in (0, 0x8, 0xfff8, 0x30004, 0x30001, 0x800000000000, 0x800000030000, 0xffff800000030000):
            with self.subTest(controller=hex(bad)):
                self.lib.sc_reset()
                self.world()
                self.var('controller_result', C.c_uint64).value = bad
                trace = self.run_crouch(1)
                self.assertEqual([t[:2] for t in trace], [(CALL, RESOLVE), (R32, OBJ + PED_HANDLE), (CALL, CONTROLLER)])
                self.assertEqual(self.var('setter_calls').value, 0)

    def test_pointer_bounds_are_inclusive_below_and_exclusive_above(self):
        for good in (0x10000, 0x7ffffffffff8):
            with self.subTest(controller=hex(good)):
                self.lib.sc_reset()
                self.world(ctl=good)
                self.run_crouch(1)
                self.assertEqual(self.var('setter_calls').value, 1)

    # ---- the mode word ----
    def test_start_leaves_a_controller_that_is_already_in_the_state(self):
        for mode in (1, 2):
            with self.subTest(mode=mode):
                self.lib.sc_reset()
                self.world(state=1)
                trace = self.run_crouch(mode)
                self.assertEqual(trace[-1][:2], (R32, CTL + STATE))
                self.assertEqual(self.var('setter_calls').value, 0)
                self.assertEqual(len(trace), 4)  # resolver, ped handle, controller, the state read

    def test_start_with_any_nonzero_state_word_is_left_alone(self):
        self.world(state=0x80)
        self.run_crouch(1)
        self.assertEqual(self.var('setter_calls').value, 0)

    def test_release_goes_on_for_every_state_word(self):
        for state in (0, 1, 0x80):
            with self.subTest(state=state):
                self.lib.sc_reset()
                self.world(state=state)
                trace = self.run_crouch(0)
                self.assertNotIn((R32, CTL + STATE), [t[:2] for t in trace[:4]])  # mode 0 skips the 0x9c249 test
                self.assertEqual(self.var('setter_calls').value, 1)
                self.assertEqual(self.var('setter_flag_seen').value, 0)

    def test_refresh_mode_2_is_the_same_as_mode_1(self):
        self.world(state=0)
        a = self.run_crouch(1)
        self.lib.sc_reset()
        self.world(state=0)
        b = self.run_crouch(2)
        norm = lambda t: [(k, a_, [x if x < 0x100000000 else 'ptr' for x in v]) for k, a_, v in t]
        self.assertEqual(norm(a), norm(b))
        self.assertEqual(self.var('setter_flag_seen').value, 1)

    def test_any_nonzero_mode_sets_the_flag_byte_to_exactly_one(self):
        for mode in (1, 2, 5, -1, 0x100):
            with self.subTest(mode=mode):
                self.lib.sc_reset()
                self.world(state=0)
                self.run_crouch(mode)
                self.assertEqual(self.var('setter_flag_seen').value, 1)

    # ---- the setter FUN_0008ce49 ----
    def test_entry_zero_returns_before_the_table_is_read(self):
        self.world(entry=0)
        trace = self.run_crouch(1)
        self.assertEqual(trace[-1][:2], (R32, CTL + ENTRY))
        self.assertNotIn(R64, [t[0] for t in trace])
        self.assertEqual(self.var('setter_calls').value, 0)

    def test_unusable_table_returns_before_the_link_is_touched(self):
        for table in (0, 0x44, 0x7fff, 0x800000000000):
            with self.subTest(table=hex(table)):
                self.lib.sc_reset()
                self.world(table=table)
                trace = self.run_crouch(1)
                self.assertEqual(trace[-1][:2], (R64, CTL + TABLE))
                self.assertEqual(self.var('setter_calls').value, 0)
                self.assertNotIn(W8, [t[0] for t in trace])

    def test_link_byte_is_written_only_when_the_state_differs_and_the_link_is_usable(self):
        # state != on and usable link: byte written (full path test above). Unusable link: no write, setter still called.
        for link in (0, 0x58, 0xff00, 0x800000000000):
            with self.subTest(link=hex(link)):
                self.lib.sc_reset()
                self.world(link=link)
                trace = self.run_crouch(1)
                self.assertNotIn(W8, [t[0] for t in trace])
                self.assertEqual(self.var('setter_calls').value, 1)
                # without the byte write the entry is not read a second time
                self.assertEqual([t[:2] for t in trace].count((R32, CTL + ENTRY)), 1)

    def test_release_of_a_controller_whose_state_already_equals_off_skips_the_link(self):
        self.world(state=0)
        trace = self.run_crouch(0)
        self.assertNotIn(W8, [t[0] for t in trace])
        self.assertNotIn((R64, CTL + LINK), [t[:2] for t in trace])
        self.assertEqual(self.var('setter_calls').value, 1)
        self.assertEqual(self.var('setter_flag_seen').value, 0)
        self.assertEqual([t for t in trace if t[0] == W32], [])  # state == on after the call: +0x54 stays

    def test_release_of_an_active_controller_marks_the_link_and_clears_flags_when_state_stays(self):
        self.world(state=1)
        trace = self.run_crouch(0)
        self.assertIn((W8, LNK + DIRTY, [1]), trace)
        self.assertEqual(trace[-1], (W32, CTL + FLAGS, [0]))

    def test_entry_is_read_again_after_the_link_byte(self):
        self.world(state=0)
        self.lib.sc_on_link_write(LNK + DIRTY, CTL + ENTRY, 0x1_0000_0009)  # the entry changes when the byte is written
        trace = self.run_crouch(1)
        setter = next(t for t in trace if t[1] == SETTER)
        self.assertEqual(setter[2][0], 9)  # edi: the low 32 bits of the entry read AFTER the byte (0x8cec3)

    def test_setter_gets_a_32_bit_entry_the_table_pointer_and_a_byte_pointer(self):
        self.world(entry=0xfedcba98, table=0x40008)
        trace = self.run_crouch(1)
        setter = next(t for t in trace if t[1] == SETTER)
        self.assertEqual(len(setter[2]), 3)
        self.assertEqual(setter[2][:2], [0xfedcba98, 0x40008])

    def test_flags_word_is_cleared_only_when_the_state_still_differs(self):
        self.world(state=0)
        self.lib.sc_after_setter(CTL + STATE, 1)  # the setter took: state == on
        trace = self.run_crouch(1)
        self.assertEqual([t for t in trace if t[0] == W32], [])
        self.assertEqual(self.lib.sc_get(CTL + FLAGS), 0x1234)
        self.lib.sc_reset()
        self.world(state=0)  # setter leaves the state alone: +0x54 is zeroed
        trace = self.run_crouch(1)
        self.assertEqual([t for t in trace if t[0] == W32], [(W32, CTL + FLAGS, [0])])
        self.assertEqual(self.lib.sc_get(CTL + FLAGS), 0)

    def test_no_other_game_access_happens(self):
        self.world()
        self.run_crouch(1)
        self.assertEqual(self.var('unexpected_calls').value, 0)

    # ---- source-level pins ----
    def test_constants_and_sites_in_the_source(self):
        defs = {m[0]: int(m[1], 16) for m in re.findall(r'#define\s+(\w+)\s+0x([0-9a-fA-F]+)u', self.source)}
        self.assertEqual(defs, {'A_ENTITY_FROM_HANDLE': RESOLVE, 'A_CONTROLLER': CONTROLLER, 'A_CROUCH_SET': SETTER,
                                'K_PED_HANDLE': PED_HANDLE, 'K_CTL_STATE': STATE, 'K_CTL_LINK': LINK,
                                'K_LINK_DIRTY': DIRTY, 'K_CTL_FLAGS': FLAGS, 'K_CTL_ENTRY': ENTRY, 'K_CTL_TABLE': TABLE})

    def test_module_calls_the_game_only_through_fx_and_never_through_fx_native(self):
        code = re.sub(r'/\*.*?\*/', '', self.source, flags=re.S)
        self.assertEqual(re.findall(r'#include\s+[<"]([^>"]+)[>"]', code), ['self_stance.h'])
        for banned in ('fx_native', 'natives.h', 'offsets.h', 'nat_call', 'memcpy', 'memset', '(void (*)'):
            self.assertNotIn(banned, code)
        self.assertIn('fx_write8(link + K_LINK_DIRTY, 1)', code)   # movb: one byte, not a wider store
        self.assertNotIn('fx_write16', code)

    def test_every_naked_call_has_no_bias_and_every_define_cites_its_instruction(self):
        for line in self.source.splitlines():
            m = re.match(r'#define (A_\w+) 0x([0-9a-f]+)u', line)
            if m:
                self.assertIn('callq *%rax', line.replace('jmpq *%rax', 'callq *%rax'))
                self.assertRegex(line, r'v0\.6 0x[0-9a-f]+: movl \$0x%s, %%eax' % m[2])

    # ---- evidence from the v0.6 menu-ELF ----
    def elf(self):
        if not ev.ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        return ev.ELF.read_bytes()

    def test_verify_tool_reports_no_mismatch(self):
        if not ev.ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        out = subprocess.run(['python3', str(REPO / 'tools' / 'v06_port.py'), '--verify', str(SRC / 'self_stance.c'),
                              '--elf', str(ev.ELF)], capture_output=True, text=True, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(json.loads(out.stdout)['mismatches'], [])

    def test_the_three_naked_call_immediates_are_runtime_addresses_without_bias(self):
        data = self.elf()
        self.assertEqual(ev.immediate(data, 0x5baf5, 'eax'), RESOLVE)
        self.assertEqual(ev.immediate(data, 0x9c21a, 'eax'), CONTROLLER)
        self.assertEqual(ev.immediate(data, 0x8cecd, 'eax'), SETTER)
        self.assertEqual(ev.elf_bytes(data, 0x5bafa, 2), b'\xff\xe0')   # jmpq *%rax: the resolver is a tail call
        self.assertEqual(ev.elf_bytes(data, 0x9c21f, 2), b'\xff\xd0')   # callq *%rax
        self.assertEqual(ev.elf_bytes(data, 0x8ced2, 2), b'\xff\xd0')   # callq *%rax

    def test_field_displacements_are_the_ones_of_the_cited_instructions(self):
        d = self.elf()
        eb = lambda va, n: ev.elf_bytes(d, va, n)
        u32 = lambda b: struct.unpack('<I', b)[0]
        self.assertEqual(eb(0x9c214, 2), b'\x8b\xb8'); self.assertEqual(u32(eb(0x9c216, 4)), PED_HANDLE)   # movl 0x9c(%rax), %edi
        self.assertEqual(eb(0x9c24d, 4), b'\x83\x78\x18\x00')                                                # cmpl $0, 0x18(%rax)
        self.assertEqual(eb(0x8ce95, 4), b'\x44\x3b\x73\x18')                                                # cmpl 0x18(%rbx), %r14d
        self.assertEqual(eb(0x8ced4, 4), b'\x44\x3b\x73\x18')
        self.assertEqual(eb(0x8ce5e, 2), b'\x8b\xbf'); self.assertEqual(u32(eb(0x8ce60, 4)), ENTRY)         # movl 0x6628(%rdi), %edi
        self.assertEqual(eb(0x8cec3, 2), b'\x8b\xbb'); self.assertEqual(u32(eb(0x8cec5, 4)), ENTRY)         # movl 0x6628(%rbx), %edi
        self.assertEqual(eb(0x8ce68, 3), b'\x48\x8b\xb3'); self.assertEqual(u32(eb(0x8ce6b, 4)), TABLE)     # movq 0x6630(%rbx), %rsi
        self.assertEqual(eb(0x8ce9b, 3), b'\x48\x8b\x8b'); self.assertEqual(u32(eb(0x8ce9e, 4)), LINK)      # movq 0x1eb0(%rbx), %rcx
        self.assertEqual(eb(0x8cebc, 2), b'\xc6\x81'); self.assertEqual(u32(eb(0x8cebe, 4)), DIRTY)         # movb $1, 0x48a(%rcx)
        self.assertEqual(eb(0x8cec2, 1), b'\x01')
        self.assertEqual(eb(0x8ceda, 4), b'\x83\x63\x54\x00')                                                # andl $0, 0x54(%rbx)
        self.assertEqual(eb(0x8ce5a, 4), b'\x44\x88\x75\xef')                                                # movb %r14b, -0x11(%rbp)
        self.assertEqual(eb(0x8cec9, 4), b'\x48\x8d\x55\xef')                                                # leaq -0x11(%rbp), %rdx

    def test_pointer_test_and_flag_derivation_match_the_instructions(self):
        d = self.elf()
        eb = lambda va, n: ev.elf_bytes(d, va, n)
        # FUN_0019c202: movabsq $-0x800000000000, %rcx; leaq (%rax,%rcx), %rdx; orq $0x10000, %rcx; cmpq %rcx, %rdx; setb
        self.assertEqual(eb(0x9c225, 10), b'\x48\xb9\x00\x00\x00\x00\x00\x80\xff\xff')
        self.assertEqual(eb(0x9c233, 7), b'\x48\x81\xc9\x00\x00\x01\x00')
        self.assertEqual(eb(0x9c23a, 6), b'\x48\x39\xca\x0f\x92\xc1')       # rdx < rcx: reject below 0x10000 and above 0x7fff...
        self.assertEqual(eb(0x9c240, 2), b'\xa8\x07')                        # testb $7, %al: reject misaligned
        # mode -> flag: testl %ebx, %ebx; setne %sil; tail jmp to 0x8ce49
        self.assertEqual(eb(0x9c25c, 2), b'\x85\xdb')
        self.assertEqual(eb(0x9c261, 4), b'\x40\x0f\x95\xc6')
        self.assertEqual(eb(0x9c26b, 1), b'\xe9')
        self.assertEqual(0x9c270 + struct.unpack('<i', eb(0x9c26c, 4))[0], 0x8ce49)   # jmp rel32: tail call of the setter
        # mode == 0 skips the state test (0x9c249 testl %ebx,%ebx; je 0x9c25a), mode != 0 needs state == 0
        self.assertEqual(eb(0x9c249, 4), b'\x85\xdb\x74\x0d')
        self.assertEqual(eb(0x9c251, 2), b'\x74\x07')

    def test_the_resolver_guard_and_the_latch_that_drives_the_callback(self):
        d = self.elf()
        eb = lambda va, n: ev.elf_bytes(d, va, n)
        # FUN_0015bae8: both handle slots zero -> 0 without a call
        self.assertEqual(eb(0x5bae8, 4), b'\x48\x83\x3f\x00')
        self.assertEqual(eb(0x5baee, 5), b'\x48\x83\x7f\x08\x00')
        # the callback calls it with the address of the handle: 0x9c20a is call 0x5bae8
        self.assertEqual(eb(0x9c20a, 1), b'\xe8')
        self.assertEqual(0x9c20f + struct.unpack('<i', eb(0x9c20b, 4))[0], 0x5bae8)
        # latch .text 0x3fcb4..0x3fce1: word 0x182364 == 1 (cmpl $1), callback 0x9c202, state 0x184340, frame % 30 in r8d
        rip = lambda disp_at, end: end + struct.unpack('<i', eb(disp_at, 4))[0]
        self.assertEqual(rip(0x3fcb6, 0x3fcba), 0x182364)    # movl 0x182364(%rip), %eax: the Stance choice word
        self.assertEqual(rip(0x3fcc4, 0x3fcc8), 0x184340)    # leaq state, %rsi
        self.assertEqual(rip(0x3fccb, 0x3fccf), 0x9c202)     # leaq callback, %rcx
        self.assertEqual(eb(0x3fcd5, 3), b'\x83\xf8\x01')

    def test_the_game_side_of_both_naked_calls_is_a_function_entry(self):
        if not EBOOT.exists():
            self.skipTest('eboot.elf not on this machine')
        # PT_LOAD 0 maps vaddr 0 at file offset 0x4000; the v0.6 runtime address is vaddr + 0x400000.
        with open(EBOOT, 'rb') as f:
            def at(runtime, n, before=0):
                f.seek(0x4000 + runtime - 0x400000 - before)
                return f.read(n + before)
            # 0x411500: padding (int3) before, then `mov eax, edi; and eax, 0x3e0000; cmp eax, 0x60000`
            raw = at(CONTROLLER, 12, 4)
            self.assertEqual(raw[:4], b'\xcc' * 4)
            self.assertEqual(raw[4:], bytes.fromhex('89f825' '00003e00' '3d' '00000600'))
            # it answers manager[0x2c0] + slot * manager[0x2c8] (imul rax, [rcx+0x2c8]; add rax, [rcx+0x2c0])
            body = at(CONTROLLER, 0x50)
            self.assertIn(bytes.fromhex('480faf81c8020000'), body)
            self.assertIn(bytes.fromhex('480381c0020000'), body)
            # 0x2b2b600: padding before, `test edi, edi; je`, a walk in strides of 0x110 to the record with key 0x4dce2f16
            raw = at(SETTER, 0x100, 4)
            self.assertEqual(raw[:4], b'\xcc' * 4)
            self.assertEqual(raw[4:10], bytes.fromhex('85ff0f840101'))
            self.assertIn(bytes.fromhex('4869c810010000'), raw)          # imul rcx, rax, 0x110
            self.assertIn(struct.pack('<I', 0x4dce2f16), raw)            # cmp dword [rcx + r10], 0x4dce2f16
            self.assertIn(bytes.fromhex('b900800000'), raw)              # mov ecx, 0x8000: the mask
            self.assertIn(bytes.fromhex('48b900000000' '05000000'), raw)  # movabs rcx, 0x500000000


if __name__ == '__main__':
    unittest.main()
