import pathlib, subprocess, tempfile, unittest
ROOT = pathlib.Path(__file__).resolve().parents[2]
S = ROOT / 'LeonidaMenu' / 'src'
class PlacesRefresh(unittest.TestCase):
    def test_tables(self):
        with tempfile.TemporaryDirectory() as t:
            exe = pathlib.Path(t) / 'places-refresh-test'
            subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-D__attribute__(x)=', '-I' + str(S),
                            str(pathlib.Path(__file__).with_name('test_places_refresh.c')), str(S / 'tables' / 'decoded.c'), '-o', str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr); self.assertIn('places refresh ok (50 categories, 1563 rows', r.stdout)
if __name__ == '__main__':
    unittest.main()
