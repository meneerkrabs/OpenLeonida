import os, pathlib, subprocess, tempfile, unittest
S = pathlib.Path(__file__).resolve().parents[1] / 'src'
HERE = pathlib.Path(__file__).resolve().parent
class SavedLoc(unittest.TestCase):
    def test_parse_and_folder(self):
        with tempfile.TemporaryDirectory() as t:
            d = pathlib.Path(t); exe = d / 'savedloc-test'
            subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I' + str(S),
                            str(HERE / 'test_savedloc.c'), str(S / 'savedloc.c'), str(S / 'osk.c'), str(HERE / 'fs_client_stub.c'), '-o', str(exe)], check=True)
            tp = d / 'data/leonida/xml/teleports'; tp.mkdir(parents=True)
            (tp / 'a.xml').write_text('<Teleports version="2"><Location name="Pier" author="t" x="219.32" y="-256.91" z="32.35" heading="165.0" /></Teleports>')
            (tp / 'b.xml').write_text('<Teleports version="2"><Location name="Deck 14" x="255.2" y="-252.6" z="36.76" /></Teleports>')
            (tp / 'notes.txt').write_text('not a location')
            (tp / 'sub').mkdir()
            r = subprocess.run([str(exe)], capture_output=True, text=True, env={**os.environ, 'OL_FS_ROOT': t})
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn('savedloc parse ok', r.stdout.replace('savedloc_parse', 'savedloc parse'))
            self.assertIn('savedloc folder ok (5 rows)', r.stdout); self.assertIn('savedloc missing folder ok', r.stdout); self.assertIn('savedloc save ok', r.stdout)
if __name__ == '__main__':
    unittest.main()
