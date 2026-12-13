import pathlib
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class FavoritesFlow(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.exe = pathlib.Path(tmp.name) / 'favorites-flow'
        subprocess.run([
            'cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-ffreestanding',
            '-I', str(SRC), str(HERE / 'test_community_favorites_flow.c'),
            str(SRC / 'community_favorites_flow.c'), str(SRC / 'community_favorites.c'),
            '-o', str(cls.exe),
        ], check=True, timeout=20)

    def run_scenario(self, name):
        result = subprocess.run([self.exe, name], capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_browse_and_backpressure(self):
        self.run_scenario('browse')

    def test_selected_file_is_read_in_chunks(self):
        self.run_scenario('read')

    def test_read_and_listing_failures(self):
        self.run_scenario('failures')

    def test_save_uses_fresh_listing_and_round_trips(self):
        self.run_scenario('save')

    def test_save_failures_and_bounded_selection(self):
        self.run_scenario('save-failures')
