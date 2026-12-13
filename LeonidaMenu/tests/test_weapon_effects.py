"""Weapon Menu effects (src/weapon_effects.c) and the v0.6 weapon list (src/tables/weapon_list.c).

test_weapon_effects.c drives the module against tests/fx_host_stub.c and checks every native call slot for slot
against the v0.6 call site. This file runs it, proves the weapon list is the v0.6 table byte for byte, and keeps
the module honest: every handler it names is a registered native with the slot count of shapes.json.
"""
from pathlib import Path
import hashlib
import json
import re
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SRC = HERE.parent / 'src'
MODULE = SRC / 'weapon_effects.c'
LIST = SRC / 'tables' / 'weapon_list.c'
V06_ELF = Path.home() / '.hermes/cache/scratch/rea-parity/leonida06-menu.elf'
V06_ELF_SHA256 = '3c08933dc6c2945386f8c0bc01f639c0fb9bea43d670e6ebad1486fc06fb1e76'
# .rodata vaddr 0xef550, file offset = vaddr + 0x1000, 0x6f entries of 0x1c bytes
LIST_OFFSET, LIST_STRIDE, LIST_COUNT = 0xEF550 + 0x1000, 0x1C, 0x6F
LIST_SHA256 = 'c910fe29694e669b7edb3f492b3e935409b3a230cca00c83288c02b6e77f88d4'

CC = ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=', '-I' + str(SRC)]
# v0.6 passes 5 slots to 0x6d7a720 (FUN_00168e48 .text 0x68ee3) where the tsv signature gives 4; the handler
# reads slots 0..4 (shapes.json "disassembly span 5"), so the v0.6 count is kept.
V06_SLOT_OVERRIDES = {0x717A720: 5}


class WeaponEffects(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        tmp = Path(cls._tmp.name)
        stub = tmp / 'fx_host_stub.o'
        # The stub is unchanged; its fx_native is renamed so the test can fill the pointer-out slots on top.
        subprocess.run(CC + ['-Dfx_native=fx_stub_native', '-c', str(HERE / 'fx_host_stub.c'), '-o', str(stub)],
                       check=True, timeout=60)
        cls.exe = tmp / 'weapon_effects'
        subprocess.run(CC + [str(HERE / 'test_weapon_effects.c'), str(MODULE), str(LIST), str(SRC / 'weapon_menu.c'),
                             str(SRC / 'weapon_give.c'), str(SRC / 'tables' / 'menu_weapon.c'), str(stub),
                             '-o', str(cls.exe)],
                       check=True, timeout=60)
        cls.run_out = subprocess.run([str(cls.exe)], capture_output=True, text=True, timeout=30)
        cls.table = subprocess.run([str(cls.exe), 'table'], capture_output=True, timeout=30).stdout

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def test_harness_reports_no_failures(self):
        self.assertEqual(self.run_out.returncode, 0, self.run_out.stdout + self.run_out.stderr)
        self.assertIn('failures\t0', self.run_out.stdout)

    def test_weapon_list_has_the_pinned_bytes(self):
        self.assertEqual(len(self.table), LIST_STRIDE * LIST_COUNT)
        self.assertEqual(hashlib.sha256(self.table).hexdigest(), LIST_SHA256)

    def test_weapon_list_equals_the_v0_6_elf(self):
        if not V06_ELF.exists():
            self.skipTest('v0.6 menu ELF not on this machine; the pinned SHA-256 still guards the table')
        elf = V06_ELF.read_bytes()
        self.assertEqual(hashlib.sha256(elf).hexdigest(), V06_ELF_SHA256)
        self.assertEqual(self.table, elf[LIST_OFFSET:LIST_OFFSET + LIST_STRIDE * LIST_COUNT])

    def test_generator_reproduces_the_table_file(self):
        if not V06_ELF.exists():
            self.skipTest('v0.6 menu ELF not on this machine')
        out = subprocess.run(['python3', '-B', str(ROOT / 'tools' / 'gen_weapon_list.py'), str(V06_ELF)],
                             capture_output=True, text=True, check=True, timeout=30).stdout
        self.assertEqual(out, LIST.read_text())

    def test_every_handler_is_a_registered_native_with_the_proven_slot_count(self):
        text = MODULE.read_text()
        natives = {}
        for line in (ROOT / 'tools' / 'game' / 'native_handlers.tsv').read_text().splitlines()[1:]:
            field = line.split('\t')
            natives[int(field[0], 16)] = field[2]
        shapes = json.loads((ROOT / 'parity' / 'v06' / 'actions' / 'shapes.json').read_text())
        defines = {name: int(value, 16) for name, value in
                   re.findall(r'#define (NAT_\w+) \(\(uintptr_t\)(0x[0-9a-f]+)\)', text)}
        self.assertEqual(len(defines), 7)
        # every game-range constant in the module is one of those defines (nothing called by a bare number)
        code = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
        # The parachute item hash is data, never a function address.
        code = code.replace('const uint32_t item = UINT32_C(0x02874ce7);', '')
        for value in re.findall(r'\b0x[0-9a-fA-F]{7,}\b', code):
            if 0x400000 <= int(value, 16) < 0x10000000:
                self.assertIn(int(value, 16), defines.values(), value)
        calls = re.findall(r'fx_native\((NAT_\w+), \w+, (\d+),', text)
        self.assertEqual(sorted({name for name, _ in calls}), sorted(defines))
        for name, slots in calls:
            runtime = defines[name]
            self.assertIn(runtime, natives, name)
            shape = shapes['0x%x' % (runtime - 0x400000)]
            self.assertEqual(shape['shape'], 'native', name)
            self.assertEqual(int(slots), V06_SLOT_OVERRIDES.get(runtime, shape['args']), name)

    def test_module_stays_inside_the_fx_contract(self):
        text = MODULE.read_text()
        code = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
        for banned in ('memcpy', 'memcmp', 'memset', 'strlen', 'natives.h', 'offsets.h', 'GAME_', 'float', 'double'):
            self.assertNotIn(banned, code, banned)
        self.assertEqual(sorted(set(re.findall(r'#include "([^"]+)"', code))),
                         ['consumables_effects.h', 'fx.h', 'weapon_effects.h', 'weapon_give.h', 'weapon_menu.h'])


if __name__ == '__main__':
    unittest.main()
