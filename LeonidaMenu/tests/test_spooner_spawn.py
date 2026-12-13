"""Exercise the v0.6 Spooner request and its asynchronous handover without a game."""
from pathlib import Path
import subprocess
import tempfile
import unittest


class SpoonerSpawn(unittest.TestCase):
    def test_request_lifecycle_and_exact_abi(self):
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / 'spooner_spawn'
            subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror',
                            '-I', str(root / 'src'), 'tests/spooner_spawn_worker.c',
                            'tests/fx_host_stub.c', 'src/spooner_spawn.c', '-lm',
                            '-o', str(exe)], cwd=root, check=True, timeout=30)
            result = subprocess.run([exe], cwd=temp, capture_output=True, text=True, timeout=15)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(result.stdout.strip(), '0 checks failed')
