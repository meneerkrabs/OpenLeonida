"""Health & body > Infinite focus (+ Focus on any model): the exact addresses, lanes and
constants of the v0.6 disassembly (leonida06-menu.elf @ 0x9fbe..0xa654 and 0x9b7b..0x9fb9),
pinned against src/self_focus.c.

The embedded C stub scripts the direct game calls (fx_call) and the component-list reads
(fx_read32/fx_read64) and records everything; this file asserts the sequences, slots and
values. It also enforces that Focus on any model stays inert until its two missing
facilities exist (see self_focus.h).
"""
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / "src"
MODULE = SRC / "self_focus.c"

PED0, PED1 = 0x1111, 0x2222
H_FOCUS_GET = 0x7087590
H_FOCUS_SET = 0x7087CB0
F_METER_OBJ = 0xB0CC70
F_METER_COMP = 0x9C56F0
OBJ = 0xAAAA0000
LIST = 0xBBBB0000
COMP0 = 0xCCCC0000
COMP1 = 0xDDDD0000
OBJ_ID = 0x1234

INF_BITS = 0x7F800000


def f32(x):
    return struct.unpack("f", struct.pack("f", x))[0]


def bits(x):
    return struct.unpack("I", struct.pack("f", f32(x)))[0]


STUB = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
#include "self_menu.h"
#include "self_focus.h"

#define OBJ 0xAAAA0000ULL   /* scripted meter object */
#define LIST 0xBBBB0000ULL  /* scripted component list */
#define COMP0 0xCCCC0000ULL /* scripted component 0 */
#define COMP1 0xDDDD0000ULL /* scripted component 1 */

int32_t g_selfInfFocus;
int32_t g_selfFocusAny;

static FxEntity s_ped = {0x1111, 0x2222};
static uint64_t s_obj;        /* result of F_METER_OBJ; 0 = the game has no meter object */
static uint64_t s_comp[2];    /* the two component pointers in the list */
static uint32_t s_kind[2];    /* component + 0x78 */
static float s_gate[2];       /* component + 0x54 */
static float s_max[2];        /* component + 0x50 */
static uint32_t s_objId = 0x1234;
static float s_meter;         /* what H_FOCUS_GET reports */
static int s_count;

int fx_player(FxEntity* out) { *out = s_ped; return 1; }
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    printf("CALL 0x%lx %d", (unsigned long)handler, slots);
    for (int i = 0; i < slots; ++i) printf(" %llu", (unsigned long long)args[i]);
    printf("\n");
    if (!out) return;
    memset(out, 0, 4 * sizeof(uint64_t));
    if ((uint32_t)handler == 0x7087590u) out[0] = fx_float(s_meter);
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
    printf("RAW 0x%lx %d", (unsigned long)fn, n);
    for (int i = 0; i < n; ++i) printf(" %llu", (unsigned long long)args[i]);
    printf("\n");
    (void)s_count;
    if ((uint32_t)fn == 0xb0cc70u) return s_obj;
    if ((uint32_t)fn == 0x9c56f0u) return 0xBBBB0000ULL;
    return 0;
}

uint32_t fx_read32(uintptr_t addr)
{
    uint32_t v = 0;
    if (addr == (OBJ + 0x9c)) v = s_objId;
    else if (addr == (COMP0 + 0x78)) v = s_kind[0];
    else if (addr == (COMP1 + 0x78)) v = s_kind[1];
    else if (addr == (COMP0 + 0x54)) { memcpy(&v, &s_gate[0], 4); }
    else if (addr == (COMP1 + 0x54)) { memcpy(&v, &s_gate[1], 4); }
    else if (addr == (COMP0 + 0x50)) { memcpy(&v, &s_max[0], 4); }
    else if (addr == (COMP1 + 0x50)) { memcpy(&v, &s_max[1], 4); }
    printf("RD32 0x%lx %u\n", (unsigned long)addr, v);
    return v;
}

uint64_t fx_read64(uintptr_t addr)
{
    uint64_t v = 0;
    if (addr == (LIST + 0x70)) v = s_comp[0];
    else if (addr == (LIST + 0x78)) v = s_comp[1];
    printf("RD64 0x%lx %llu\n", (unsigned long)addr, (unsigned long long)v);
    return v;
}

