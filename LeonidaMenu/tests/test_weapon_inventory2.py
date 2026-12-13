"""Pins addresses, slots and constants of weapon_inventory2.c (host only)."""
import ctypes as C, pathlib, re, subprocess, tempfile, unittest
HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
TXT = (SRC / 'weapon_inventory2.c').read_text()

def define(n):
    return int(re.search(r'#define %s\s+(0x[0-9a-fA-F]+)' % n, TXT).group(1), 16)

class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        d = tempfile.mkdtemp(); so = d + '/wi.so'
        subprocess.check_call(['cc', '-shared', '-fPIC', '-I', str(SRC), str(SRC / 'weapon_inventory2.c'), '-o', so])
        cls.L = C.CDLL(so)
        cls.L.wi_blocker.restype = C.c_char_p

    def test_addresses_and_constants(self):
        self.assertEqual(define('H_EQUIP_SCAN'), 0x7181b10)   # 0x6d81b10 + 0x400000
        self.assertEqual(define('H_GIVE'), 0x717ebc0)
        self.assertEqual(define('H_QUEUE_PROBE'), 0x717eb00)
        self.assertEqual(define('H_CARRY_NOTE'), 0x717cbc0)
        self.assertEqual(define('K_CARRY_SLOT'), 0x40)
        self.assertEqual(define('K_CARRY_OFF'), 0x3c4)
        self.assertEqual(define('K_CONFIRM_TICKS'), 0x59)
        self.assertEqual(define('K_PROXY_ID'), 0x8171d92)
        self.assertEqual(define('K_PROXY_MAGIC'), 0xa72fa80)

    def test_lanes(self):
        ped = (C.c_uint64 * 2)(7, 9); a = (C.c_uint64 * 3)(); g = (C.c_uint64 * 8)()
        self.L.wi_equip_scan_args(a, ped); self.L.wi_give_args(g, ped, 0xabc)
        self.assertEqual(list(a), [7, 9, 1])
        self.assertEqual(list(g), [7, 9, 0xabc, 1, 0, 0, 1, 0])

    def test_hud_roundtrip(self):
        class H(C.Structure): _fields_ = [('w', C.c_void_p), ('id', C.c_uint32), ('v', C.c_uint32), ('a', C.c_uint32), ('b', C.c_uint32)]
        w = (C.c_uint32 * 0x100)(); w[0x254 // 4] = 5; w[0x258 // 4] = 6
        h = H()
        self.assertEqual(self.L.wi_hud_claim(C.byref(h), w, 3, 99), 1)
        self.assertEqual((w[0x254 // 4], w[0x258 // 4]), (99, 99))
        self.assertEqual(self.L.wi_hud_restore(C.byref(h), w), 1)
        self.assertEqual((w[0x254 // 4], w[0x258 // 4]), (5, 6))
        self.assertEqual(self.L.wi_hud_restore(C.byref(h), w), 0)

    def test_carry(self):
        class Cy(C.Structure): _fields_ = [('i', C.c_void_p), ('s', C.c_uint32 * 2)]
        info = (C.c_uint32 * 0x100)(); info[0x3c4 // 4] = 3; info[0x3c8 // 4] = 4
        c = Cy()
        self.assertEqual(self.L.wi_carry_apply(C.byref(c), info), 1)
        self.assertEqual((info[0x3c4 // 4], info[0x3c8 // 4]), (0x40, 0x40))
        self.assertEqual(self.L.wi_carry_restore(C.byref(c), info), 1)
        self.assertEqual((info[0x3c4 // 4], info[0x3c8 // 4]), (3, 4))

    def test_bitset(self):
        class O(C.Structure): _fields_ = [('b', C.c_uint32 * 4), ('id', C.c_uint64)]
        o = O(); has = (C.c_uint8 * 0x6f)()
        self.assertEqual(self.L.wi_owned_save(C.byref(o), has, 5), 0)
        self.assertEqual(o.id, 0)
        has[0] = has[0x6e] = has[33] = 1
        self.assertEqual(self.L.wi_owned_save(C.byref(o), has, 5), 3)
        self.assertEqual((o.b[0], o.b[1], o.b[3]), (1, 2, 1 << 14))
        self.assertEqual(self.L.wi_owned_can_restore(C.byref(o), 5), 1)
        self.assertEqual(self.L.wi_owned_can_restore(C.byref(o), 6), 0)

    def test_removable_and_blockers(self):
        r = [i for i in range(0x6f) if self.L.wi_removable(i)]
        self.assertEqual(len(r), 0x6f - 4 - 8)
        for row in (1, 2, 3, 4, 5, 6, 7, 8): self.assertTrue(self.L.wi_blocker(row))
        self.assertIn(b'0x8171d92', self.L.wi_blocker(8))

if __name__ == '__main__':
    unittest.main()
