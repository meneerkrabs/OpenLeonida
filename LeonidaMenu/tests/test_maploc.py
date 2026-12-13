import pathlib, subprocess, tempfile, unittest
S = pathlib.Path(__file__).resolve().parents[1] / 'src'
class Maploc(unittest.TestCase):
    def test_core(self):
        with tempfile.TemporaryDirectory() as t:
            exe = pathlib.Path(t) / 'maploc-test'
            subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I' + str(S),
                            str(pathlib.Path(__file__).with_name('test_maploc.c')), str(S / 'maploc.c'), '-o', str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr); self.assertIn('maploc ok', r.stdout)
if __name__ == '__main__':
    unittest.main()
