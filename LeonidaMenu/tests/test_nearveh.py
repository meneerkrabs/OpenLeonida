import os, pathlib, subprocess, tempfile, unittest
S = pathlib.Path(__file__).resolve().parents[1] / 'src'
HERE = pathlib.Path(__file__).resolve().parent
class NearVeh(unittest.TestCase):
    def test_scan_and_page(self):
        with tempfile.TemporaryDirectory() as t:
            exe = pathlib.Path(t) / 'nearveh-test'
            subprocess.run([os.getenv('CC', 'cc'), '-std=c17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I' + str(S),
                            str(HERE / 'test_nearveh.c'), str(S / 'nearveh.c'), str(S / 'tp_move.c'), '-lm', '-o', str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr); self.assertIn('nearveh ok', r.stdout)
if __name__ == '__main__':
    unittest.main()
