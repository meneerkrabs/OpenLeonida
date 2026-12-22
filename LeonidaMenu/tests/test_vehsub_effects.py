"""Vehicle subpage effects: compiles the real src/vehsub_effects.c (plus the menu module and tables it reads)
against tests/fx_host_stub.c and a scripted vehsub_game_* seam, runs the C harness and checks its verdict.

The harness (test_vehsub_effects.c) switches every implemented row on and off and compares the recorded native
calls with the ones v0.6 makes at its call sites: handler, slot count and slot values (FUN_0019c7ce for the "Car"
toggles, .text 0x4213b for the speed limiter, .text 0x1555c for Finish, .text 0x4545f for Clone last car).
"""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
TABLES = SRC / 'tables'
CC = [os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=', '-I', str(SRC)]


class VehsubEffects(unittest.TestCase):
    def test_effects(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'vehsub-effects'
            build = subprocess.run(CC + [
                str(HERE / 'test_vehsub_effects.c'), str(SRC / 'vehsub_effects.c'), str(SRC / 'vehsub_menu.c'),
                str(TABLES / 'menu_vehsub.c'), str(HERE / 'fx_host_stub.c'), '-lm', '-o', str(exe),
            ], capture_output=True, text=True, timeout=60)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([exe], capture_output=True, text=True, timeout=20)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertEqual(run.stdout.strip(), 'vehsub effects ok (0 failures)')

    def test_game_seam_compiles_for_the_target_and_leaves_only_named_game_symbols(self):
        # vehsub_game.c is PS5-only (it calls the game), so it is checked by the real-target compile: it must build,
        # and the only undefined symbols it may add are kVeh (tables) and fx_valid (fx.c).
        with tempfile.TemporaryDirectory() as tmp:
            obj = Path(tmp) / 'vehsub_game.o'
            compile = subprocess.run([
                '/opt/homebrew/opt/llvm@23/bin/clang', '-I' + str(SRC), '-target', 'x86_64-pc-freebsd12-elf',
                '-ffreestanding', '-fno-builtin', '-nostdlib', '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma',
                '-mbmi', '-mbmi2', '-Wall', '-Wextra', '-Werror', '-c', str(SRC / 'vehsub_game.c'), '-o', str(obj),
            ], capture_output=True, text=True, timeout=60)
            self.assertEqual(compile.returncode, 0, compile.stderr)
            nm = subprocess.run(['/opt/homebrew/opt/llvm@23/bin/llvm-nm', '-u', str(obj)], capture_output=True,
                                text=True, timeout=60)
            self.assertEqual(nm.returncode, 0, nm.stderr)
            undefined = {line.split()[-1] for line in nm.stdout.splitlines() if line.strip()}
            self.assertEqual(undefined, {'kVeh', 'fx_valid'})


if __name__ == '__main__':
    unittest.main()
