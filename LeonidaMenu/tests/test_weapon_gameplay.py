"""Pin the v0.6 weapon gameplay calls using the shared host recorder."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class WeaponGameplayTests(unittest.TestCase):
    def test_native_trace(self):
        cc = ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC)]
        with tempfile.TemporaryDirectory() as tmp:
            stub = Path(tmp) / 'stub.o'
            exe = Path(tmp) / 'weapon_gameplay'
            subprocess.run(cc + ['-Dfx_native=fx_record_native', '-c', str(HERE / 'fx_host_stub.c'),
                                 '-o', str(stub)], check=True)
            subprocess.run(cc + [str(HERE / 'test_weapon_gameplay.c'), str(SRC / 'weapon_gameplay.c'),
                                 str(SRC / 'tables/weapon_list.c'), str(stub),
                                 str(SRC / 'weapon_funguns.c'), str(SRC / 'weapon_funguns2.c'),
                                 str(SRC / 'abilities_more.c'), str(SRC / 'loose_rows.c'),
                                 '-ffunction-sections', '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections',
                                 '-lm', '-o', str(exe)], check=True)
            ran = subprocess.run([str(exe)], text=True, capture_output=True, timeout=10)
            self.assertEqual(ran.returncode, 0, ran.stdout + ran.stderr)
