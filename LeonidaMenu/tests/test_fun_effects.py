import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest


MENU = Path(__file__).resolve().parents[1]


class FunEffectsTests(unittest.TestCase):
    def test_native_trace(self):
        cc = shlex.split(os.environ.get("CC", "cc"))
        flags = ["-std=c17", "-Wall", "-Wextra", "-Werror", "-Isrc"]
        with tempfile.TemporaryDirectory() as tmp:
            stub = Path(tmp) / "stub.o"
            exe = Path(tmp) / "fun-effects"
            subprocess.run(cc + flags + [
                "-Dfx_native=fx_host_native_inner", "-Dfx_coords=fx_host_coords_inner",
                "-Dfx_nearby_vehicles=fx_host_nearby_vehicles_inner",
                "-c", "tests/fx_host_stub.c", "-o", str(stub),
            ], cwd=MENU, check=True)
            subprocess.run(cc + flags + [
                "tests/test_fun_effects.c", "src/fun_effects.c", "src/fun_menu.c",
                str(stub), "-lm", "-o", str(exe),
            ], cwd=MENU, check=True)
            result = subprocess.run([exe], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("fun effects: ok", result.stdout)

        repo = MENU.parent
        shapes = json.loads((repo / "parity/v06/actions/shapes.json").read_text())
        # Named substitutes not used by v0.6 at those sites; derive shapes
        # from their TSV signatures, with 2 slots for Entity arguments.
        tsv_only = {0x6F67370, 0x6F5EDB0, 0x6F68F00, 0x71A74C0}
        tsv = {}
        for line in (repo / "tools/game/native_handlers.tsv").read_text().splitlines():
            if line.startswith("0x"):
                addr, _, _, params, _ = line.split("\t")
                tsv[int(addr, 16)] = params
        observed = set()
        for line in result.stdout.splitlines():
            if not line.startswith("slots "):
                continue
            _, addr, count = line.split()
            runtime = int(addr, 16)
            observed.add(runtime)
            with self.subTest(handler=addr):
                if runtime in tsv_only:
                    expected = sum(2 if p.strip().startswith(("Entity ", "Vector3 ")) else 1
                                   for p in tsv[runtime].split(","))
                else:
                    shape = shapes[hex(runtime - 0x400000)]
                    self.assertEqual(shape["shape"], "native")
                    expected = shape["args"]
                self.assertEqual(int(count), expected)
        self.assertTrue(tsv_only <= observed)
        self.assertNotIn(0x6F55D00, observed)
        self.assertNotIn(0x7192A70, observed)
