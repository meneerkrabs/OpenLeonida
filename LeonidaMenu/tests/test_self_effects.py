"""Self effects: build src/self_effects.c against the fx host stub and check what reaches the game.

The C harness (test_self_effects.c) asserts handler, slot count and slot values per row. This
file runs it and adds the cross-checks that need the repo's evidence files:
  * every (handler, slot count) exercised agrees with parity/v06/actions/shapes.json;
  * every handler constant in the source is a registered native handler;
  * the natives that have no v0.6 call site are not used;
  * no libc dependency and no direct game access outside fx.h;
  * the integration wires exactly one time-scale writer into the script tick (the C harness
    runs the Fun entry the runtime uses next to the Self tick; the wiring itself is checked
    against the source of the shared files, like the other menu tests do).
"""
import json
import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SRC = HERE.parent / 'src'
MODULE = SRC / 'self_effects.c'


# Natives this module must not call. The first five are tsv-named but occur nowhere as an
# immediate in the v0.6 .text disassembly, so their argument values are unproven (CLONE_PED's
# handler also reads more slots than the tsv declares). SET_PLAYER_INVINCIBLE does occur in
# v0.6, but in other features, not in the God mode block.
UNPROVEN = {0x703d550: 'SET_ENTITY_HEALTH', 0x703dd00: 'GET_PED_MAX_HEALTH', 0x6f721a0: 'FREEZE_ENTITY_POSITION',
            0x6f70e60: 'SET_ENTITY_VISIBLE', 0x7056230: 'CLONE_PED', 0x6fba9d0: 'SET_PLAYER_INVINCIBLE'}


def load_tsv():
    table = {}
    for line in (ROOT / 'tools' / 'game' / 'native_handlers.tsv').read_text().splitlines():
        cols = line.split('\t')
        if cols[0].startswith('0x'):
            table[int(cols[0], 16)] = cols
    return table


