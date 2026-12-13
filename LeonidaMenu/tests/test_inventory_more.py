"""inventory_more.c: pins addresses, slots, tables (re-read from the v0.6 ELF) and helper logic (host only)."""
import ctypes as C, pathlib, re, struct, subprocess, tempfile, unittest
HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
TXT = (SRC / 'inventory_more.c').read_text()
STUB = r'''
#include <stdint.h>
#include <string.h>
#include "inventory_more.h"
typedef struct { uintptr_t a; uint32_t v; } M;
static M mem[256]; static int nm;
void mem_set(uintptr_t a, uint32_t v) { for (int i = 0; i < nm; i++) if (mem[i].a == a) { mem[i].v = v; return; } mem[nm].a = a; mem[nm++].v = v; }
uint32_t mem_get(uintptr_t a) { for (int i = 0; i < nm; i++) if (mem[i].a == a) return mem[i].v; return 0; }
int ncall; uint64_t ch[16], ca[16][8]; int cs[16]; uint64_t ret_out0 = 1;
uint64_t plain_ret[8]; int nplain; uint64_t pf[8], pa[8][4];
void reset(void) { nm = 0; ncall = 0; nplain = 0; ret_out0 = 1; memset(plain_ret, 0, sizeof plain_ret); }
void set_plain(int i, uint64_t v) { plain_ret[i] = v; }
uint32_t fx_read32(uintptr_t a) { return mem_get(a); }
uint64_t fx_read64(uintptr_t a) { return (uint64_t)mem_get(a) | ((uint64_t)mem_get(a + 4) << 32); }
void fx_write32(uintptr_t a, uint32_t v) { mem_set(a, v); }
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t o[4]) {
  if (ncall < 16) { ch[ncall] = h; cs[ncall] = n; for (int i = 0; i < n && i < 8; i++) ca[ncall][i] = a[i]; ncall++; }
  if (o) { o[0] = ret_out0; o[1] = o[2] = o[3] = 0; }
}
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n) {
  if (nplain < 8) { pf[nplain] = f; for (int i = 0; i < n && i < 4; i++) pa[nplain][i] = a[i]; }
  uint64_t r = plain_ret[nplain < 8 ? nplain : 7]; nplain++;
  if (f == 0x3d14bf0u) *(uint32_t*)(uintptr_t)a[0] = (uint32_t)r;
  return r;
}
'''
class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        d = tempfile.mkdtemp(); (pathlib.Path(d) / 'stub.c').write_text(STUB)
        so = d + '/im.so'
        subprocess.check_call(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC', '-I' + str(SRC),
                               str(SRC / 'inventory_more.c'), d + '/stub.c', '-o', so])
        cls.L = C.CDLL(so)
        cls.L.wim_missing.restype = C.c_char_p
        cls.L.wim_proxy_find.restype = C.c_size_t
        cls.L.wim_ped_info.restype = C.c_size_t
        cls.L.mem_get.restype = C.c_uint32
        cls.L.wim_grant_amount.restype = C.c_uint32
        cls.L.wim_ammo_room.restype = C.c_uint32

    def setUp(self): self.L.reset()

    def define(self, n): return int(re.search(r'#define %s\s+(0x[0-9a-fA-F]+)' % n, TXT).group(1), 16)

    def test_defines(self):
        for n, v in (('H_HAS_WEAPON', 0x71791b0), ('H_NOTE', 0x7188ca0), ('G_ASSET_LOOKUP', 0x1ed7be0),
                     ('G_OBJ_FROM_ID', 0x1edff60), ('G_MAX_AMOUNT', 0x42b0080), ('G_HAVE', 0x834a90),
                     ('G_GIVE', 0x3d14bf0), ('G_CTX_ARRAY', 0xc71ee78), ('K_CTX_ID', 0x8171d92),
                     ('K_CTX_MAGIC', 0xa72fa80), ('K_GRANT_MAX', 0xfa), ('K_NOTE_TAG', 0x3b8f078a)):
            self.assertEqual(self.define(n), v, n)

    @unittest.skipUnless(ELF.exists(), 'ELF missing')
    def test_tables_match_elf(self):
        data = ELF.read_bytes()
        def rd(va, n):
            for v, o, s in SEGS:
                if v <= va < v + s: return data[o + va - v:o + va - v + n]
        h = (C.c_uint32 * 0x6f).in_dll(self.L, 'kWiHash'); g = (C.c_uint32 * 0x6f).in_dll(self.L, 'kWiHasHash')
        for i in range(0x6f):
            self.assertEqual(h[i], struct.unpack('<I', rd(0xef550 + 0x1c * i, 4))[0])
            self.assertEqual(g[i], struct.unpack('<I', rd(0xf8c20 + 4 * i, 4))[0])
        self.assertEqual(h[0x32], 0x9c7767fe)  # same asset hash as kBpBulletAsset[5]

    def test_index(self):
        self.assertEqual(self.L.wim_index_of_hash(0x63701876), 0)
        self.assertEqual(self.L.wim_index_of_hash(0xd17e2826), 0x6e)
        self.assertEqual(self.L.wim_index_of_hash(0x12345), -1)

    def test_has_weapon_slots(self):
        ped = (C.c_uint64 * 2)(7, 9)
        class E(C.Structure): _fields_ = [('s', C.c_uint64 * 2)]
        e = E(); e.s[0] = 7; e.s[1] = 9
        self.L.ret_out0 = 1
        C.c_uint64.in_dll(self.L, 'ret_out0').value = 0x1f3
        self.assertEqual(self.L.wim_has_weapon(e, 0xabc), 1)
        self.assertEqual(C.c_int.in_dll(self.L, 'cs')[0] if False else (C.c_int * 16).in_dll(self.L, 'cs')[0], 5)
        self.assertEqual((C.c_uint64 * 16).in_dll(self.L, 'ch')[0], 0x71791b0)
        C.c_uint64.in_dll(self.L, 'ret_out0').value = 2
        self.assertEqual(self.L.wim_has_weapon(e, 0xabc), 0)

    def test_grant_amount_fixed_range(self):
        for i in range(0x37, 0x3b): self.assertEqual(self.L.wim_grant_amount(i), 5)

    def test_carry(self):
        info = 0x50000
        self.L.mem_set(info + 0x3c4, 3); self.L.mem_set(info + 0x3c8, 4)
        saved = (C.c_uint32 * 2)()
        self.assertEqual(self.L.wim_carry_forced(info), 0)
        self.L.wim_carry_apply(info, saved)
        self.assertEqual((self.L.mem_get(info + 0x3c4), self.L.mem_get(info + 0x3c8)), (0x40, 0x40))
        self.assertEqual(list(saved), [3, 4])
        self.assertEqual(self.L.wim_carry_restore(info, saved), 1)
        self.assertEqual((self.L.mem_get(info + 0x3c4), self.L.mem_get(info + 0x3c8)), (3, 4))
        self.assertEqual(self.L.wim_carry_restore(info, saved), 0)

    def test_proxy(self):
        base, cnt, ctx = 0x10000, 0xc71ee80, 0x20000
        self.L.mem_set(0xc71ee78, base); self.L.mem_set(0xc71ee78 + 4, 0); self.L.mem_set(cnt, 2)
        e1 = base + 0x10 + 0x18  # second entry
        self.L.mem_set(e1 - 0x10, 0x8171d92); self.L.mem_set(e1, 1)
        self.L.mem_set(e1 - 8, 0x30000); self.L.mem_set(0x30000, ctx)
        self.L.mem_set(ctx, 0xa72fa80)
        self.assertEqual(self.L.wim_proxy_find(), ctx)
        self.L.mem_set(ctx, 0); self.assertEqual(self.L.wim_proxy_find(), 0)
        self.L.mem_set(ctx, 0xa72fa80)
        for i in range(5): self.L.mem_set(ctx + 0x18 + 4 * i, 100 + i)
        sv = (C.c_uint32 * 5)()
        self.assertEqual(self.L.wim_proxy_stage(ctx, 0, 11, 22, sv), 1)
        self.assertEqual([self.L.mem_get(ctx + 0x18 + 4 * i) for i in range(5)], [0x63701876, 11, 0, 22, 0])
        self.L.wim_proxy_restore(ctx, sv)
        self.assertEqual([self.L.mem_get(ctx + 0x18 + 4 * i) for i in range(5)], [100 + i for i in range(5)])
        self.assertEqual(self.L.wim_proxy_stage(0, 0, 0, 0, sv), 0)

    def test_note_slots(self):
        class E(C.Structure): _fields_ = [('s', C.c_uint64 * 2)]
        e = E(); e.s[0] = 7; e.s[1] = 9
        args = (C.c_uint64 * 8)(0, 0, 0, 0, 0x1122334455667788, 0x99aabbccddeeff00)
        self.L.wim_note(e, args)
        self.assertEqual((C.c_uint64 * 16).in_dll(self.L, 'ch')[0], 0x7188ca0)
        self.assertEqual((C.c_int * 16).in_dll(self.L, 'cs')[0], 4)
        self.assertEqual((C.c_uint64 * 128).in_dll(self.L, 'ca')[3], 0x3b8f078a)

    def test_missing(self):
        self.assertIn(b'0x6e52f', self.L.wim_missing(2))
        self.assertIn(b'0x60e3a', self.L.wim_missing(8))
        self.assertEqual(self.L.wim_missing(1), b'')

if __name__ == '__main__': unittest.main()
