"""Exercise the local release manifest CLI without network or build dependencies."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "tools" / "verify_release_build.py"
SHA_123456789 = "15e2b0d3c33891ebb0f1ef609ec419420c20e320ce94c65fbc8c3312448eb225"


class VerifyReleaseBuildTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name)
        self.menu = self.directory / 'menu "candidate".elf'
        self.menu.write_bytes(b"123456789")
        self.loader = self.directory / "loader.elf"
        self.loader.write_bytes(b"abc")

    def cli(self, *args):
        return subprocess.run(
            [sys.executable, "-B", str(CLI), *map(str, args)],
            capture_output=True, cwd=self.directory, timeout=5,
        )

    def test_manifest_is_deterministic_and_contains_byte_fingerprints(self):
        result = self.cli("--menu", self.menu, "--loader", self.loader)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, b"")
        self.assertEqual(json.loads(result.stdout), {
            "scope": "local-artifact-bytes",
            "schema_version": 1,
            "artifacts": {
                "menu": {"name": self.menu.name, "bytes": 9,
                         "sha256": SHA_123456789, "crc32": "cbf43926"},
                "loader": {"name": self.loader.name, "bytes": 3,
                           "sha256": "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                           "crc32": "352441c2"},
            },
        })
        self.assertEqual(result.stdout, self.cli(
            "--loader", self.loader.name, "--menu", self.menu.name,
        ).stdout)

    def test_explicit_references_match_without_changing_manifest(self):
        expected = self.cli("--menu", self.menu, "--loader", self.loader)
        checked = self.cli("--menu", self.menu, "--loader", self.loader,
                           "--menu-expected-sha256", SHA_123456789.upper(),
                           "--menu-file-stat", 9, "0xcbf43926",
                           "--loader-file-stat", 3, 891568578)
        self.assertEqual(checked.returncode, 0, checked.stderr)
        self.assertEqual(checked.stdout, expected.stdout)

    def test_same_size_changed_bytes_fail_both_fingerprints(self):
        self.menu.write_bytes(b"123456788")
        result = self.cli("--menu", self.menu,
                          "--menu-expected-sha256", SHA_123456789,
                          "--menu-file-stat", 9, "0xcbf43926")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertEqual(result.stdout, b"")
        self.assertIn(b"menu: SHA-256 mismatch", result.stderr)
        self.assertIn(b"menu: CRC32 mismatch", result.stderr)
        self.assertNotIn(b"byte count mismatch", result.stderr)

    def test_swapped_artifact_reports_role_and_size_difference(self):
        result = self.cli("--menu", self.loader, "--menu-file-stat", 9, "0xcbf43926")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertEqual(result.stdout, b"")
        self.assertIn(b"menu: byte count mismatch (expected 9, got 3)", result.stderr)

    def test_reference_requires_its_own_artifact(self):
        result = self.cli("--loader", self.loader, "--menu-expected-sha256", SHA_123456789)
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn(b"require --menu", result.stderr)
        self.assertEqual(result.stdout, b"")

    def test_invalid_reference_is_a_usage_error(self):
        for flags in (("--menu-expected-sha256", SHA_123456789[:16]),
                      ("--menu-file-stat", -1, 0),
                      ("--menu-file-stat", 9, "0x100000000"),
                      ("--menu-file-stat", 9, "cbf43926")):
            with self.subTest(flags=flags):
                result = self.cli("--menu", self.menu, *flags)
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertIn(b"invalid", result.stderr)
                self.assertEqual(result.stdout, b"")

    def test_requires_an_explicit_artifact(self):
        result = self.cli()
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertEqual(result.stdout, b"")

    def test_missing_loader_prevents_partial_manifest(self):
        result = self.cli("--menu", self.menu, "--loader", self.directory / "absent.elf")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertEqual(result.stdout, b"")
        self.assertIn(b"loader:", result.stderr)
        self.assertNotIn(b"Traceback", result.stderr)

    @unittest.skipUnless(hasattr(os, "mkfifo"), "FIFO support required")
    def test_fifo_is_rejected_without_waiting_for_a_writer(self):
        fifo = self.directory / "menu.pipe"
        os.mkfifo(fifo)
        result = self.cli("--menu", fifo)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertEqual(result.stdout, b"")
        self.assertIn(b"not a regular file", result.stderr)

    def test_rejects_artifact_larger_than_supported_limit(self):
        with self.menu.open("wb") as artifact:
            artifact.truncate(128 * 1024 * 1024 + 1)
        result = self.cli("--menu", self.menu)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn(b"128 MiB limit", result.stderr)
        self.assertEqual(result.stdout, b"")

    def test_rejects_empty_artifact(self):
        self.menu.write_bytes(b"")
        result = self.cli("--menu", self.menu)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn(b"empty", result.stderr)
        self.assertEqual(result.stdout, b"")

    def test_rejects_identical_artifact_bytes_for_both_roles(self):
        self.loader.write_bytes(self.menu.read_bytes())
        result = self.cli("--menu", self.menu, "--loader", self.loader)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn(b"menu and loader have identical bytes", result.stderr)
        self.assertEqual(result.stdout, b"")

    def test_existing_anchor_build_matches_recorded_references(self):
        build = ROOT / "build-status-test"
        menu = build / "OpenLeonidaMenu-anchor.elf"
        loader = build / "OpenLeonidaLoader-anchor.elf"
        if not menu.exists() and not loader.exists():
            self.skipTest("local Anchor artifacts are not in this checkout")
        # COORDINATION.md, Settings Anchor: full menu digest and recorded loader CRC32.
        menu_sha = "2cdedafa580a15b919fc81086c7296d5b8b4c23c4bb245c490c5d9dc367e3107"
        result = self.cli("--menu", menu, "--menu-expected-sha256", menu_sha,
                          "--loader", loader, "--loader-file-stat", 1129272, 4158496933)
        self.assertEqual(result.returncode, 0, result.stderr)
        artifacts = json.loads(result.stdout)["artifacts"]
        self.assertEqual(artifacts["menu"]["sha256"], menu_sha)
        self.assertTrue(artifacts["loader"]["sha256"].startswith("cd532c37"))


if __name__ == "__main__":
    unittest.main()
