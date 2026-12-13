from pathlib import Path
import subprocess
import tempfile
import unittest

MENU = Path(__file__).resolve().parents[1]


class SpoonerCollision(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.worker = Path(tmp.name) / 'worker'
        subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Isrc',
                        'tests/spooner_collision_worker.c', 'tests/fx_host_stub.c',
                        'src/map_xml.c', 'src/map_loader.c', 'src/mcp_map.c',
                        'src/spooner_spawn.c', '-lm', '-o', str(cls.worker)], cwd=MENU, check=True)

    def test_map_call_order_and_slots(self):
        subprocess.run([self.worker, 'map'], cwd=self.worker.parent, check=True)

    def test_manual_call_order_and_slots(self):
        subprocess.run([self.worker, 'manual'], cwd=self.worker.parent, check=True)

    def test_manual_call_order_and_slots_with_freeze(self):
        subprocess.run([self.worker, 'manual-frozen'], cwd=self.worker.parent, check=True)

    def test_context_handle_fallback(self):
        for case in ('fallback', 'full', 'manual-fallback'):
            with self.subTest(case=case):
                subprocess.run([self.worker, case], cwd=self.worker.parent, check=True)
