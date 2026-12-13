"""Fun Menu ped rows: LeonidaMenu/src/fun_ped_effects.c against the host stand-in tests/fx_host_stub.c.

The C probe (tests/test_fun_ped_effects.c) checks every game call slot by slot against the v0.6 call
sites it names; this wrapper only compiles and runs it. No game address is executed on the host.
"""
import pathlib
import subprocess
import tempfile
import unittest

S = pathlib.Path(__file__).resolve().parents[1] / 'src'
HERE = pathlib.Path(__file__).resolve().parent


class FunPedEffects(unittest.TestCase):
    def test_module(self):
        with tempfile.TemporaryDirectory() as t:
            exe = pathlib.Path(t) / 'fun-ped-effects-test'
            stub = pathlib.Path(t) / 'fx-host-stub.o'
            cc = ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-I' + str(S)]
            subprocess.run(cc + ['-Dfx_native=record_native', '-Dfx_nearby_peds=stub_nearby_peds',
                                 '-c', str(HERE / 'fx_host_stub.c'), '-o', str(stub)], check=True)
            subprocess.run(cc + [str(HERE / 'test_fun_ped_effects.c'), str(S / 'fun_ped_effects.c'),
                                 str(S / 'fun_menu.c'), str(stub), '-o', str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn('fun_ped_effects ok', r.stdout)


if __name__ == '__main__':
    unittest.main()
