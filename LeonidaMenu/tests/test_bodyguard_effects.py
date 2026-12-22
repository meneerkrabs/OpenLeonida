"""Bodyguard Menu effects: spawn / delete / kill / invincible / follow / attackers / revive.

test_bodyguard_effects.c drives the module against tests/fx_host_stub.c with the teleport.c hooks stubbed
(a fake model state machine). This file runs it and then checks the evidence the C test cannot see:
every recorded native call against tools/game/native_handlers.tsv and parity/v06/actions/shapes.json, the
kModels indices against the v0.6 model hashes, and that the module links without libc.
"""
from pathlib import Path
import json
import re
import shutil
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parent.parent
MODULE = SRC / 'bodyguard_effects.c'
CC = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=', '-I' + str(SRC)]
CLANG = Path('/opt/homebrew/opt/llvm@23/bin/clang')

# v0.6 model hashes (DAT_001fbae0[1], [3], [5] and the attack dog constant of FUN_0013e60e case 0x1f).
MODELS = {768: 0x4c526f3bba2d8444, 652: 0xe30935864a8fdb5a, 835: 0x052c28dd4e645be0, 419: 0x1cfe14f55d98ce23}


def run_harness():
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / 'bodyguard_effects'
        subprocess.run(CC + [
            str(HERE / 'test_bodyguard_effects.c'), str(MODULE), str(SRC / 'bodyguard_menu.c'), str(SRC / 'bodyguard_attack2.c'),
            str(SRC / 'tables' / 'menu_bodyguard.c'), str(HERE / 'fx_host_stub.c'), str(HERE / 'fx_write_stub.c'), '-o', str(exe),
        ], check=True, timeout=60)
        return subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)


def tsv_rows():
    rows = {}
    for number, line in enumerate((REPO / 'tools/game/native_handlers.tsv').read_text().splitlines(), 1):
        if line.startswith('#'):
            continue
        handler, _hash, name, params, _ret = (line.split('\t') + [''] * 5)[:5]
        rows[int(handler, 16)] = (number, name, params)
    return rows


def declared_slots(params):
    return sum(2 if p.split()[0] in ('Entity', 'Vector3') else 1 for p in params.split(', ') if p)


