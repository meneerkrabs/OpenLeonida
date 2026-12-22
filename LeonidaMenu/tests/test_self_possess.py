"""Self > "Possess, clone, forcefield" (v0.6 p208): pins the seven rows of the page
against src/self_possess.c.

The embedded C stub answers the game calls with scripted world state and records every
fx_native call; this file asserts the call sequences, slot counts and packed arguments of
the four built rows (Possess radius, Possess nearest ped, Hold Square, Return to my character), the
inertness of the three blocked rows (Forcefield, Clone yourself,
Delete clones), the #define values of the source, and tools/v06_port.py --verify against
leonida06-menu.elf reporting zero mismatches.
"""
import os
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SRC = HERE.parent / "src"
MODULE = SRC / "self_possess.c"
MENU_ELF = pathlib.Path.home() / ".hermes/cache/scratch/leonida06-menu.elf"
PORT_TOOL = ROOT / "tools" / "v06_port.py"

PAGE = 89  # OL_SELF_POSSESS_PAGE, v0.6 p208
H_CHANGE_PED = 0x707C7A0  # tsv CHANGE_PLAYER_PED, v0.6 0x3f2ec, 6 slots
H_PED_STATE = 0x70406B0   # hash 0x7B4746AD264EF619, v0.6 0x9a4b, 2 slots

ME0, ME1 = 0x1000, 0xA000
P_NEAR0, P_NEAR1 = 0x1111, 0x2222
P_DEAD0, P_DEAD1 = 0x3333, 0x4444


def f32(x):
    return struct.unpack("f", struct.pack("f", x))[0]


def xy_slot(v):
    return struct.unpack("<Q", struct.pack("<ff", v[0], v[1]))[0]


STUB = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
#include "self_menu.h"
#include "self_possess.h"

int32_t g_selfForcefield;
int32_t g_selfPossessRadius = 150;
int32_t g_selfHoldSquare;

#define ME_LO 0x1000u
#define ME_HI 0xA000u
#define P_NEAR0 0x1111u
#define P_NEAR1 0x2222u
#define P_DEAD0 0x3333u
#define P_DEAD1 0x4444u

static FxEntity s_me = {{ME_LO, ME_HI}};
static FxVec3 s_mePos = {10.0f, 20.0f, 3.0f};
static FxEntity s_near = {{P_NEAR0, P_NEAR1}};
static FxEntity s_dead = {{P_DEAD0, P_DEAD1}};
static FxEntity s_list[8];
static int s_listCount;
static int s_stateNear, s_stateDead; /* ped states */
static int s_changeRefuse;           /* CHANGE_PLAYER_PED answers 0 when set */
static int s_changeCalls;

int fx_player(FxEntity* out) { *out = s_me; return 1; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { float f[2] = {x, y}; uint64_t v; memcpy(&v, f, 8); return v; }
FxVec3 fx_vec3(const uint64_t out[4]) { float f[4]; memcpy(f, out, 16); return (FxVec3){f[0], f[1], f[2]}; }
int fx_coords(FxEntity e, FxVec3* out) { *out = s_mePos; return fx_valid(e); }
void fx_sound_ok(void) {}
void fx_sound_fail(void) {}
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; return 0; }
uint64_t fx_read64(uintptr_t addr) { (void)addr; return 0; }
uint32_t fx_read32(uintptr_t addr) { (void)addr; return 0; }

int fx_nearby_peds(float radius, FxEntity* out, int max)
{
    printf("SCAN %g\n", (double)radius);
    int n = s_listCount < max ? s_listCount : max;
    for (int i = 0; i < n; ++i) out[i] = s_list[i];
    return n;
}

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    printf("CALL 0x%lx %d", (unsigned long)handler, slots);
    for (int i = 0; i < slots; ++i) printf(" %llu", (unsigned long long)args[i]);
    printf("\n");
    if (out) memset(out, 0, 4 * sizeof(uint64_t));
    switch ((uint32_t)handler) {
    case 0x70406b0u: /* H_PED_STATE: state per scripted ped */
        if (args[0] == P_NEAR0 && args[1] == P_NEAR1) out[0] = (uint64_t)(int32_t)s_stateNear;
        else if (args[0] == P_DEAD0 && args[1] == P_DEAD1) out[0] = (uint64_t)(int32_t)s_stateDead;
        break;
    case 0x707c7a0u: /* H_CHANGE_PED: bool result */
        ++s_changeCalls;
        if (out) out[0] = s_changeRefuse ? 0 : 1;
        break;
    default: break;
    }
}

static void reset(void)
{
    self_possess_reset();
    s_listCount = 0;
    s_stateNear = 0; s_stateDead = 0;
    s_changeRefuse = 0; s_changeCalls = 0;
    g_selfPossessRadius = 150;
    g_selfForcefield = 0;
    g_selfHoldSquare = 0;
}