class SelfEffects(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        exe = Path(cls.tmp.name) / 'self-effects'
        subprocess.run([
            os.getenv('CC', 'cc'), '-std=c17', '-Wall', '-Wextra', '-Werror', '-DSELF_EFFECTS_TEST', '-D__attribute__(x)=', '-I', str(SRC),
            str(HERE / 'test_self_effects.c'), str(MODULE), str(SRC / 'self_menu.c'), str(SRC / 'self_stance.c'),
            str(SRC / 'tables' / 'menu_self.c'), str(SRC / 'fun_effects.c'), str(SRC / 'fun_menu.c'),
            str(HERE / 'fx_host_stub.c'), '-lm', '-o', str(exe),
        ], check=True, timeout=60)
        cls.run_result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
        cls.source = MODULE.read_text()
        cls.tsv = load_tsv()

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def calls(self):
        return [(int(h, 16), int(n)) for h, n in re.findall(r'^CALL (0x[0-9a-f]+) (\d+)$', self.run_result.stdout, re.M)]

    def handlers(self):
        return {name: int(value, 16) for name, value in re.findall(r'^#define (H_\w+) (0x[0-9a-f]+)u', self.source, re.M)}

    def test_rows_reach_the_game_with_the_v06_arguments(self):
        out = self.run_result.stdout
        self.assertEqual(self.run_result.returncode, 0, out + self.run_result.stderr)
        self.assertNotIn('FAIL', out)
        self.assertRegex(out.splitlines()[-1], r'^checks=\d+ failures=0$')
        self.assertGreaterEqual(int(re.findall(r'checks=(\d+)', out)[0]), 200)

    def test_slot_counts_match_the_evidence_files(self):
        default = ROOT / 'parity' / 'v06' / 'actions' / 'shapes.json'
        if 'V06_SHAPES' not in os.environ and not default.is_file():
            self.skipTest('optional external v0.6 shapes.json; set V06_SHAPES to verify')
        shapes = json.loads(Path(os.environ.get('V06_SHAPES', default)).read_text())
        calls = self.calls()
        self.assertTrue(calls)
        for handler, slots in calls:
            with self.subTest(handler=hex(handler)):
                self.assertIn(handler, self.tsv, 'not a registered native handler')
                shape = shapes[hex(handler - 0x400000)]
                self.assertEqual(shape['shape'], 'native')
                self.assertEqual(slots, shape['args'])

    def test_every_handler_is_registered_exercised_and_cited(self):
        handlers = self.handlers()
        self.assertTrue(handlers)
        used = {h for h, _ in self.calls()}
        for name, value in handlers.items():
            with self.subTest(name=name):
                self.assertIn(value, self.tsv)
                self.assertIn(value, used, 'defined but never called by the host test')
                line = next(l for l in self.source.splitlines() if l.startswith(f'#define {name} '))
                self.assertRegex(line, r'v0\.6 (0x[0-9a-f]+|FUN_[0-9a-f]+)|tsv evidence only')
                if not self.tsv[value][2].startswith('_0x'):
                    self.assertIn('tsv', line)  # a named native says so
                else:
                    self.assertIn(self.tsv[value][1].lower()[2:], line.lower())  # the hash is quoted
        # nothing but the defined handlers reaches fx_native
        self.assertEqual(used - set(handlers.values()), set())
        # and every game-looking constant in the file is one of them
        constants = {int(c, 16) for c in re.findall(r'\b(0x[0-9a-f]{7})u\b', self.source)}
        self.assertEqual(constants - set(handlers.values()), set())

    def test_unproven_natives_are_not_called(self):
        used = {h for h, _ in self.calls()} | set(self.handlers().values())
        for handler, name in UNPROVEN.items():
            self.assertNotIn(handler, used, name)

    def test_only_fx_touches_the_game(self):
        code = re.sub(r'/\*.*?\*/', '', self.source, flags=re.S)
        self.assertEqual(re.findall(r'#include\s+[<"]([^>"]+)[>"]', code), ['self_effects.h', 'self_menu.h', 'self_stance.h'])
        for banned in ('natives.h', 'offsets.h', 'nat_call', 'nat_result', 'memcpy', 'memset', 'memcmp', 'strlen',
                       'sqrt', '(void (*)', 'uintptr_t)0x'):
            self.assertNotIn(banned, code)
        self.assertNotRegex(code, r'\(\s*\*\s*\(\s*\w+\s*\*\s*\)\s*0x')  # no raw memory reads

    def test_state_is_read_not_redefined(self):
        code = re.sub(r'/\*.*?\*/', '', self.source, flags=re.S)
        self.assertEqual(re.findall(r'^(?:int32_t|uint32_t)\s+g_self\w+', code, re.M), [])
        menu = (SRC / 'self_menu.h').read_text()
        for name in set(re.findall(r'\bg_self\w+', code)):
            self.assertIn(f' {name};', menu)

    def test_runtime_wires_one_time_scale_writer(self):
        TIME_SCALE = '0x6fc4840'  # H_TIME_SCALE here, FW_TIME_SCALE in fun_effects.c, esp_effects.c
        strip = lambda text: re.sub(r'/\*.*?\*/', '', text, flags=re.S)
        read = lambda name: strip((SRC / name).read_text())
        hooks, tick, pad, items = read('hooks.c'), read('teleport.c'), read('pad.c'), read('items.c')
        # one Self tick per script tick, with the ESP "Time while menu is open" flag set right before it
        self.assertRegex(tick, r'self_effects_set_menu_slow\(g_espMenuTime == 1 && g_open && !g_ui_active\);\s*'
                               r'self_effects_tick\(\);')
        self.assertNotIn('self_menu_tick(', tick)
        self.assertNotIn('self_effects_action(', tick)  # requests go through the mailbox, never from the pad tick file
        # the Fun entry without the time write; the old two-call block and the ESP writer stay out
        self.assertCountEqual(re.findall(r'\bfun_effects_tick\w*\(\);', hooks), ['fun_effects_tick_without_time();'])
        self.assertNotIn('fun_effects_set_menu_slow(', hooks)
        self.assertNotIn('esp_menu_tick(', hooks)
        self.assertIn('if (write_time) fw_slow_motion();', read('fun_effects.c'))
        # the pad hook only publishes a request, for Self pages only
        self.assertIn('#include "self_effects.h"', pad)
        self.assertRegex(pad, r'if \(!self_menu_page\(g_page\)\) \{ sound_hash\(0x45021b6f\); return; \}\s*'
                              r'if \(!self_effects_request\(g_page, item->action, item->arg\)\) '
                              r'sound_hash\(0x45021b6f\);\s*return;')
        self.assertNotIn('self_menu_action(', pad)
        # the Fun "Slow motion" row (page 60) shows the same preset as the Self row (page 86)
        self.assertIn('#include "fun_menu.h"', items)
        self.assertRegex(items, r'\*item = kPages\[page\]\.items\[index\];\s*'
                               r'if \(page == FUN_MENU_PAGE && item->value == \(int32_t \*\)&g_funSlowMotion\)\s*'
                               r'item->value = &g_selfSlowMotion;\s*return 1;')
        self.assertRegex(read('tables/menu_self.c'),
                         r'"Slow motion", \.value = &g_selfSlowMotion, \.min = 0, \.max = 3, \.names = kSelfSlowMotion')
        self.assertRegex(read('tables/menu_fun.c'),
                         r'"Slow motion", \(int32_t \*\)&g_funSlowMotion, 0, 3, 0, 0, kFunSlowMotion,')
        # every route from the tick roots to the time-scale native: call sites in the sources
        # (definitions are "name(void)" and do not match; "callers" lists callers only)
        sources = {p.name: strip(p.read_text()) for p in list(SRC.glob('*.c')) + list(SRC.glob('*.inc'))}
        callers = lambda call: sorted(name for name, text in sources.items()
                                      if re.search(r'(?<![\w.])' + call, text))
        self.assertEqual(callers(r'self_effects_tick\(\)'), ['teleport.c'])                  # one call site in the whole menu
        self.assertEqual(callers(r'fun_effects_tick_without_time\(\)'), ['hooks.c'])         # one call site
        self.assertEqual(callers(r'fun_effects_tick\(\)'), [])                             # host tests only
        self.assertEqual(callers(r'esp_menu_tick\(\)'), [])                              # host tests only
        self.assertEqual(callers(r'esp_effects_tick\(\)'), ['esp_menu.c'])
        self.assertEqual(callers(r'fw_slow_motion\(\)'), ['fun_effects.c'])
        self.assertEqual(sorted(n for n, t in sources.items() if re.search(TIME_SCALE, t, re.I)),
                         ['esp_effects.c', 'fun_effects.c', 'self_effects.c'])


if __name__ == '__main__':
    unittest.main()
