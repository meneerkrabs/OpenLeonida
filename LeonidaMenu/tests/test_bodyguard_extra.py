"""Bodyguard follow-up: exact ordered native traces against the shared fx stub."""
from pathlib import Path
import ctypes as C
import json
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parent.parent


class Call(C.Structure):
    _fields_ = [('handler', C.c_uint64), ('slots', C.c_int), ('args', C.c_uint64 * 12)]


class BodyguardExtra(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        folder = Path(tmp.name)
        bridge = folder / 'bridge.c'
        bridge.write_text(r'''
#include "bodyguard_menu.h"
#include "bodyguard_extra.h"
#include "playermodel_menu.h"
#include "bodyguard_more.h"
BodyguardState g_bodyguard;
int32_t g_bodyguardModel;
int room = 1, active, stopped, opens, osk_result;
int returns, return_ready;
int more_stops;
int playermodel_effects_action(int32_t page, uint8_t action, int32_t arg) {
    if (page != OL_PM_OPTIONS_PAGE || action != 50 || arg != 2) return 0;
    ++returns;
    return return_ready;
}
static int open_model(const char* title, const char* initial) {
    if (!title || initial) return 0;
    ++opens;
    return 1;
}
static int poll_model(char* out, unsigned cap) {
    static const char text[] = " CS_TAL_KB  ";
    if (cap < sizeof text) return -1;
    for (unsigned i = 0; i < sizeof text; ++i) out[i] = text[i];
    return osk_result;
}
int ol_bodyguard_task_room(void) { return room; }
int anim_effects_stop_all(void) { ++stopped; return 1; }
/* bodyguard_more.c sleept de halve menu mee; hier telt alleen dat Stop animation hem aanroept. */
void bodyguard_more_anim_stop(void) { ++more_stops; }
int anim_effects_active(void) { return active; }
uint32_t pm_name_hash(const char* text) {
    static const char expected[] = "CS_TAL_KB";
    for (unsigned i = 0; i < sizeof expected; ++i) if (expected[i] != text[i]) return 0;
    return 0xbfb47f6e;
}
int pm_model_by_hash(uint32_t hash) { return hash == 0xbfb47f6e ? 350 : -1; }
void test_set(int mode, int scenario, int pain, int dict, int clip) {
    g_bodyguard.play_on = mode; g_bodyguard.scenario = scenario; g_bodyguard.pain_sound = pain;
    g_bodyguard.face_dict = dict; g_bodyguard.face_clip = clip;
}
void test_keyboard(int available) { bodyguard_extra_keyboard(available, open_model, poll_model); }
''')
        lib = folder / 'extra.so'
        subprocess.run(['cc', '-shared', '-fPIC', '-std=gnu17', '-Wall', '-Wextra', '-Werror',
                        '-DBODYGUARD_EXTRA_TEST', '-I' + str(SRC),
                        str(bridge), str(SRC / 'bodyguard_extra.c'), str(HERE / 'fx_host_stub.c'), '-o', str(lib)],
                       check=True, timeout=60)
        cls.lib = C.CDLL(str(lib))

    def state(self, name):
        return C.c_int.in_dll(self.lib, name)

    def setUp(self):
        self.lib.fx_host_reset()
        self.lib.bodyguard_extra_reset()
        self.lib.test_set(0, 0, 0, 0, 1)
        for field in ('active', 'stopped', 'more_stops', 'opens', 'osk_result', 'returns', 'return_ready'):
            self.state(field).value = 0
        self.state('room').value = 1
        self.state('g_bodyguardModel').value = 768

    def trace(self):
        return [(c.handler, c.slots, list(c.args[:c.slots])) for c in
                (Call * 256).in_dll(self.lib, 'fx_host_calls')[:self.state('fx_host_count').value]]

    def rule(self, handler, result):
        n = self.state('fx_host_rules')
        (C.c_uint64 * 16).in_dll(self.lib, 'fx_host_rule_handler')[n.value] = handler
        (C.c_uint64 * 4 * 16).in_dll(self.lib, 'fx_host_rule_result')[n.value][:] = [result, 0, 0, 0]
        n.value += 1

    def action(self, arg, page=68, family=58):
        return self.lib.bodyguard_extra_action(page, family, arg)

    def test_scenario_start_stop_and_duplicate(self):
        self.lib.test_set(0, 10, 0, 0, 1)
        self.assertEqual(self.action(1284), 0)
        self.state('room').value = 0
        self.assertEqual(self.action(1283), 0)
        self.state('room').value = 1
        self.assertEqual(self.action(1283), 1)
        self.assertEqual(self.action(1283), 0)
        self.assertEqual(self.action(1284), 1)
        self.assertEqual(self.trace(), [
            (0x7142870, 8, [0x1111, 0x2222, 0x3a3debc6, 0xffffffffffffffff, 1, 0, 0xbf800000, 0]),
            (0x71293e0, 7, [0x1111, 0x2222, 0, 0, 1, 1, 0]),
        ])

    def test_voice_exact_player_args_even_with_other_target_selected(self):
        self.lib.test_set(3, 0, 13, 0, 1)
        self.assertEqual(self.action(1286), 1)
        self.assertEqual(self.trace(), [(0x6edeeb0, 5, [0x1111, 0x2222, 13, 0, 0])])

    def test_face_load_play_release(self):
        self.lib.test_set(0, 4, 12, 4, 12)
        self.rule(0x70d1830, 1)
        self.rule(0x70d1940, 1)
        self.assertEqual(self.action(1282), 1)
        self.lib.bodyguard_extra_tick()
        self.assertEqual(self.action(1287), 1)
        self.assertEqual(self.action(1287), 0)
        self.assertEqual(self.trace(), [
            (0x70d1830, 1, [0xba93031a]), (0x70d12e0, 1, [0xba93031a]),
            (0x70d1940, 1, [0xba93031a]), (0x703b2f0, 4, [0x1111, 0x2222, 0xf7f340b7, 0xba93031a]),
            (0x70d0d30, 1, [0xba93031a]),
        ])

    def test_face_cancel_pending_and_refuse_invalid_selection(self):
        self.lib.test_set(3, 0, 0, 0, 1)
        self.assertEqual(self.action(1282), 0)
        self.lib.test_set(0, 0, 0, 0, 27)
        self.assertEqual(self.action(1282), 0)
        self.lib.test_set(0, 0, 0, 0, 1)
        self.rule(0x70d1830, 1)
        self.assertEqual(self.action(1282), 1)
        self.assertEqual(self.action(1287), 1)
        self.lib.bodyguard_extra_tick()
        self.assertEqual(self.trace(), [
            (0x70d1830, 1, [0xe9c742bd]), (0x70d12e0, 1, [0xe9c742bd]), (0x70d0d30, 1, [0xe9c742bd]),
        ])

    def test_model_keyboard_changes_next_selection_only(self):
        self.lib.test_keyboard(0)
        self.assertEqual(self.action(12, 66, 50), 0)
        self.lib.test_keyboard(1)
        self.assertEqual(self.lib.bodyguard_extra_post(66, 50, 12), 1)
        self.assertEqual(self.state('opens').value, 0)
        self.lib.bodyguard_extra_tick()
        self.assertEqual(self.lib.bodyguard_extra_keyboard_busy(), 1)
        self.assertEqual(self.state('g_bodyguardModel').value, 768)
        self.state('osk_result').value = 1
        self.lib.bodyguard_extra_tick()
        self.assertEqual(self.state('g_bodyguardModel').value, 350)
        self.assertEqual(self.lib.bodyguard_extra_keyboard_busy(), 0)
        self.assertEqual(self.trace(), [])

    def test_stop_animation_dispatches_both_pages_not_face_page(self):
        self.assertEqual(self.action(5, 68, 53), 0)
        self.assertEqual(self.action(5, 66, 53), 1)
        self.assertEqual(self.action(5, 67, 53), 1)
        self.assertEqual(self.state('stopped').value, 2)
        self.assertEqual(self.state('more_stops').value, 2)  # ook het getypte gezicht en de swing-dict van bodyguard_more.c

    def test_return_body_routes_only_its_row_to_saved_model_action(self):
        post = self.lib.bodyguard_extra_post
        self.assertEqual(post(68, 58, 2066), 0)
        self.assertEqual(post(72, 50, 2066), 0)
        self.assertEqual(post(72, 58, 2065), 0)
        self.state('return_ready').value = 1
        self.assertEqual(post(72, 58, 2066), 1)
        self.assertEqual(self.state('returns').value, 0)
        self.lib.bodyguard_extra_tick()
        self.assertEqual(self.state('returns').value, 1)
        self.assertEqual(self.state('fx_host_fail').value, 0)
        self.state('return_ready').value = 0
        self.assertEqual(post(72, 58, 2066), 1)
        self.lib.bodyguard_extra_tick()
        self.assertEqual(self.state('returns').value, 2)
        self.assertEqual(self.state('fx_host_fail').value, 1)
        self.assertEqual(self.trace(), [])

    def test_shapes(self):
        shapes = json.loads((REPO / 'parity/v06/actions/shapes.json').read_text())
        for handler, slots in {0x7142870: 8, 0x71293e0: 7, 0x6edeeb0: 5, 0x703b2f0: 4,
                               0x70d1830: 1, 0x70d12e0: 1, 0x70d1940: 1, 0x70d0d30: 1}.items():
            self.assertEqual(shapes[hex(handler - 0x400000)]['args'], slots, hex(handler))
