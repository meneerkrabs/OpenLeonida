"""Portable evidence checks, including negative controls; no image or objdump needed."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import v06_port  # type: ignore[import-not-found]


class Dispatcher(unittest.TestCase):
    def test_hash_lookup_uses_runtime_handler_and_does_not_inherit_slots(self):
        calls = v06_port.calls("""
    80: pushq $0x3
    82: popq %rdx
    83: movl $0x6d34610, %edi
    88: callq 0x5c160
    8d: movl $0x6c7c1d0, %edi
    92: xorl %edx, %edx
    94: callq 0x5b9cf
    99: callq 0x5b9cf
    9e: movl $0x3afc1e0, %eax
    a3: callq *%rax
""", {0x7134610: ("0x09D93418D2E643B2", "can_use")})
        self.assertEqual(len(calls), 2)
        self.assertEqual([c["slots"] for c in calls], [3, 0])
        self.assertEqual([c["via"] for c in calls], ["0x5c160", "0x5b9cf"])
        self.assertEqual(calls[0]["name"], "can_use")
        self.assertEqual([c["binding"] for c in calls], ["candidate", "unresolved"])
        self.assertEqual(calls[0]["game"], "0x6d34610")

    def test_native_candidate_requires_exact_hash_and_handler(self):
        root = Path(__file__).resolve().parents[2]
        registered = root / "tools/game/native_handlers.tsv"
        native_table = root / "tools/romp/sdk-native-table/data/native_table.tsv"
        handler = 0x7134610
        with tempfile.TemporaryDirectory() as tmp:
            probe = Path(tmp) / "handlers.tsv"
            probe.write_text("0x7134610\t0x770BD74372134FD0\tCAN_START_ITEM_INTERACTION\n")
            mismatch = v06_port.candidates(probe, native_table)
        self.assertNotIn(handler, mismatch)  # real hash, right label, wrong pairing
        candidates = v06_port.candidates(registered, native_table)
        self.assertEqual(candidates[handler], ("0x09D93418D2E643B2", "TASK::CAN_START_ITEM_INTERACTION"))
        for direct in (0x1d07e80, 0x1edc2b0, 0x1fd8210, 0x5f39c, 0x3afc1e0):
            self.assertNotIn(direct, candidates)

    def test_verify_uint64_c_does_not_silently_check_zero_operands(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "probe.c"
            source.write_text("#define CONS_NATIVE_CAN_USE UINT64_C(0x7134611) /* 0x6d34610 @ .text 0xbec4: */\n")
            with patch.object(v06_port, "disasm", return_value=" bec4: movl $0x6d34610, %edi"):
                bad = v06_port.verify_source(source, source, {})
        self.assertEqual([r["define"] for r in bad], ["CONS_NATIVE_CAN_USE"])
