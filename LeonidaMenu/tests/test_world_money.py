"""Validate the v0.6 cash descriptor and mailbox on a host, without game I/O."""
import ctypes as C
import pathlib
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class Cash(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        lib = pathlib.Path(tmp.name) / 'money.so'
        subprocess.run(['cc', '-shared', '-fPIC', '-std=c17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(SRC), str(SRC / 'world_effects.c'), str(HERE / 'world_money_fx_stub.c'),
                        '-o', str(lib)], check=True)
        self.lib = C.CDLL(str(lib))
        self.queue = self.lib.world_money_queue
        self.tick = self.lib.world_effects_tick

    def state(self, name):
        return C.c_int.in_dll(self.lib, name)

    def count(self):
        return self.state('money_test_count').value

    def amount(self):
        bits = self.state('money_test_amount').value
        return struct.unpack('<f', struct.pack('<I', bits))[0]

    def test_only_add_cash_and_snapshot_amount_at_enqueue(self):
        self.assertFalse(self.queue(96, 42, 1))
        for arg in (0, 2, 3, 4):
            self.assertFalse(self.queue(97, 42, arg))
        self.state('g_statsCashAdd').value = 0
        self.assertTrue(self.queue(97, 42, 1))
        self.assertEqual(self.count(), 0)
        self.state('g_statsCashAdd').value = 4
        self.tick()
        self.assertEqual((self.count(), self.amount()), (1, 1000.0))
        self.tick()
        self.assertEqual(self.count(), 1)
        self.assertEqual(self.state('money_test_ok').value, 1)

    def test_one_chunk_per_tick_and_stop_on_refusal(self):
        self.state('g_statsCashAdd').value = 3
        self.assertTrue(self.queue(97, 42, 1))
        self.tick()
        self.assertEqual((self.count(), self.amount()), (1, 100000.0))
        self.tick()
        self.assertEqual(self.count(), 2)
        self.state('money_test_accepted').value = 0
        self.tick()
        self.assertEqual(self.count(), 3)
        self.tick()
        self.assertEqual(self.count(), 3)
        self.assertEqual(self.state('money_test_ok').value, 0)
        self.assertEqual(self.state('money_test_fail').value, 1)

    def test_no_inventory_never_submits(self):
        self.state('money_test_inventory_present').value = 0
        self.assertTrue(self.queue(97, 42, 1))
        self.tick()
        self.assertEqual(self.count(), 0)
        self.assertEqual(self.state('money_test_fail').value, 1)