class BodyguardEffects(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.run_result = run_harness()
        cls.calls = sorted({(int(f[2], 16), int(f[3])) for f in
                            (line.split('|') for line in cls.run_result.stdout.splitlines()) if f[0] == 'call'})

    def test_behaviour(self):
        self.assertEqual(self.run_result.returncode, 0, self.run_result.stderr)
        self.assertEqual(self.run_result.stdout.splitlines()[-1], 'ok|17')

    def test_every_call_matches_the_evidence(self):
        tsv = tsv_rows()
        shapes = json.loads((REPO / 'parity/v06/actions/shapes.json').read_text())
        defined = {int(h, 16) for h in re.findall(r'#define BG_N_\w+ (0x[0-9a-f]+)u', MODULE.read_text())}
        self.assertEqual({handler for handler, _ in self.calls}, defined)
        for handler, slots in self.calls:
            self.assertIn(handler, tsv, hex(handler))
            _, name, params = tsv[handler]
            shape = shapes.get(hex(handler - 0x400000))
            if shape:
                self.assertEqual(shape['shape'], 'native', name)
                self.assertEqual(slots, shape['args'], f'{hex(handler)} {name}')
            else:  # not a v0.6 constant: only natives with declared parameters may be called
                self.assertTrue(params, f'{hex(handler)} {name} has no declared parameters')
            if params:
                self.assertEqual(slots, declared_slots(params), f'{hex(handler)} {name}({params})')

    def test_source_cites_tsv_lines_that_exist(self):
        tsv = tsv_rows()
        source = MODULE.read_text()
        defines = re.findall(r'#define BG_N_\w+ (0x[0-9a-f]+)u\s+/\* tsv:(\d+) (\S+)', source)
        self.assertEqual(len(defines), len(re.findall(r'#define BG_N_', source)))  # every native cites its line
        self.assertEqual(len(defines), 26)
        named = dict(re.findall(r'#define BG_N_(\w+) (0x[0-9a-f]+)u', source))
        for handler, line, name in defines:
            number, real_name, _ = tsv[int(handler, 16)]
            self.assertEqual(number, int(line), handler)
            if name.startswith('_0x'):
                self.assertEqual(name.rstrip(','), real_name)
            else:  # a named native: the macro carries the tsv name
                self.assertEqual(named[real_name], handler)
        # no game address outside the cited natives: the module reaches the game only through fx.h and hooks
        addresses = set(re.findall(r'\b0x[0-9a-f]{7}u\b', source))
        self.assertEqual(addresses, {h + 'u' for h, _, _ in defines})
        self.assertNotIn('offsets.h', source)
        self.assertNotIn('natives.h', source)

    def test_model_indices_carry_the_v06_hashes(self):
        text = (SRC / 'tables' / 'decoded.c').read_text()
        start = text.index('const ModelRow kModels[1664]')
        rows = re.findall(r'\{0x[0-9a-f]{8}u, 0x[0-9a-f]{8}u, 0x[0-9a-f]{8}u, 0x[0-9a-f]{8}u, 0x([0-9a-f]{8})u, '
                          r'0x([0-9a-f]{8})u\}', text[start:start + 1664 * 120])
        self.assertGreaterEqual(len(rows), 1664)
        source = MODULE.read_text()
        for index, wanted in MODELS.items():
            low, high = rows[index]
            self.assertEqual((int(high, 16) << 32) | int(low, 16), wanted, index)
            self.assertRegex(source, rf'#define BG_MODEL_\w+ {index}\b')

    def test_unsupported_rows_stay_requests(self):
        """Every action row of the area is either implemented here or still only queued."""
        table = (SRC / 'tables' / 'menu_bodyguard.c').read_text()
        header = (SRC / 'bodyguard_menu.h').read_text()
        value = {name: int(number) for name, number in re.findall(r'#define (BODYGUARD_\w+) (\d+)', header)}
        rows = {(value[a], value[b]) for a, b in re.findall(r'\.action = (\w+), \.arg = (\w+)', table)}
        self.assertEqual(len(rows), 32)  # 33 action rows, 'Stop animation' appears on two pages
        done = {(50, 6), (50, 7), (50, 8), (50, 9), (50, 11), (58, 2049), (58, 2050), (58, 2057),
                (58, 2059), (58, 2060), (58, 2079)}
        self.assertLessEqual(done, rows)
        source = MODULE.read_text()
        body = source[source.index('int bodyguard_effects_supported'):source.index('int bodyguard_effects_action')]
        named = {value[name] for name in re.findall(r'arg == (BODYGUARD_\w+)', body)}
        self.assertEqual(named, {arg for _, arg in done})

    @unittest.skipUnless(CLANG.exists(), 'target clang not installed')
    def test_freestanding_target_build_needs_no_libc(self):
        nm = shutil.which('llvm-nm') or str(CLANG.parent / 'llvm-nm')
        with tempfile.TemporaryDirectory() as tmp:
            obj = Path(tmp) / 'bodyguard_effects.o'
            subprocess.run([str(CLANG), '-I' + str(SRC), '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding',
                            '-fno-builtin', '-nostdlib', '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi',
                            '-mbmi2', '-Wall', '-Wextra', '-Werror', '-c', str(MODULE), '-o', str(obj)],
                           check=True, timeout=60)
            undefined = set(subprocess.run([nm, '-u', str(obj)], capture_output=True, text=True,
                                           check=True).stdout.split()) - {'U'}
        self.assertEqual(undefined, {
            'fx_coords', 'fx_float', 'fx_native', 'fx_nearby_peds', 'fx_player', 'fx_sound_fail', 'fx_sound_ok',
            'fx_valid', 'fx_vec3', 'fx_xy', 'g_bodyguard', 'ol_bodyguard_group_ready', 'ol_bodyguard_ped_remove',
            'ol_bodyguard_task_room', 'ol_model_spawn_request', 'ol_model_spawn_take',
            # 12-2026: de wapengift, de passagiers/sentry-rijen en de tick van bodyguard_attack2 hangen eraan.
            'bodyguard_attack2_action', 'bodyguard_attack2_equip', 'bodyguard_attack2_tick',
            'ba2_busy', 'bodyguard_attack2_delete',
            # 12-2026: de pet/chauffeur-veeg van bodyguard_more.c hangt aan dezelfde delete-rij.
            'bodyguard_more_delete_spawned'})


if __name__ == '__main__':
    unittest.main()
