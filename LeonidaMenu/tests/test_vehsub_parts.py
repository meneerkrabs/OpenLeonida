"""Exercise the vehicle-parts script tick with the native recorder and a fake game data seam."""
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class VehicleParts(unittest.TestCase):
    def test_exact_calls(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'parts'
            build = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror',
                                    '-I', str(SRC), str(HERE / 'test_vehsub_parts.c'),
                                    str(HERE / 'fx_host_stub.c'), str(SRC / 'vehsub_parts.c'),
                                    '-o', str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([exe], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stderr + run.stdout)
