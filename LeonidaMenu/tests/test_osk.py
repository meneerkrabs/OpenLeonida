import pathlib, subprocess, tempfile, unittest
S = pathlib.Path(__file__).resolve().parents[1] / 'src'
H = pathlib.Path(__file__).resolve().parent
class Osk(unittest.TestCase):
    def test_protocol(self):
        with tempfile.TemporaryDirectory() as t:
            exe = pathlib.Path(t) / 'osk-test'
            r = subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I' + str(S),
                                str(H / 'test_osk.c'), str(S / 'osk.c'), '-o', str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn('utf16 ok', r.stdout); self.assertIn('osk ok', r.stdout)
if __name__ == '__main__':
    unittest.main()
