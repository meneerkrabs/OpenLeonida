"""Player Model effects: the typed model name, the slot clear and the "Random outfit every" timer.

The C harness (test_playermodel_effects.c) links playermodel_effects.c against tests/fx_host_stub.c, the real
osk.c with a fake keyboard, and the real model table (tables/decoded.c), so no test touches a game address.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'

SCENARIOS = [
    'hash_and_table',
    'typed_name_matches',
    'typed_name_is_case_insensitive',
    'typed_name_without_match_plays_the_error_sound',
    'keyboard_cancel_or_empty_changes_nothing',
    'clear_slot',
    'requests_stay_requests',
    'random_timer',
    'keep_model_after_death',
]


class PlayerModelEffects(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.exe = Path(cls.tmp.name) / 'playermodel_effects'
        subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                        '-D__attribute__(x)=', '-I', str(SRC),
                        str(HERE / 'test_playermodel_effects.c'), str(HERE / 'fx_host_stub.c'),
                        str(SRC / 'playermodel_effects.c'), str(SRC / 'playermodel_menu.c'),
                        str(SRC / 'osk.c'), str(SRC / 'tables' / 'menu_playermodel.c'),
                        str(SRC / 'tables' / 'decoded.c'), '-o', str(cls.exe)], check=True, timeout=120)

    def run_case(self, name):
        result = subprocess.run([str(self.exe), name], capture_output=True, text=True, timeout=20)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertTrue(result.stdout.strip().endswith('ok'), result.stdout)


for _name in SCENARIOS:
    def _test(self, _n=_name):
        self.run_case(_n)
    _test.__name__ = 'test_' + _name
    setattr(PlayerModelEffects, _test.__name__, _test)


if __name__ == '__main__':
    unittest.main()
