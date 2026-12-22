"""Compile and run the v0.6 p81 Extras vehicle host test (src/fun_vehicle.c)."""
import os
import pathlib
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class FunVehicle(unittest.TestCase):
    def test_fun_vehicle_rows(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = pathlib.Path(tmp) / 'fun_vehicle'
            build = subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-DFUN_VEHICLE_TEST', '-Wall', '-Wextra',
                                    '-Werror',
                                    '-I', str(SRC), str(HERE / 'test_fun_vehicle.c'),
                                    str(HERE / 'fx_host_stub.c'), str(SRC / 'fun_vehicle.c'),
                                    '-lm', '-o', str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([exe], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stderr + run.stdout)


if __name__ == '__main__':
    unittest.main()
