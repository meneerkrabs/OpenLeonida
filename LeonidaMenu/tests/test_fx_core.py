"""fx-core: the real-target effect core (src/fx.c) and its pure pool scans (src/fx_scan.c).

Three layers:
  1. test_fx_core.c       pure scans on synthetic ped/vehicle pools (no game addresses at all)
  2. test_fx_core_wrap.c  the real src/fx.c, with the game globals/handlers re-pointed at host fakes
  3. the PS5 target compile of both modules, and the symbols they leave undefined
"""
import pathlib, shutil, subprocess, tempfile, unittest
S = pathlib.Path(__file__).resolve().parents[1] / 'src'
HERE = pathlib.Path(__file__).resolve().parent
CC = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I' + str(S)]
TARGET_CLANG = '/opt/homebrew/opt/llvm@23/bin/clang'
TARGET_NM = '/opt/homebrew/opt/llvm@23/bin/llvm-nm'
TARGET_FLAGS = ['-I' + str(S), '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding', '-fno-builtin', '-nostdlib', '-fPIC',
                '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi', '-mbmi2', '-Wall', '-Wextra', '-Werror']
# What the menu itself provides: runtime.c (sound, memset, memcpy) and fx_scan.c.
PROVIDED = {'sound', 'memset', 'memcpy', 'fx_scan_ped_origin', 'fx_scan_peds', 'fx_scan_vehicles'}


class FxCore(unittest.TestCase):
    def run_c(self, sources, marker):
        with tempfile.TemporaryDirectory() as t:
            exe = pathlib.Path(t) / 'fx-core-test'
            subprocess.run(CC + [str(s) for s in sources] + ['-o', str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn(marker, r.stdout)

    def test_pure_scans(self):
        self.run_c([HERE / 'test_fx_core.c', S / 'fx_scan.c'], 'fx scan ok')

    def test_game_facing_wrappers(self):
        # test_fx_core_wrap.c #includes ../src/fx.c itself, after re-pointing the game macros
        self.run_c([HERE / 'test_fx_core_wrap.c', S / 'fx_scan.c'], 'fx wrap ok')

    @unittest.skipUnless(shutil.which(TARGET_CLANG) and shutil.which(TARGET_NM), 'PS5 target clang not installed')
    def test_target_compile_and_symbols(self):
        with tempfile.TemporaryDirectory() as t:
            undefined, defined = set(), set()
            for name in ('fx.c', 'fx_scan.c'):
                obj = pathlib.Path(t) / (name + '.o')
                r = subprocess.run([TARGET_CLANG] + TARGET_FLAGS + ['-c', str(S / name), '-o', str(obj)],
                                   capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, r.stderr)
                for line in subprocess.run([TARGET_NM, str(obj)], capture_output=True, text=True, check=True).stdout.splitlines():
                    kind, sym = line.split()[-2:]
                    (undefined if kind == 'U' else defined).add(sym) if kind in 'UT' else None
            # no libc (strlen, memcmp, sqrtf, ...) and nothing the menu does not already link
            self.assertLessEqual(undefined - defined, PROVIDED, undefined - defined)
            for sym in ('fx_native', 'fx_float', 'fx_xy', 'fx_vec3', 'fx_valid', 'fx_player', 'fx_coords',
                        'fx_nearby_peds', 'fx_nearby_vehicles', 'fx_sound_ok', 'fx_sound_fail'):
                self.assertIn(sym, defined)

    def test_fx_c_has_no_private_offsets(self):
        # fx.c may only name game addresses through offsets.h/natives.h; raw layout offsets live in fx_scan.c
        import re
        text = re.sub(r'/\*.*?\*/', '', (S / 'fx.c').read_text(), flags=re.S)
        self.assertEqual(re.findall(r'0x[0-9a-fA-F]+', text), [])


if __name__ == '__main__':
    unittest.main()