static void reset(void)
{
    s_obj = OBJ;
    s_comp[0] = COMP0; s_comp[1] = COMP1;
    s_kind[0] = 2; s_kind[1] = 3;
    s_gate[0] = 1.0f; s_gate[1] = 1.0f;
    s_max[0] = 7.0f; s_max[1] = 9.0f;
    s_meter = 0.0f;
    g_selfInfFocus = 0; g_selfFocusAny = 0;
    self_focus_reset();
}

int main(void)
{
    reset();
    printf("SCENARIO toggle-off\n"); /* toggle 0, flag 0 */
    self_focus_tick();
    printf("SCENARIO no-obj\n");
    g_selfInfFocus = 1; s_obj = 0;
    self_focus_tick();
    printf("SCENARIO first-tick\n");
    s_obj = OBJ; s_meter = 0.0f;
    self_focus_tick(); /* first tick: save + top up to +inf */
    printf("SCENARIO meter-full\n");
    s_meter = 7.0f;
    self_focus_tick(); /* meter is full: read only */
    printf("SCENARIO walks-to-second\n");
    reset();
    g_selfInfFocus = 1; s_meter = 0.0f; s_kind[0] = 5; s_kind[1] = 2; /* only the second is a meter */
    self_focus_tick();
    printf("SCENARIO gate-zero\n");
    reset();
    g_selfInfFocus = 1; s_meter = 0.0f; s_gate[0] = 0.0f; /* gate at +0x54 not > 0 */
    self_focus_tick();
    printf("SCENARIO prime-flag\n");
    reset();
    g_selfInfFocus = 1; s_meter = 0.0f;
    self_focus_tick(); /* flag set now */
    printf("SCENARIO toggle-off-undo\n");
    g_selfInfFocus = 0;
    self_focus_tick(); /* undo writes 1.0f (the saved meter was >= 0) */
    printf("SCENARIO after-undo\n");
    self_focus_tick(); /* flag cleared: nothing left to do */
    printf("SCENARIO focus-any-inert\n");
    reset();
    g_selfFocusAny = 1; /* Focus on any model: no port facility yet, nothing may run */
    self_focus_tick();
    return 0;
}
"""


class SelfFocus(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        exe = pathlib.Path(cls.tmp.name) / "self-focus"
        subprocess.run(
            ["cc", "-std=c17", "-Wall", "-Wextra", "-Werror", "-DSELF_FOCUS_TEST",
             "-I", str(SRC), "-x", "c", "-", str(MODULE), "-o", str(exe)],
            input=STUB, text=True, check=True, timeout=60)
        out = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
        cls.out = out.stdout
        cls.source = MODULE.read_text()
        cls.scenarios = {}
        current = None
        for line in cls.out.splitlines():
            if line.startswith("SCENARIO "):
                current = line.split(None, 1)[1]
                cls.scenarios[current] = []
            elif line.startswith("CALL ") or line.startswith("RAW ") or line.startswith("RD"):
                parts = line.split()
                cls.scenarios[current].append((parts[0], int(parts[1], 16), int(parts[2]), [int(x) for x in parts[3:]]))

    def calls(self, name):
        return self.scenarios[name]

    def test_scenarios_ran_clean(self):
        self.assertEqual(self.scenarios.get("toggle-off"), [], "toggle off must not call anything")
        self.assertEqual(self.scenarios.get("after-undo"), [], "after the undo the flag must be cleared")
        self.assertEqual(len(self.scenarios), 10)

    def test_walk_shape_without_object(self):
        calls = self.calls("no-obj")
        self.assertEqual(calls, [("RAW", F_METER_OBJ, 1, [calls[0][3][0]])])
        self.assertGreater(calls[0][3][0], 0x10000)  # rdi = &{ped}, the v0.6 ABI of 0xaccc70

    def test_first_tick_walks_and_tops_up_to_plus_inf(self):
        calls = self.calls("first-tick")
        kinds = [(kind, handler) for kind, handler, _, _ in calls]
        self.assertEqual(kinds, [
            ("RAW", F_METER_OBJ), ("RD32", OBJ + 0x9C), ("RAW", F_METER_COMP),
            ("RD64", LIST + 0x70), ("RD32", COMP0 + 0x78), ("RD32", COMP0 + 0x54),
            ("RD32", COMP0 + 0x50),
            ("CALL", H_FOCUS_GET), ("CALL", H_FOCUS_GET), ("CALL", H_FOCUS_SET)])
        raw = [c for c in calls if c[0] == "RAW"][1]
        self.assertEqual((raw[1], raw[2], raw[3]), (F_METER_COMP, 1, [OBJ_ID]))
        get, get2, put = (c for c in calls if c[0] == "CALL")
        self.assertEqual(get[2:], (3, [PED0, PED1, 0]))   # {ped, componentIdx} 3 slots
        self.assertEqual(get2[2:], (3, [PED0, PED1, 0]))  # 0xa559 AND 0xa599 both run once
        self.assertEqual(put[2:], (4, [PED0, PED1, 0, INF_BITS]))  # 7.0f / 0.0f -> +inf (0xa5ca)

    def test_full_meter_reads_without_writing(self):
        calls = self.calls("meter-full")
        self.assertEqual([c[1] for c in calls if c[0] == "CALL"], [H_FOCUS_GET])

    def test_component_filters(self):
        for name, skipped in (("walks-to-second", COMP0 + 0x78), ("gate-zero", COMP0 + 0x54)):
            calls = self.calls(name)
            read_addrs = [c[1] for c in calls if c[0] == "RD32"]
            self.assertIn(skipped, read_addrs)
            self.assertEqual([c[1] for c in calls if c[0] == "RD64"], [LIST + 0x70, LIST + 0x78])
        # walks-to-second: only the second component qualifies, so idx = 1 everywhere
        calls = self.calls("walks-to-second")
        self.assertEqual([c[3] for c in calls if c[0] == "CALL"], [
            [PED0, PED1, 1], [PED0, PED1, 1], [PED0, PED1, 1, INF_BITS]])
        # gate-zero: neither component qualifies -> idx = -1, no native runs at all
        self.assertEqual([c for c in self.calls("gate-zero") if c[0] == "CALL"], [])

    def test_undo_restores_one_point_zero_and_then_goes_quiet(self):
        undo = self.calls("toggle-off-undo")
        put = [c for c in undo if c[0] == "CALL" and c[1] == H_FOCUS_SET]
        self.assertEqual(len(put), 1)
        self.assertEqual(put[0][3], [PED0, PED1, 0, bits(1.0)])  # 0xa637: saved >= 0 -> 1.0f
        self.assertEqual(len([c for c in undo if c[0] == "CALL" and c[1] == H_FOCUS_GET]), 0)

    def test_focus_on_any_model_stays_inert(self):
        self.assertEqual(self.calls("focus-any-inert"), [],
                         "Focus on any model needs menu 0x67a0e and memory writes; nothing may run yet")

    def test_source_pins_the_disassembly_values(self):
        pins = {
            "H_FOCUS_GET": "0x7087590u",
            "H_FOCUS_SET": "0x7087cb0u",
            "F_METER_OBJ": "0xb0cc70u",
            "F_METER_COMP": "0x9c56f0u",
            "OL_FOCUS_ANY_APPLY": "0x70826a0u",
            "OL_FOCUS_ANY_TYPES": "0x70b7d150u",
            "OL_FOCUS_ANY_OBJ_ID": "0x9c",
            "OL_FOCUS_ANY_LIST": "0x70",
            "OL_FOCUS_ANY_KIND": "0x78",
            "OL_FOCUS_ANY_MAX": "0x50",
            "OL_FOCUS_ANY_GATE": "0x54",
            "K_METER_EPS": "0.01f",
            "K_METER_FULL": "1.0f",
        }
        for name, value in pins.items():
            self.assertRegex(self.source, rf"#define {name} {re.escape(value)}\b")
        self.assertIn("g_selfInfFocus", self.source)    # v0.6 0x14ea18
        self.assertIn("s_flag", self.source)            # v0.6 0x14ea0c
        self.assertIn("meterMax / 0.0f", self.source)   # 0xa5ca divides by the zeroed slot
        self.assertIn("for (int32_t i = 0; i < 2; ++i)", self.source)  # 0xa11a: two components


if __name__ == "__main__":
    unittest.main()
