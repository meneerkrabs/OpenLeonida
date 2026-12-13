"""Offline checks; fake RPC exists only here to exercise parsing, not to verify the game."""
import contextlib
import io
from pathlib import Path
import struct
import subprocess
import sys
import unittest

import spooner_live_probe as probe

MODEL = 0x6C0DA6B3A572B265


class SpoonerProbeTest(unittest.TestCase):
    def test_cli_defaults_to_dry_run(self):
        run = subprocess.run([sys.executable, '-B', str(Path(probe.__file__)), '--model', hex(MODEL)],
                             capture_output=True, text=True, timeout=10, check=True)
        self.assertIn('no RPC', run.stdout)
        self.assertEqual(run.stdout.count('"handler": "0x1fd8210"'), 1)
        self.assertIn('"<manager>", "@0", "0x0", "@192", "@208"', run.stdout)
        self.assertNotIn('reply ', run.stdout)

    def test_mock_rpc_one_create_and_oracle(self):
        scratch = bytearray(1024)
        calls = []
        created = False

        def rpc(method, params):
            nonlocal created
            self.assertEqual(method, 'tools/call')
            name, a = params['name'], params['arguments']
            calls.append((name, a))
            if name == 'scratch_write':
                b = bytes.fromhex(a['hex']); off = a['offset']
                scratch[off:off+len(b)] = b
                text = f'written {len(b)} bytes'
            elif name == 'scratch_read':
                off = a['offset']
                text = 'hex=' + scratch[off:off+a['len']].hex()
            elif name == 'call_fn':
                if a['handler'] == '0x561a70':
                    self.assertEqual(a['args'], ['@224'])
                    struct.pack_into('<I', scratch, 224, 0x12345678)
                    text = 'rax=00000000deadbeef'
                else:
                    self.assertEqual(a['handler'], '0x1fd8210')
                    self.assertFalse(created)
                    self.assertEqual(a['args'], ['0x20000', '@0', '0x0', '@192', '@208'])
                    self.assertEqual(scratch[208:224], bytes.fromhex('00000000ffffffff0000000000000000'))
                    self.assertEqual(scratch[0x7c:0x80], bytes.fromhex('78563412'))
                    self.assertEqual(scratch[0xa0:0xa4], bytes.fromhex('00210800'))
                    struct.pack_into('<I', scratch, 208, 0x480021)
                    scratch[216] = 1
                    created = True
                    text = 'rax=0000000000081234'
            else:
                self.assertEqual(name, 'native_call')
                handler = int(a['handler'], 16)
                if handler == probe.COORDS:
                    self.assertEqual(a['args'], ['0x1111', '0x2222', '0x1'])
                    vals = struct.unpack('<QQ', struct.pack('<ffff', 10., 20., 30., 0.))
                elif handler == probe.PLAYER:
                    vals = (0x1111, 0x2222)
                elif handler == probe.EXISTS:
                    self.assertEqual(a['args'], ['0x41b33333413ccccd', '0x41e8cccd', '0x40400000', hex(MODEL), '0x0'])
                    vals = (int(created),)
                else:
                    self.assertEqual(a['args'], [hex(MODEL)])
                    vals = (1,)
                lanes = ','.join(f'{v:016x}' for v in (*vals, *([0] * (4-len(vals)))))
                text = f'handler={handler:#010x} lanes={lanes}'
            return {'result': {'content': [{'type': 'text', 'text': text}]}}

        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            probe.Probe(rpc).run(MODEL, 0x20000, (3., 4.), 3., 1)
        self.assertIn('"oracle_transition": [0, 1]', out.getvalue())
        self.assertEqual(calls[-1], ('native_call', {'handler': hex(probe.RELEASE), 'args': [hex(MODEL)]}))