int main(void)
{
    FxEntity possessed = {{0}}, original = {{0}};
    printf("SCENARIO wrong-page\n");                 /* another self page: rejected before any call */
    self_possess_action(86, 50, 1);
    printf("SCENARIO wrong-action\n");               /* action 43 of the same page: rejected */
    self_possess_action(89, 43, 1);
    printf("SCENARIO no-candidates\n");              /* empty scan: no game call at all */
    self_possess_action(89, 50, 1);
    printf("SCENARIO dead-first\n");                 /* dead nearest is skipped, alive is possessed */
    s_stateDead = 5;
    s_list[0] = s_dead; s_list[1] = s_near; s_listCount = 2;
    self_possess_action(89, 50, 1);
    int owned = self_possess_latch(&possessed, &original);
    printf("LATCH %d %llx %llx %llx %llx\n", owned,
           (unsigned long long)possessed.slot[0], (unsigned long long)possessed.slot[1],
           (unsigned long long)original.slot[0], (unsigned long long)original.slot[1]);
    printf("SCENARIO return\n");                     /* back to the original character */
    self_possess_action(89, 50, 2);
    printf("LATCH %d\n", self_possess_latch(&possessed, &original));
    printf("SCENARIO return-empty\n");               /* without a latch: no game call */
    self_possess_action(89, 50, 2);
    printf("SCENARIO swap-refused\n");               /* CHANGE_PLAYER_PED answers 0: no latch */
    reset();
    s_list[0] = s_near; s_listCount = 1; s_changeRefuse = 1;
    self_possess_action(89, 50, 1);
    printf("LATCH %d\n", self_possess_latch(&possessed, &original));
    printf("SCENARIO radius-low\n");                 /* slider below 10 clamps to the v0.6 minimum */
    reset();
    g_selfPossessRadius = 5;
    self_possess_action(89, 50, 1);
    printf("SCENARIO radius-high\n");                /* slider above 500 clamps to the v0.6 maximum */
    reset();
    g_selfPossessRadius = 9999;
    self_possess_action(89, 50, 1);
    printf("SCENARIO clone-inert\n");                /* row 6: no proven clone ABI */
    reset();
    self_possess_action(89, 50, 3);
    printf("SCENARIO delete-inert\n");               /* row 7: no clone roster to clean up */
    self_possess_action(89, 50, 4);
    printf("SCENARIO forcefield-inert\n");           /* rows 1 and 5: stored toggles, no game calls */
    g_selfForcefield = 3; /* separate from the hold path */ g_selfHoldSquare = 1;
    self_possess_action(89, 50, 3);
    printf("SCENARIO hold-cancel\n");
    s_list[0] = s_near; s_listCount = 1;
    for (int i=0; i<29; ++i) self_possess_hold_tick(0x8000, 0);
    self_possess_hold_tick(0x8002, 0); /* menu combo */
    for (int i=0; i<40; ++i) self_possess_hold_tick(0x8000, 1);
    self_possess_hold_tick(0, 0);
    for (int i=0; i<29; ++i) self_possess_hold_tick(0x8000, 0);
    printf("SCENARIO hold-once\n");
    for (int i=0; i<70; ++i) self_possess_hold_tick(0x8000, 0);
    printf("LATCH %d\n", self_possess_latch(&possessed, &original));
    self_possess_hold_tick(0, 0);
    g_selfHoldSquare = 0;
    for (int i=0; i<40; ++i) self_possess_hold_tick(0x8000, 0);
    return 0;
}
"""


class SelfPossess(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        exe = pathlib.Path(cls.tmp.name) / "self-possess"
        subprocess.run(
            [os.getenv("CC", "cc"), "-std=c17", "-Wall", "-Wextra", "-Werror", "-I", str(SRC),
             "-x", "c", "-", str(MODULE), "-o", str(exe), "-DSELF_POSSESS_TEST"],
            input=STUB, text=True, check=True, timeout=60)
        out = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
        cls.out = out.stdout
        cls.source = MODULE.read_text()
        cls.scenarios = {}
        current = None
        for line in cls.out.splitlines():
            if line.startswith("SCENARIO "):
                current = line.split(None, 1)[1]
                cls.scenarios[current] = {"calls": [], "scans": [], "latches": []}
            elif line.startswith("CALL "):
                parts = line.split()
                cls.scenarios[current]["calls"].append(
                    (int(parts[1], 16), int(parts[2]), [int(x) for x in parts[3:]]))
            elif line.startswith("SCAN "):
                cls.scenarios[current]["scans"].append(float(line.split()[1]))
            elif line.startswith("LATCH "):
                cls.scenarios[current]["latches"].append([int(x, 16) for x in line.split()[1:]])

    def calls(self, name):
        return self.scenarios[name]["calls"]

    def test_square_boundaries(self):
        self.assertEqual(self.scenarios["hold-cancel"]["scans"], [])
        self.assertEqual(self.scenarios["hold-once"]["scans"], [150.0])
        self.assertEqual([c[0] for c in self.calls("hold-once")], [H_PED_STATE,H_CHANGE_PED])
        self.assertEqual(self.scenarios["hold-once"]["latches"], [[1]])

    def test_scenarios_ran(self):
        self.assertEqual(len(self.scenarios), 14)
        for name in self.scenarios:
            self.assertTrue(name)

    def test_wrong_page_or_action_is_rejected(self):
        self.assertEqual(self.calls("wrong-page"), [])
        self.assertEqual(self.calls("wrong-action"), [])

    def test_no_candidates_makes_no_game_call(self):
        self.assertEqual(self.scenarios["no-candidates"]["scans"], [150.0])
        self.assertEqual(self.calls("no-candidates"), [])

    def test_dead_nearest_is_skipped_and_alive_is_possessed(self):
        calls = self.calls("dead-first")
        # one dead test per candidate (nearest first), then the swap of the alive one
        self.assertEqual([c[0] for c in calls], [H_PED_STATE, H_PED_STATE, H_CHANGE_PED])
        self.assertEqual([c[1] for c in calls], [2, 2, 6])
        self.assertEqual(calls[0][2], [P_DEAD0, P_DEAD1])   # the scan is nearest first
        self.assertEqual(calls[1][2], [P_NEAR0, P_NEAR1])
        self.assertEqual(calls[2][2], [0, P_NEAR0, P_NEAR1, 0, 0, 0])  # v0.6 0x3f2ec shape

    def test_ownership_latch_holds_the_original_handle(self):
        # LATCH <owned> <possessed lo> <possessed hi> <original lo> <original hi>
        latch = self.scenarios["dead-first"]["latches"]
        self.assertEqual(latch, [[1, P_NEAR0, P_NEAR1, ME0, ME1]])

    def test_return_swaps_back_to_the_original_and_clears_the_latch(self):
        calls = self.calls("return")
        self.assertEqual(calls, [(H_CHANGE_PED, 6, [0, ME0, ME1, 0, 0, 0])])
        self.assertEqual(self.scenarios["return"]["latches"], [[0]])

    def test_return_without_latch_makes_no_game_call(self):
        self.assertEqual(self.calls("return-empty"), [])

    def test_refused_swap_leaves_the_latch_clear(self):
        calls = self.calls("swap-refused")
        self.assertEqual(calls, [(H_PED_STATE, 2, [P_NEAR0, P_NEAR1]),
                                 (H_CHANGE_PED, 6, [0, P_NEAR0, P_NEAR1, 0, 0, 0])])
        self.assertEqual(self.scenarios["swap-refused"]["latches"], [[0]])

    def test_slider_clamps_to_the_v06_bounds_10_and_500(self):
        self.assertEqual(self.scenarios["radius-low"]["scans"], [10.0])
        self.assertEqual(self.scenarios["radius-high"]["scans"], [500.0])
        # the clamped radius reaches fx_nearby_peds as a float (the v0.6 0x6a46f vcvtsi2ssl reading)
        self.assertEqual(self.calls("radius-low"), [])
        self.assertEqual(self.calls("radius-high"), [])

    def test_clone_and_delete_rows_stay_inert(self):
        self.assertEqual(self.scenarios["clone-inert"]["scans"], [])
        self.assertEqual(self.calls("clone-inert"), [])
        self.assertEqual(self.scenarios["delete-inert"]["scans"], [])
        self.assertEqual(self.calls("delete-inert"), [])
        self.assertEqual(self.scenarios["forcefield-inert"]["scans"], [])
        self.assertEqual(self.calls("forcefield-inert"), [])

    def test_source_pins_the_row_facts(self):
        pins = {
            "H_CHANGE_PED": "0x707c7a0u",
            "H_PED_STATE": "0x70406b0u",
            "V06_ACTION": "50u",
            "K_RADIUS_MIN": "10",
            "K_RADIUS_MAX": "500",
            "K_DEAD_STATE": "5",
        }
        for name, value in pins.items():
            self.assertRegex(self.source, rf"#define {name} {re.escape(value)}\b")
        # v0.6 facts per row, as recovered from leonida06-menu.elf
        for fact in [
            "0xabd47",    # the action-50 case block, arg -> 0x1510c4
            "0x1510c4",   # the action-50 pending word, reader 0x2c112
            "0x2c112",
            "0x3f2ec",    # CHANGE_PLAYER_PED call site, 6 slots
            "0x9a4b",     # H_PED_STATE call site, cmp $5 at 0x9a55
            "0x14f0d0",   # row 1: the Forcefield choice word
            "0xed0b",     # row 1: the effect body entry in the menu tick
            "0x1192f0",   # row 2: the Possess radius slider word
            "0x6a46f",    # row 2: its only read site, the squared radius
            "0x1510dc",   # row 5: the Hold Square toggle word
            "0x2d6da",    # row 5: its only read site
            "0x7056230",  # row 6: the CLONE_PED hash with no v0.6 call site
        ]:
            self.assertIn(fact, self.source)
        self.assertIn("OL_SELF_POSSESS_PAGE", self.source)
        self.assertIn("fx_nearby_peds", self.source)

    def test_v06_port_verifier_reports_zero_mismatches(self):
        elf = MENU_ELF
        if not elf.exists():
            self.fail("leonida06-menu.elf not found in the scratch directory")
        r = subprocess.run(
            ["python3", str(PORT_TOOL), "--verify", str(MODULE), "--elf", str(elf)],
            capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('"mismatches": []', r.stdout)


if __name__ == "__main__":
    unittest.main()
