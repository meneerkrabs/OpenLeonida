"""paint_overlay.c: undo list, replace sequence, Overlay Menu lines (host only)."""
import ctypes as C, pathlib, re, subprocess, tempfile, unittest
HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
STUB = r'''
#include <stdint.h>
#include <string.h>
#include "paint_overlay.h"
typedef struct { uintptr_t a; uint32_t v; } M;
static M mem[64]; static int nm;
void mem_set(uintptr_t a, uint32_t v) { for (int i = 0; i < nm; i++) if (mem[i].a == a) { mem[i].v = v; return; } mem[nm].a = a; mem[nm++].v = v; }
uint32_t mem_get(uintptr_t a) { for (int i = 0; i < nm; i++) if (mem[i].a == a) return mem[i].v; return 0; }
int ncall; uint64_t ch[8]; int cs[8]; uint64_t ca[8][3];
void reset(void) { nm = 0; ncall = 0; }
uint32_t fx_read32(uintptr_t a) { return mem_get(a); }
uint64_t fx_read64(uintptr_t a) { return (uint64_t)mem_get(a) | ((uint64_t)mem_get(a + 4) << 32); }
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t o[4]) { (void)o; if (ncall < 8) { ch[ncall] = h; cs[ncall] = n; for (int i = 0; i < 3; i++) ca[ncall][i] = a[i]; ncall++; } }
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n) { (void)n; if (f == 0xaccc70u) return ((const uint64_t*)(uintptr_t)a[0])[0] ? 0x10000 : 0; if (f == 0xa9cb50u) return 0x40000; return 0; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
'''
class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        d = tempfile.mkdtemp(); (pathlib.Path(d) / 'stub.c').write_text(STUB)
        so = d + '/po.so'
        subprocess.check_call(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC', '-I' + str(SRC),
                               str(SRC / 'paint_overlay.c'), str(SRC / 'bullets_paint.c'), d + '/stub.c', '-o', so,
                               ] , stderr=subprocess.STDOUT) if False else None
        # bullets_paint.c needs more fx symbols; provide them in a second stub chunk
        extra = r'''
#include "fx.h"
uint64_t fx_float(float v) { uint32_t u; __builtin_memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { (void)x; (void)y; return 0; }
FxVec3 fx_vec3(const uint64_t o[4]) { (void)o; FxVec3 v = {0,0,0}; return v; }
int fx_player(FxEntity* o) { (void)o; return 0; }
void fx_sound_fail(void) {}
void fx_sound_ok(void) {}
void fx_write32(uintptr_t a, uint32_t v) { (void)a; (void)v; }
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; }
'''
        (pathlib.Path(d) / 'extra.c').write_text(extra)
        subprocess.check_call(['cc', '-std=gnu17', '-Wall', '-Wextra', '-shared', '-fPIC', '-I' + str(SRC),
                               str(SRC / 'paint_overlay.c'), str(SRC / 'bullets_paint.c'), d + '/stub.c', d + '/extra.c', '-o', so])
        cls.L = C.CDLL(so)
        cls.L.po_blocker.restype = C.c_char_p
        cls.L.po_ovl_colour.restype = C.c_uint32

    def setUp(self): self.L.reset()

    def u(self): 
        class U(C.Structure): _fields_ = [('h', C.c_uint64 * 2), ('cat', C.c_int32 * 24), ('prev', C.c_int32 * 24), ('n', C.c_int32)]
        return U()

    def test_undo(self):
        u = self.u(); h = (C.c_uint64 * 2)(7, 0); h2 = (C.c_uint64 * 2)(8, 0)
        self.assertEqual(self.L.po_undo_find(C.byref(u), h, 5), -1)
        self.assertEqual(self.L.po_undo_push(C.byref(u), h, 5, 111), 1)
        self.assertEqual(self.L.po_undo_push(C.byref(u), h, 5, 222), 0)   # already present: first value kept
        self.assertEqual(u.prev[0], 111)
        self.assertEqual(self.L.po_undo_find(C.byref(u), h, 5), 0)
        self.assertEqual(self.L.po_undo_find(C.byref(u), h2, 5), -1)      # other vehicle clears the list
        self.assertEqual(u.n, 0)
        for i in range(24): self.assertEqual(self.L.po_undo_push(C.byref(u), h2, 100 + i, i), 1)
        self.assertEqual(self.L.po_undo_push(C.byref(u), h2, 999, 1), 0)  # 0x18 full

    def test_replace(self):
        class E(C.Structure): _fields_ = [('s', C.c_uint64 * 2)]
        veh = E(); veh.s[0] = 7
        u = self.u()
        data, obj = 0x40000, 0x10000
        self.L.mem_set(obj + 0x9c, 1)
        # one installed entry: list at 0x50000, entry 0x51000, category 0x52000 with hash at +0xc, token at +0x1c
        self.L.mem_set(data + 0x304, 1); self.L.mem_set(data + 0x308, 0x50000)
        self.L.mem_set(0x50000, 0x51000); self.L.mem_set(0x51000 + 0x10, 0x52000)
        self.L.mem_set(0x52000 + 0xc, 0x1b060a0c); self.L.mem_set(0x51000 + 0x1c, 0xabc)
        self.assertEqual(self.L.po_paint_replace(C.byref(u), veh, 114, 0xabc), 0)       # same token
        self.assertEqual(self.L.po_paint_replace(C.byref(u), veh, 114, 0xdef), 2)
        self.assertEqual(list((C.c_uint64 * 8).in_dll(self.L, 'ch'))[:2], [0x71a0790, 0x7193a60])
        self.assertEqual((C.c_uint64 * 24).in_dll(self.L, 'ca')[2], 0xabc)
        self.assertEqual(u.n, 0)                                                        # arg 114 > 0x6e: not in the undo list
        self.L.mem_set(0x52000 + 0xc, 0x805d8f10)                                       # livery (arg 84) is recorded
        self.assertEqual(self.L.po_paint_replace(C.byref(u), veh, 84, 0x111), 2)
        self.assertEqual(u.n, 1); self.assertEqual(u.cat[0] & 0xffffffff, 0x805d8f10); self.assertEqual(u.prev[0], 0xabc)
        self.assertEqual(self.L.po_paint_replace(C.byref(u), veh, 5, 1), -1)            # unknown arg
        empty = E()
        self.assertEqual(self.L.po_paint_replace(C.byref(u), empty, 114, 1), -1)

    def test_overlay(self):
        self.assertEqual(self.L.po_ovl_active(0, 0, 0, 0), 0)
        self.assertEqual(self.L.po_ovl_active(1, 0, 1, 1), 3)
        self.assertEqual(self.L.po_ovl_colour(60), 0x5ce07a)
        self.assertEqual(self.L.po_ovl_colour(0x1b), 0xffc83c)
        self.assertEqual(self.L.po_ovl_colour(0x13), 0xff4b4b)
        self.assertEqual(self.L.po_ovl_colour(0xffff), 0x5ce07a)
        b = C.create_string_buffer(32)
        self.assertEqual(self.L.po_frame_text(b, 1, 166), 9); self.assertEqual(b.value, b'  16.6 ms')
        self.assertEqual(self.L.po_frame_text(b, 0, 166), 0); self.assertEqual(b.value, b'')

    def test_rows_and_blockers(self):
        class R(C.Structure): _fields_ = [('row', C.c_char_p), ('w', C.c_uint32), ('s', C.c_uint32), ('b', C.c_char_p)]
        t = (R * 5).in_dll(self.L, 'g_poOvl')
        self.assertEqual([r.w for r in t], [0x184fa0, 0x184fa4, 0x184fa8, 0x184fac, 0x184fb0])
        self.assertEqual([r.row for r in t], [b'FPS', b'Frame time (ms)', b'CPU temperature', b'GPU temperature', b'Fan speed'])
        for i in range(5): self.assertTrue(self.L.po_blocker(i))

    def test_source_defines(self):
        txt = (SRC / 'paint_overlay.c').read_text()
        self.assertEqual(int(re.search(r'H_ITEM_REMOVE (0x[0-9a-f]+)', txt).group(1), 16), 0x71a0790)
        self.assertEqual(int(re.search(r'H_ITEM_ADD (0x[0-9a-f]+)', txt).group(1), 16), 0x7193a60)

if __name__ == '__main__': unittest.main()
