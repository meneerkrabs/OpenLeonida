"""Offline regression tests for the deck 14 generator and its packed output."""

import json
import re
import subprocess
import tempfile
import unittest
from fractions import Fraction
from pathlib import Path

import gen_dek14_walkmap as gen

ROOT = gen.ROOT
SOURCE = ROOT / "data/dek14-twee-zijgangen-195.json"


def run_cli(*args):
    return subprocess.run(["/usr/bin/python3", gen.__file__, *args], cwd=ROOT,
                          capture_output=True, text=True)


def within_70cm(p, a, b):
    """Independent point-to-segment test using integer centimetres."""
    x, y = p[0] - a[0], p[1] - a[1]
    dx, dy = b[0] - a[0], b[1] - a[1]
    dot = x * dx + y * dy
    length2 = dx * dx + dy * dy
    if dot <= 0:
        return x*x + y*y <= 70**2
    if dot >= length2:
        return (x-dx)**2 + (y-dy)**2 <= 70**2
    return (x*dy - y*dx)**2 <= 70**2 * length2


class WalkMapTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.raw = SOURCE.read_text(encoding="utf-8")
        xyz = json.loads(cls.raw, parse_int=Fraction, parse_float=Fraction)["xyz"]
        cls.points = [(int(100*x) - 25250, int(100*y) + 26500) for x, y, z in xyz]
        inc = (ROOT / "src/deck_floor_window.inc").read_text(encoding="utf-8")
        words = [int(s, 16) for s in re.findall(r"UINT32_C\((0x[0-9a-f]+)\)", inc)]
        cls.rows = [lo | (hi << 32) for lo, hi in zip(words[::2], words[1::2])]
        cls.word_count = len(words)

    def test_rounding(self):
        for sign in (-1, 1):
            self.assertEqual(gen.grid_index(sign * Fraction("0.25")), sign)
            self.assertEqual(gen.grid_index(sign * Fraction("0.2499")), 0)

    def test_generation_and_check(self):
        result = run_cli("--check")
        self.assertEqual(result.returncode, 0, result.stderr)
        with tempfile.TemporaryDirectory(dir=ROOT) as folder:
            files = [Path(folder) / name for name in ("grid.inc", "expect.inc", "map.txt")]
            options = ["--out-inc", files[0], "--out-expect", files[1], "--out-ascii", files[2]]
            first = run_cli(*options)
            self.assertEqual(first.returncode, 0, first.stderr)
            contents = [p.read_bytes() for p in files]
            second = run_cli(*options)
            self.assertEqual(second.returncode, 0, second.stderr)
            self.assertEqual(first.stdout, second.stdout)
            self.assertEqual(contents, [p.read_bytes() for p in files])
            files[2].write_bytes(contents[2].replace(b"\n", b"\r\n"))
            before = [p.read_bytes() for p in files]
            check = run_cli("--check", *options)
            self.assertEqual(check.returncode, 1, check.stderr)
            self.assertIn("regenerate", check.stderr)
            self.assertEqual(before, [p.read_bytes() for p in files])

    def test_shifted_window(self):
        # Move the first sample to right bit 32, keeping one row and a
        # partial second word. The first point is exactly at the cell centre.
        with tempfile.TemporaryDirectory(dir=ROOT) as folder:
            out = Path(folder)
            result = run_cli("--origin-x", "253", "--origin-y", "-265.9",
                             "--forward-min", "0", "--forward-max", "0",
                             "--right-min", "-16", "--right-max", "0",
                             "--tolerance-m", "0", "--out-inc", out / "grid.inc",
                             "--out-expect", out / "expect.inc", "--out-ascii", out / "map.txt")
            self.assertEqual(result.returncode, 0, result.stderr)
            inc = (out / "grid.inc").read_text(encoding="utf-8")
            self.assertIn("{window_words, 1u, 33u, 2u, 0, -32}", inc)
            self.assertIn("UINT32_C(0x00000000), UINT32_C(0x00000001)", inc)

    def test_points(self):
        self.assertEqual(len(self.points), 54)
        for x, y in self.points:
            row = gen.grid_index(Fraction(y, 100)) + 24
            bit = gen.grid_index(Fraction(x, 100)) + 20
            self.assertTrue(self.rows[row] & (1 << bit), (x, y))

    def test_distant_cells(self):
        segments = list(zip(self.points, self.points[1:]))
        # The half-diagonal is less than 50 cm. Centres farther than
        # tau + 50 cm therefore cannot belong to a walkable cell.
        for row, packed in enumerate(self.rows):
            for bit in range(41):
                centre = (50 * (bit - 20), 50 * (row - 24))
                if not any(within_70cm(centre, a, b) for a, b in segments):
                    self.assertFalse(packed & (1 << bit), centre)

    def test_padding(self):
        self.assertEqual(self.word_count, 98)
        for row in self.rows:
            self.assertEqual(row >> 41, 0)

    def test_closed_cell_and_exact_tolerance(self):
        p = (Fraction("0.41"), Fraction("0.37"))
        self.assertEqual(gen.distance_squared(p, p, 0, 0), Fraction("0.04"))
        bounds = range(0, 1)
        self.assertEqual(gen.raster([p, p], bounds, bounds, Fraction("0.20")), ([1], 0))
        self.assertEqual(gen.raster([p, p], bounds, bounds, Fraction("0.199999")), ([0], 0))
        a = (Fraction("-0.5"), Fraction("0.25"))
        b = (Fraction("0.5"), Fraction("0.25"))
        self.assertEqual(gen.raster([a, b], bounds, bounds, Fraction(0)), ([1], 1))

    def test_invalid_measurement(self):
        for old, new, error in [
                ("37.79", "37.85", "multiple levels: not supported"),
                ("253.0", "NaN", "finite numbers"),
                ("253.0", "true", "finite numbers"),
                ("253.0,", "", "triples"),
                ("(248.91,", "(248.99,", "door positions")]:
            with self.subTest(value=new), self.assertRaisesRegex(ValueError, error):
                gen.read_measurement(self.raw.replace(old, new, 1))

    def test_invalid_configuration(self):
        for option, value, message in [
                ("--origin-x", "0", "no measured point"),
                ("--forward-min", "0.1", "half-metre"),
                ("--tolerance-m", "-0.1", "non-negative")]:
            with self.subTest(option=option):
                result = run_cli("--check", option, value)
                self.assertEqual(result.returncode, 2)
                self.assertIn(message, result.stderr)


if __name__ == "__main__":
    unittest.main()
