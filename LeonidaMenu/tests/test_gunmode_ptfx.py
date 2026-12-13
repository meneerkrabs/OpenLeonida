"""Impact FX asset table and the particle request lifecycle of gunmode_ptfx.c (host).

v0.6 source pinned here: leonida06-menu.elf, FUN_0019d04b (.text 0x9d04b..0x9d10e) and the call site of
"Gun modes and aim > Impact FX" (.text 0x97cfb..0x97d47, table .data.rel.ro 0x1022d0). Handler addresses are the
runtime values (v0.6 image offset + 0x400000). Every address and every table word the module defines is read
back from the v0.6 binary in the evidence tests at the end."""
import ctypes as C
import json
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parents[1]
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]

LOADED = 0x70d25f0   # hash 6EC70A299A448D0D, v0.6 0x9d06e: dictionary loaded, result bit 0
USE = 0x6f4f880       # hash 3DCB22ED5EF24F80, v0.6 0x9d096: dictionary selected
START = 0x6f4f730     # hash AEF262DAD70A4BA1, v0.6 0x9d0dd: 11 slots
REQUEST = 0x70d2140   # hash 43F2B1700D4DCAC4, v0.6 0x9d0fe: dictionary requested

TABLE = 0x1022d0     # .data.rel.ro, 12 entries {dict, ptfx}
CHOICES = ['Off', 'Firework', 'Flashbang', 'RPG blast', 'Sparks', 'Electric', 'Embers', 'Blood burst', 'Glass',
           'Dust', 'Sand', 'Water']

