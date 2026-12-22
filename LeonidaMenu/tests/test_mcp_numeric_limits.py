"""Bounds are checked before the dispatcher touches an action stub."""
import ctypes as C
import json
import pathlib
import subprocess
import tempfile
import unittest

M = pathlib.Path(__file__).resolve().parents[1]


class NumericLimits(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        lib = pathlib.Path(tmp.name) / 'limits.so'
        subprocess.run(['cc', '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror', '-I'+str(M/'src'),
                        str(M/'src/mcp_protocol.c'), str(M/'src/menu_lifecycle.c'), str(M/'tests/mcp_host_stub.c'),
                        '-x', 'c', '-', '-o', str(lib)], input=b'''
#include "mcp_json.h"
int parses(const char *s, unsigned n) { double d; return num((Slice){s,s+n},&d); }
''', check=True)
        cls.lib = C.CDLL(str(lib))
        cls.lib.ol_mcp_dispatch.argtypes = [C.c_char_p, C.c_char_p, C.c_uint]

    def count(self, name):
        return C.c_int.in_dll(self.lib, 'ol_host_' + name).value

    def call(self, name, args):
        request = json.dumps(dict(id=1, jsonrpc='2.0', method='tools/call',
                                  params=dict(name=name, arguments=args)))
        buf = C.create_string_buffer(4096)
        self.assertGreater(self.lib.ol_mcp_dispatch(request.encode(), buf, len(buf)), 0)
        return json.loads(buf.value)['result'].get('isError', False)

    def test_num(self):
        for v in (b'1e999', b'0e309', b'1e-999', b'9e308', b'1e4294967296', b'9'*400):
            with self.subTest(v=v):
                self.assertFalse(self.lib.parses(v, len(v)))
        for v in (b'1e308', b'1e-308', b'-1.25e+1'):
            self.assertTrue(self.lib.parses(v, len(v)))

    def test_scratch_bounds(self):
        for v in (-1, 0.5, 1.5, 2**32+1, 2**64, 1e100, 1024):
            with self.subTest(v=v):
                before = self.count('scratch_writes'), self.count('scratch_reads')
                self.assertTrue(self.call('scratch_write', dict(offset=v, hex='01')))
                self.assertTrue(self.call('scratch_read', dict(offset=v, len=1)))
                self.assertTrue(self.call('scratch_read', dict(offset=1, len=v)))
                self.assertEqual(before, (self.count('scratch_writes'), self.count('scratch_reads')))
        self.assertFalse(self.call('scratch_write', dict(offset=1023, hex='01')))
        self.assertFalse(self.call('scratch_read', dict(offset=1023, len=1)))

    def test_slots(self):
        for v in ('18446744073709551616', '0x10000000000000000', '-1', '@1024', '@0x400',
                  '@f:1.0', '@4294967297', 'f:1e999', 'f:9e308', 'f:1e39', 'f:-1e39'):
            with self.subTest(v=v):
                before = self.count('native_calls')
                self.assertTrue(self.call('native_call', dict(handler='1', args=[v])))
                self.assertEqual(self.count('native_calls'), before)
        for v in ('18446744073709551615', '0xffffffffffffffff', '@1023', 'f:3.4e38'):
            self.assertFalse(self.call('native_call', dict(handler='1', args=[v])))

    def test_slot_count(self):
        for name, limit in [('native_call', 16), ('call_fn', 6)]:
            self.assertFalse(self.call(name, dict(handler='1', args=['0']*limit)))
            before = self.count('native_calls')
            self.assertTrue(self.call(name, dict(handler='1', args=['0']*(limit+1))))
            self.assertEqual(self.count('native_calls'), before)
