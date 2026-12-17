"""Run the actual teleport steps with host fakes, including slow-marker tracing."""
import pathlib
import re
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class TeleportState(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        root = pathlib.Path(tmp.name)
        # Exclude unrelated x86-only assembly and game hooks on ARM hosts.
        runtime = (SRC / 'runtime.c').read_text()
        bodies = re.findall(r'^(?:static )?(?:void|bool|int) tp_\w+\([^\n]*\)\n\{.*?^\}', runtime, re.M | re.S)
        (root / 'tp_runtime.inc').write_text('\n'.join(bodies))
        cls.exe = root / 'tp'
        subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-O2',
                        '-I'+str(SRC), '-I'+str(root), str(HERE / 'test_teleport_state.c'),
                        '-o', str(cls.exe)], check=True)

    def check_case(self, name):
        r = subprocess.run([self.exe, name], capture_output=True, text=True, timeout=5)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_scene(self):
        self.check_case('scene')

    def test_ready(self):
        self.check_case('ready')


if __name__ == '__main__':
    unittest.main()
