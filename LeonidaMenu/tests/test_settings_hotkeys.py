import json
from pathlib import Path
import subprocess
import tempfile
import unittest

M = Path(__file__).resolve().parents[1]


class SettingsHotkeys(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temporary.cleanup)
        worker = Path(temporary.name) / 'settings-hotkeys'
        subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror',
                        '-D__attribute__(x)=', '-Isrc', 'tests/settings_hotkeys_worker.c',
                        'tests/fs_client_stub.c', 'tests/fx_host_stub.c', 'src/settings.c',
                        'src/settings_hotkeys_menu.c', 'src/tables/menu_settings_hotkeys.c',
                        '-o', str(worker)], cwd=M, check=True)
        cls.worker = worker

    def test_rows_against_source_json(self):
        data = json.loads((M / 'tests/settings_hotkeys_rows.json').read_text())
        selected = {'deels: ontbreekt', 'afwezig'}
        expected = [(r['page'] + 111, r['type'], r['action'], r['arg'], r['label'])
                    for r in data if r['status'] in selected]
        actual = []
        for line in subprocess.check_output([self.worker, 'rows'], text=True).splitlines():
            page, kind, action, arg, label = line.split('|')
            actual.append((int(page), int(kind), int(action), int(arg), label))
        self.assertEqual(expected, actual)

    def test_layout_metadata_and_persistence(self):
        subprocess.run([self.worker, 'layout'], check=True)

    def test_closed_menu_chords_and_dispatch(self):
        subprocess.run([self.worker, 'pad'], check=True)