STUB = r"""
#include <stdint.h>
#include <string.h>
#include "fx.h"
#include "gunmode_ptfx.h"

typedef struct { uint64_t handler, args[12]; int slots; } Rec;
static Rec g_rec[64];
static int g_rec_n;
static int g_loaded;
void stub_reset(void) { g_rec_n = 0; g_loaded = 0; }
void stub_loaded(int on) { g_loaded = on; }
int stub_count(void) { return g_rec_n; }
uint64_t stub_handler(int n) { return g_rec[n].handler; }
uint64_t stub_arg(int n, int i) { return g_rec[n].args[i]; }
int stub_slots(int n) { return g_rec[n].slots; }

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	Rec* r = &g_rec[g_rec_n++];
	r->handler = handler; r->slots = slots;
	for (int i = 0; i < slots && i < 12; ++i) r->args[i] = args ? args[i] : 0;
	if (out) for (int i = 0; i < 4; ++i) out[i] = 0;
	if (handler == 0x70d25f0u) out[0] = g_loaded ? 3u : 0u; /* FUN_0015d01a keeps bit 0 only */
}
uint64_t fx_float(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
uint64_t fx_xy(float x, float y) { uint32_t a = (uint32_t)fx_float(x), b = (uint32_t)fx_float(y); return a | ((uint64_t)b << 32); }
FxVec3 fx_vec3(const uint64_t out[4]) { FxVec3 v; memcpy(&v, out, 12); return v; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* out) { (void)out; return 0; }
int fx_coords(FxEntity e, FxVec3* out) { (void)e; (void)out; return 0; }
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; return 0; }
uint32_t fx_read32(uintptr_t a) { return *(uint32_t*)a; }
uint64_t fx_read64(uintptr_t a) { return *(uint64_t*)a; }
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'ptfx.so'
    p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC), '-shared', '-fPIC',
                        '-DGUNMODE_PTFX_TEST', str(SRC / 'gunmode_ptfx.c'), str(stub), '-o', str(lib)],
                       capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


def elf_bytes(vaddr, n):
    data = ELF.read_bytes()
    for v, off, size in SEGS:
        if v <= vaddr < v + size:
            return data[off + vaddr - v:off + vaddr - v + n]
    raise AssertionError('v0.6 0x%x is outside the menu-ELF segments' % vaddr)


class Ptfx(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.lib = build(cls.tmp.name)
        cls.lib.gunmode_ptfx_fire.argtypes = [C.c_uint32, C.c_uint32, FxVec3, C.c_float, C.c_float, C.c_float,
                                              C.c_uint32]
        cls.lib.gunmode_ptfx_fire.restype = C.c_int
        cls.lib.gunmode_ptfx_impact.argtypes = [C.c_int32, FxVec3, C.c_uint32]
        cls.lib.gunmode_ptfx_impact.restype = C.c_int
        cls.lib.stub_loaded.argtypes = [C.c_int]
        for name in ('stub_handler', 'stub_arg'):
            getattr(cls.lib, name).restype = C.c_uint64
        cls.lib.stub_arg.argtypes = [C.c_int, C.c_int]
        cls.lib.stub_handler.argtypes = [C.c_int]
        cls.lib.stub_count.restype = C.c_int
        cls.lib.stub_slots.restype = C.c_int
        cls.lib.stub_slots.argtypes = [C.c_int]
        cls.lib.gunmode_ptfx_started.restype = C.c_int

    def setUp(self):
        self.lib.stub_reset()
        self.lib.gunmode_ptfx_reset()

    def calls(self):
        lib, out = self.lib, []
        for i in range(lib.stub_count()):
            out.append((lib.stub_handler(i), [lib.stub_arg(i, k) for k in range(lib.stub_slots(i))]))
        return out

    def fire(self, loaded, frame, dict_=0x4f527c3c, ptfx=0x11326bbc):
        self.lib.stub_loaded(loaded)
        started = self.lib.gunmode_ptfx_fire(dict_, ptfx, FxVec3(1.5, -2.25, 30.5), 0.25, -1.0, 0.3, frame)
        return started, self.calls()

    def test_table_is_the_v06_table_and_names_follow_the_choice_list(self):
        lib = self.lib
        base = C.addressof(C.c_uint32.in_dll(lib, 'kGunmodeImpactFx')) if hasattr(C, 'c_uint32') else 0
        words = (C.c_uint32 * 24).from_address(base)
        raw = elf_bytes(TABLE, 12 * 8)
        want = struct.unpack('<24I', raw)
        self.assertEqual(list(words), list(want))
        self.assertEqual(want[0:2], (0, 0))                       # 0 Off
        self.assertEqual(want[2:4], (0x4f527c3c, 0x52c2791f))    # 1 Firework = the "Firework muzzle" effect
        self.assertEqual(want[22:24], (0xc0fe6b9a, 0x03d2c5f7))  # 11 Water
        self.assertEqual(len(CHOICES), 12)

    def test_missing_dictionary_is_requested_on_every_16th_frame_only(self):
        for frame, requests in ((15, 0), (16, 1), (31, 0), (48, 1), (0, 1)):
            self.lib.stub_reset()
            started, calls = self.fire(0, frame)
            self.assertEqual(started, 0, frame)
            handlers = [c[0] for c in calls]
            self.assertEqual(handlers.count(REQUEST), requests, frame)
            self.assertEqual(handlers[0], LOADED)
            self.assertNotIn(USE, handlers)
            self.assertNotIn(START, handlers)
            self.assertEqual(calls[0][1], [0x4f527c3c, 0])        # FUN_0015d01a: {dict, 0}, two slots
            for call in calls:
                self.assertEqual(call[1], [0x4f527c3c, 0])

    def test_loaded_dictionary_is_selected_then_the_effect_starts_with_11_slots(self):
        started, calls = self.fire(1, 7)
        self.assertEqual(started, 1)
        self.assertEqual([c[0] for c in calls], [LOADED, USE, START])
        self.assertEqual([c[1] for c in calls[:2]], [[0x4f527c3c, 0]] * 2)
        args = calls[2][1]
        self.assertEqual(len(args), 11)
        self.assertEqual(args[0], 0x11326bbc)                    # slot 0: the particle name hash only
        self.assertEqual(args[1], u32(1.5) | (u32(-2.25) << 32))  # slot 1: x | y
        self.assertEqual(args[2], u32(30.5))                      # slot 2: z, high dword 0
        self.assertEqual(args[3], u32(0.25))                      # slot 3: first rotation float
        self.assertEqual(args[4], u32(-1.0))                      # slot 4: second rotation float
        self.assertEqual(args[5], u32(0.3))                       # slot 5: scale
        self.assertEqual(args[6:], [0] * 5)                       # .text 0x9d076: the rest zeroed
        self.assertEqual(self.lib.gunmode_ptfx_started(), 1)

    def test_impact_choice_range_rotation_and_scale(self):
        pos = FxVec3(4.0, 5.0, 6.0)
        for choice in (0, -3, 12, 99):
            self.lib.stub_reset()
            self.assertEqual(self.lib.gunmode_ptfx_impact(choice, pos, 16), 0)  # .text 0x97d02..0x97d12
            self.assertEqual(self.calls(), [])
        raw = struct.unpack('<24I', elf_bytes(TABLE, 96))
        for choice in range(1, 12):
            self.lib.stub_reset()
            self.lib.stub_loaded(1)                                # the dictionary is there: start, no request
            self.assertEqual(self.lib.gunmode_ptfx_impact(choice, pos, 16), 1, CHOICES[choice])
            handlers = [c[0] for c in self.calls()]
            self.assertEqual(handlers, [LOADED, USE, START], CHOICES[choice])
            self.assertEqual(self.calls()[1][1], [raw[2 * choice], 0])
            args = self.calls()[2][1]
            self.assertEqual(args[0], raw[2 * choice + 1], CHOICES[choice])
            self.assertEqual(args[1:6], [u32(4.0) | (u32(5.0) << 32), u32(6.0), 0, 0, u32(1.0)])

    def test_verify_tool_reports_no_mismatch(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        out = subprocess.run(['python3', str(REPO / 'tools' / 'v06_port.py'), '--verify',
                              str(SRC / 'gunmode_ptfx.c'), '--elf', str(ELF)], capture_output=True, text=True,
                             timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(json.loads(out.stdout)['mismatches'], [])

    def test_every_native_is_the_v06_dispatcher_immediate_plus_bias(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        text = (SRC / 'gunmode_ptfx.c').read_text()
        sites = {0x9d06e: LOADED, 0x9d096: USE, 0x9d0dd: START, 0x9d0fe: REQUEST}
        for site, want in sites.items():
            code = elf_bytes(site, 5)
            self.assertEqual(code[0], 0xbf, 'mov imm32 to edi at v0.6 0x%x' % site)
            self.assertEqual(struct.unpack_from('<I', code, 1)[0] + 0x400000, want, 'v0.6 0x%x' % site)
        for name, value, cited in re.findall(r'#define\s+(H_\w+)\s+0x([0-9a-fA-F]+)u\s*/\*.*?v0\.6\s+0x([0-9a-f]+)',
                                             text):
            self.assertEqual(int(value, 16), sites[int(cited, 16)], name)
        self.assertEqual(len(re.findall(r'#define\s+H_\w+', text)), 4)

    def test_request_period_and_impact_scale_are_the_v06_operands(self):
        if not ELF.exists():
            self.skipTest('v0.6 menu-ELF not on this machine')
        self.assertEqual(elf_bytes(0x9d0e9, 2), b'\xf7\x05')        # test dword [rip + ..], imm32
        self.assertEqual(struct.unpack('<I', elf_bytes(0x9d0ef, 4))[0], 0xf)  # (frame & 0xf) == 0: period 16
        self.assertEqual(struct.unpack('<f', elf_bytes(0xd3650, 4))[0], 1.0)   # vmovss xmm2, [0xd3650]


def u32(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


class FxVec3(C.Structure):
    _fields_ = [('x', C.c_float), ('y', C.c_float), ('z', C.c_float)]


if __name__ == '__main__':
    unittest.main()
