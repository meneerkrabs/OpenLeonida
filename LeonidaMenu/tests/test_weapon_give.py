"""Give weapon (src/weapon_give.c): OSK text -> weapon hash -> give-weapon native pair.

test_weapon_give.c drives the module through the real osk.c (fake game keyboard, the test_osk.c harness)
and the real weapon_effects.c tick, and checks the give pair slot for slot against the v0.6 call sites.
This file runs it and keeps the module honest: every handler it names is a registered native with the
slot count of the v0.6 call site, and the lookup table is the generated v0.6 weapon list.
"""
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SRC = HERE.parent / 'src'
MODULE = SRC / 'weapon_give.c'
TABLE = SRC / 'tables' / 'menu_weapon.c'

# tsv slot counts of the two natives, at the v0.6 call sites of the equipment flow (elf 0x2fe12..0x2feba)
EXPECTED_SLOTS = {'WG_N_WEAPON_READY': 5, 'WG_N_WEAPON_GIVE': 8}

CC = ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=',
      '-DWEAPON_GIVE_TEST', '-I' + str(SRC)]


class WeaponGive(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls._tmp.name) / 'weapon_give'
        subprocess.run(CC + [str(HERE / 'test_weapon_give.c'), str(MODULE),
                             str(SRC / 'weapon_effects.c'), str(SRC / 'weapon_menu.c'),
                             str(SRC / 'osk.c'), str(TABLE),
                             str(SRC / 'tables' / 'weapon_list.c'),
                             str(HERE / 'fx_host_stub.c'), '-o', str(cls.exe)],
                       check=True, timeout=60)
        cls.out = subprocess.run([str(cls.exe)], capture_output=True, text=True, timeout=30)

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def test_harness_reports_no_failures(self):
        self.assertEqual(self.out.returncode, 0, self.out.stdout + self.out.stderr)
        self.assertIn('failures\t0', self.out.stdout)

    def test_every_handler_is_a_registered_native_with_its_v06_slot_count(self):
        natives = {}
        for line in (ROOT / 'tools' / 'game' / 'native_handlers.tsv').read_text().splitlines()[1:]:
            field = line.split('\t')
            natives[int(field[0], 16)] = field[2]
        text = MODULE.read_text()
        defines = {name: int(value, 16) for name, value in
                   re.findall(r'#define (WG_N_\w+) \(\(uintptr_t\)(0x[0-9a-f]+)\)', text)}
        self.assertEqual(sorted(defines), sorted(EXPECTED_SLOTS))
        code = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
        # every game-range constant is one of the defines (nothing called by a bare number)
        for value in re.findall(r'\b0x[0-9a-fA-F]{7,}\b', code):
            if 0x400000 <= int(value, 16) < 0x10000000:
                self.assertIn(int(value, 16), defines.values(), value)
        calls = re.findall(r'fx_native\((WG_N_\w+), \w+, (\d+),', text)
        for name, slots in calls:
            self.assertEqual(int(slots), EXPECTED_SLOTS[name], name)
            self.assertIn(defines[name], natives, name)
        self.assertEqual(sorted({name for name, _ in calls}), sorted(EXPECTED_SLOTS))

    def test_lookup_only_uses_the_generated_list(self):
        text = MODULE.read_text()
        self.assertIn('kWeaponList', text)
        self.assertNotIn('kGuardWeapons', text)

    def test_menu_row_posts_the_request(self):
        lines = TABLE.read_text().splitlines()
        for previous, line in zip(lines, lines[1:]):
            if '"Type weapon name"' in line:
                self.assertIn('{0, 0, 53, 0, 2,', line)
                self.assertIn('weapon_give_tick:', previous)
                self.assertNotIn('effect: needs', previous)
                return
        self.fail('Type weapon name row missing')


if __name__ == '__main__':
    unittest.main()
