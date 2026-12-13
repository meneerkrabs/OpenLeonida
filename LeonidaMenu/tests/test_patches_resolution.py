"""Exercise the v0.6 loader's exact 21-byte resolution images in fake stopped memory."""
import ctypes as C
import pathlib
import subprocess
import tempfile
import unittest

LOADER = pathlib.Path(__file__).resolve().parents[2] / 'LeonidaLoader' / 'source'
GAME = bytes.fromhex('c4 e2 79 18 05 23 0c 99 03 c5 f8 13 87 90 00 00 00 c3 cc cc cc')
HD = bytes.fromhex('c7 87 90 00 00 00 00 00 00 3f c7 87 94 00 00 00 00 00 00 3f c3')
LOW = bytes.fromhex('c7 87 90 00 00 00 ab aa aa 3e c7 87 94 00 00 00 ab aa aa 3e c3')

STUB = r'''
#include <assert.h>
#include <string.h>
#include "patches_resolution.h"
uint8_t site[21];
int reads, writes, fail;
static int rd(uint64_t a, uint8_t* p, unsigned n) {
    assert(a == 0x66eadc0 && n == 21);
    ++reads;
    memcpy(p, site, n);
    return 1;
}
static int wr(uint64_t a, const uint8_t* p, unsigned n) {
    assert(a == 0x66eadc0 && n == 21);
    ++writes;
    if (fail == 2 && writes > 1) return 0;
    if (fail && writes == 1) {
        memcpy(site, p, 10);
        return 0;
    }
    memcpy(site, p, n);
    return 1;
}
int apply(unsigned mask, int stopped) { return patches_resolution_boot(mask, stopped, rd, wr); }
'''


class ResolutionBoot(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        stub = pathlib.Path(tmp.name) / 'probe.c'
        stub.write_text(STUB)
        exe = stub.with_suffix('.so')
        subprocess.run(['cc', '-shared', '-fPIC', '-std=gnu17', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(LOADER), str(stub), '-o', str(exe)], check=True, timeout=30)
        cls.fx = C.CDLL(str(exe))
        cls.site = (C.c_uint8 * 21).in_dll(cls.fx, 'site')

    def setUp(self):
        self.site[:] = GAME
        for key in ('reads', 'writes', 'fail'):
            C.c_int.in_dll(self.fx, key).value = 0

    def metric(self, key):
        return C.c_int.in_dll(self.fx, key).value

    def test_exact_images_and_restart_mask(self):
        for mask, expected in [(0x4000, HD), (0x8000, LOW), (0, GAME)]:
            self.assertEqual(self.fx.apply(mask, 1), 1)
            self.assertEqual(bytes(self.site), expected)
        self.assertEqual((self.metric('reads'), self.metric('writes')), (6, 3))
        self.assertEqual(self.fx.apply(0, 1), 1)
        self.assertEqual(self.metric('writes'), 3)

    def test_refuses_live_or_invalid_or_unknown_bytes(self):
        self.assertEqual(self.fx.apply(0x4000, 0), 0)
        self.assertEqual(self.fx.apply(0xc000, 1), 0)
        self.assertEqual(self.metric('reads'), 0)
        self.site[-1] = 0
        self.assertEqual(self.fx.apply(0x4000, 1), 0)
        self.assertEqual(self.metric('writes'), 0)

    def test_partial_write_rollback_verified(self):
        C.c_int.in_dll(self.fx, 'fail').value = 1
        self.assertEqual(self.fx.apply(0x4000, 1), 0)
        self.assertEqual(bytes(self.site), GAME)
        self.assertEqual(self.metric('writes'), 2)

    def test_failed_rollback_is_fatal(self):
        self.site[:] = HD
        C.c_int.in_dll(self.fx, 'fail').value = 2
        self.assertEqual(self.fx.apply(0x8000, 1), -1)
        self.assertEqual(self.metric('writes'), 2)
