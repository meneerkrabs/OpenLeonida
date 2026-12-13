"""Mission Replay (v0.6 p215/p216/p217): pins addresses, slots, constants and tables of
src/mission_extra.c against the unpacked v0.6 menu-ELF, and runs the pure logic on the host.

ELF: LEONIDA06_MENU_ELF or ~/.hermes/cache/scratch/leonida06-menu.elf (ELF-dependent tests skip without it).
"""
import ctypes as C
import os
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parent.parent
ELF = pathlib.Path(os.environ.get('LEONIDA06_MENU_ELF',
                                  pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'))
CLANG = pathlib.Path('/opt/homebrew/opt/llvm@23/bin/clang')
OBJDUMP = pathlib.Path('/opt/homebrew/opt/llvm@23/bin/llvm-objdump')
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
BIAS = 0x400000

BRIDGE = r'''
#include <string.h>
#include "mission_extra.h"
/* sparse game memory: up to 16 regions */
static struct { uint64_t base; uint8_t* p; unsigned n; } reg[16]; static int nreg;
void mem_map(uint64_t base, const uint8_t* p, unsigned n) {
    static uint8_t pool[1 << 16]; static unsigned used;
    memcpy(pool + used, p, n); reg[nreg].base = base; reg[nreg].p = pool + used; reg[nreg].n = n; ++nreg; used += n;
}
void mem_clear(void) { nreg = 0; }
static int rd(uint64_t a, void* o, unsigned n) {
    for (int i = 0; i < nreg; ++i) if (a >= reg[i].base && a + n <= reg[i].base + reg[i].n) { memcpy(o, reg[i].p + (a - reg[i].base), n); return 1; }
    memset(o, 0, n); return 0;
}
uint64_t fx_read64(uintptr_t a) { uint64_t v; rd(a, &v, 8); return v; }
uint32_t fx_read32(uintptr_t a) { uint32_t v; rd(a, &v, 4); return v; }
int b_slot_flag(int s) { return mx_slot_flag(s); }
uint32_t b_slot_hash(int s) { return mx_slot_hash(s); }
int b_menu_row(int row, uint32_t* o) { MxRow r; if (!mx_menu_row(row, &r)) return 0;
    o[0] = r.type; o[1] = r.page; o[2] = (uint32_t)r.arg; o[3] = r.hash; o[4] = r.row_hash; return 1; }
const char* b_menu_text(int row) { static MxRow r; mx_menu_row(row, &r); return r.text; }
int b_list_row(int ch, int row, int st, uint32_t* o) { MxRow r; if (!mx_list_row(ch, row, st, &r)) return 0;
    o[0] = r.type; o[1] = r.page; o[2] = (uint32_t)r.arg; o[3] = r.hash; o[4] = r.row_hash; return 1; }
const char* b_list_text(int ch, int row, int st) { static MxRow r; mx_list_row(ch, row, st, &r); return r.text; }
int b_call(int kind, int flag, uint32_t key, uint64_t k0, uint64_t k1, uint64_t* o) {
    MxCall c; int r = mx_replay_call(kind, flag, key, k0, k1, &c);
    o[0] = c.handler; o[1] = (uint64_t)c.slots; o[2] = c.args[0]; o[3] = c.args[1]; o[4] = c.args[2]; return r; }
'''


def vread(d, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return d[off + va - v: off + va - v + n]
    raise KeyError(hex(va))


def cstr(d, va):
    return vread(d, va, 64).split(b'\0')[0].decode()


class MissionExtra(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        folder = pathlib.Path(tmp.name)
        (folder / 'bridge.c').write_text(BRIDGE)
        lib = folder / 'mx.so'
        subprocess.run(['cc', '-shared', '-fPIC', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        str(folder / 'bridge.c'), str(SRC / 'mission_extra.c'),
                        str(SRC / 'tables' / 'mission_replay_data.c'), '-o', str(lib)],
                       check=True, timeout=60)
        cls.lib = C.CDLL(str(lib))
        cls.lib.mx_status.argtypes = [C.c_int, C.c_int, C.c_int, C.c_void_p]
        cls.lib.mx_table_find.argtypes = [C.c_size_t, C.c_uint32, C.c_uint32, C.c_int]
        cls.lib.mx_table_find.restype = C.c_size_t
        cls.lib.mx_stat_word.argtypes = [C.c_uint32]
        cls.lib.mx_stat_word.restype = C.c_int32
        cls.lib.mx_slot_hash.restype = C.c_uint32
        cls.lib.mx_status_text.restype = C.c_char_p
        cls.lib.mx_chapter_label.restype = C.c_char_p
        cls.lib.mx_message.restype = C.c_char_p
        cls.lib.b_menu_text.restype = C.c_char_p
        cls.lib.b_list_text.restype = C.c_char_p
        cls.lib.mem_map.argtypes = [C.c_uint64, C.c_char_p, C.c_uint]
        cls.d = ELF.read_bytes() if ELF.exists() else None

    def setUp(self):
        self.lib.mem_clear()

    # ---------------------------------------------------------------- pure C
    def test_page_constants_and_rows(self):
        h = (SRC / 'mission_extra.h').read_text()
        for name, val in (('MX_PAGE_MENU', 0xd7), ('MX_PAGE_LIST', 0xd8), ('MX_PAGE_DETAIL', 0xd9),
                          ('MX_MENU_ROWS', 10), ('MX_DETAIL_ROWS', 8), ('MX_ROW_HASH', 0x2dfb2f6a),
                          ('MX_RESTORE_HASH', 0xc9bcb24a), ('MX_RESTORE_ACTION', 0x48), ('MX_RESTORE_ARG', 2),
                          ('MX_STATS_TABLE', 0xc759118), ('MX_STATS_ELEM', 0xd0), ('MX_STATS_WORD', 0x18),
                          ('MX_SAVE_TABLE', 0xc754bb8), ('MX_SAVE_SCAN', 0xc754770), ('MX_STORY_TABLE', 0xb5424a0),
                          ('MX_FLAG_TABLE', 0xb424d90), ('MX_STATUS_REFRESH', 0x1f), ('MX_SLOTS', 145),
                          ('MX_G_STATE', 0x118e30), ('MX_G_ROW', 0x118e34), ('MX_G_CHAPTER', 0x118e40),
                          ('MX_G_RECORD', 0x118e44), ('MX_G_MSG', 0x118ed8), ('MX_STATUS_CACHE', 0x13eaf0),
                          ('MX_TBL_RECORDS', 0xf9380), ('MX_TBL_FLAGS', 0xf9090), ('MX_TBL_HASHES', 0xf9130),
                          ('MX_TBL_CHAPTERS', 0xd1e10), ('MX_TBL_STATUS', 0xd1dd0), ('MX_PROBE_MAGIC', 0x72b3ff4),
                          ('MX_NATIVE_KIND1', 0x71cc990), ('MX_NATIVE_KIND2', 0x6f36ac0),
                          ('MX_NATIVE_OFF', 0x6f36ea0), ('MX_NATIVE_ON', 0x6f378f0),
                          ('MX_NATIVE_PLAYER_ID', 0x707c550), ('MX_NATIVE_PLAYER_PROBE', 0x707c8d0)):
            m = re.search(r'#define\s+%s\s+(0x[0-9a-fA-F]+|\d+)u?\b' % name, h)
            self.assertIsNotNone(m, name)
            self.assertEqual(int(m.group(1), 0), val, name)

    def test_p215_rows(self):
        out = (C.c_uint32 * 5)()
        for row, (arg, label) in enumerate([(1, b'Chapter 1'), (2, b'Chapter 2'), (3, b'Chapter 3'),
                                            (4, b'Chapter 4'), (5, b'Chapter 5'), (0, b'Other missions')]):
            self.assertEqual(self.lib.b_menu_row(row, out), 1)
            self.assertEqual(list(out), [1, 0xd8, arg, 0, 0x2dfb2f6a], row)
            self.assertEqual(self.lib.b_menu_text(row), label)
        self.lib.b_menu_row(6, out); self.assertEqual((out[0], self.lib.b_menu_text(6)), (5, b'none'))
        self.lib.b_menu_row(7, out); self.assertEqual((out[0], self.lib.b_menu_text(7)), (5, b'Status'))
        self.lib.b_menu_row(8, out)
        self.assertEqual((out[0], out[2], out[4], self.lib.b_menu_text(8)), (0, 2, 0xc9bcb24a, b'Restore'))
        self.lib.b_menu_row(9, out); self.assertEqual(self.lib.b_menu_text(9), b'Back up your save first')
        self.assertEqual(self.lib.b_menu_row(10, out), 0)
        self.assertEqual(self.lib.mx_chapter_arg(6), -1)

    def test_chapter_lists(self):
        self.assertEqual([self.lib.mx_list_count(c) for c in range(6)], [5, 23, 16, 31, 24, 12])
        self.assertEqual(self.lib.mx_list_count(6), 0)
        out = (C.c_uint32 * 5)()
        self.assertEqual(self.lib.mx_list_record(0, 0), 40)
        self.assertEqual(self.lib.mx_list_record(1, 0), 0)
        self.assertEqual(self.lib.mx_list_record(1, 23), -1)
        for st, txt in enumerate([b'...', b'Not replayable', b'Not done', b'Done', b'Several endings',
                                  b'Replay on', b'Locked']):
            self.assertEqual(self.lib.b_list_row(1, 0, st, out), 1)
            self.assertEqual(self.lib.b_list_text(1, 0, st), txt)
        # row: type 1, page 0xd9, arg = record, label hash = hash1 (0xa0c65 reads table+4)
        self.lib.b_list_row(1, 0, 2, out)
        self.assertEqual([out[0], out[1], out[2], out[4]], [1, 0xd9, 0, 0x2dfb2f6a])
        self.assertEqual(out[3], 0x62131f35)
        self.assertEqual(self.lib.mx_list_label_hash(0), 0x62131f35)

    def test_replay_call_descriptors(self):
        o = (C.c_uint64 * 5)()
        k = self.lib.b_call
        k.argtypes = [C.c_int, C.c_int, C.c_uint32, C.c_uint64, C.c_uint64, C.c_void_p]
        self.assertEqual(k(1, 1, 0, 0x1122, 0x3344, o), 1)
        self.assertEqual(list(o)[:5], [0x71cc990, 3, 0x1122, 0x3344, 1])
        k(2, 0, 0xabcd, 0, 0, o); self.assertEqual(list(o)[:5], [0x6f36ac0, 2, 0xabcd, 0, 0])
        k(0, 0, 0xabcd, 0, 0, o); self.assertEqual(list(o)[:5], [0x6f36ea0, 2, 0xabcd, 7, 0])
        k(0, 1, 0xabcd, 0, 0, o); self.assertEqual(list(o)[:5], [0x6f378f0, 2, 0xabcd, 7, 0])
        k(5, 1, 0xabcd, 0, 0, o); self.assertEqual(list(o)[:5], [0x6f378f0, 2, 0xabcd, 10, 0])
        k(5, 0, 0xabcd, 0, 0, o); self.assertEqual(list(o)[:5], [0x6f36ea0, 2, 0xabcd, 10, 0])
        self.assertEqual(k(3, 1, 1, 0, 0, o), 0)
        self.assertEqual(list(o)[:2], [0, 0])

    def test_inert_rows(self):
        self.assertEqual(self.lib.mx_replay_request(0), 3)
        self.assertEqual(self.lib.mx_restore_request(), 4)

    def test_status_logic_on_synthetic_memory(self):
        # swiss table at 0xc759118: header u32 groups=1, base ptr at +8; group = 16 ctrl + 16 * 0xd0
        base = 0x20000000
        stat = struct.pack('<IIQ', 1, 0, base)
        rec = 2                       # record 2: start 2, slots 3, chapter 1, unlocked
        keys = [self.lib.mx_slot_hash(s) for s in range(2, 5)]
        ctrl = bytearray([0x80] * 16)
        elems = bytearray(16 * 0xd0)

        def put(i, key, word):
            ctrl[i] = key & 0x7f
            struct.pack_into('<II', elems, i * 0xd0, key, 0)
            struct.pack_into('<I', elems, i * 0xd0 + 0x18, word)
        put(0, keys[0], 0x80)         # done
        put(1, keys[1], 0x00)         # not done
        put(2, keys[2], 0x80)         # done -> several
        self.lib.mem_map(0xc759118, stat, len(stat))
        self.lib.mem_map(base, bytes(ctrl) + bytes(elems), 16 + len(elems))
        flags = [self.lib.b_slot_flag(s) for s in range(2, 5)]
        self.assertEqual(flags, [0, 0, 0])
        self.assertEqual(self.lib.mx_stat_word(keys[0]), 0x80)
        self.assertEqual(self.lib.mx_stat_word(0x12345678), -1)
        got = C.c_uint32(0)
        self.assertEqual(self.lib.mx_status(rec, 0, 0, C.byref(got)), 4)      # several endings
        self.assertEqual(got.value, keys[0])
        self.assertEqual(self.lib.mx_status(rec, 1, rec, None), 5)            # replay on
        self.assertEqual(self.lib.mx_status(0, 0, 0, None), 6)                # locked record 0
        ctrl[2] = 0x80                                                        # drop the 2nd done entry
        self.lib.mem_clear()
        self.lib.mem_map(0xc759118, stat, len(stat))
        self.lib.mem_map(base, bytes(ctrl) + bytes(elems), 16 + len(elems))
        self.assertEqual(self.lib.mx_status(rec, 0, 0, None), 3)              # done
        self.lib.mem_clear()
        self.assertEqual(self.lib.mx_status(rec, 0, 0, None), 1)              # no stats -> not replayable

    def test_strings(self):
        self.assertEqual(self.lib.mx_message_count(), 9)
        self.assertEqual(self.lib.mx_message(0), b'Finish or quit the mission first')
        self.assertEqual(self.lib.mx_message(5), b'Restored')

    # ----------------------------------------------------------------- ELF
    @unittest.skipUnless(ELF.exists(), 'v0.6 menu-ELF missing')
    def test_tables_equal_elf(self):
        d = self.d
        flags = vread(d, 0xf9090, 145)
        hashes = struct.unpack('<145I', vread(d, 0xf9130, 145 * 4))
        for s in range(145):
            self.assertEqual(self.lib.b_slot_flag(s), flags[s], s)
            self.assertEqual(self.lib.mx_slot_hash(s), hashes[s], s)
        self.assertEqual(self.lib.b_slot_flag(145), 1)
        for i, want in enumerate(['Other missions', 'Chapter 1', 'Chapter 2', 'Chapter 3', 'Chapter 4', 'Chapter 5']):
            p = struct.unpack('<Q', vread(d, 0xd1e10 + 8 * i, 8))[0]
            self.assertEqual(cstr(d, p), want)
            self.assertEqual(self.lib.mx_chapter_label(i).decode(), want)
        for i in range(7):
            p = struct.unpack('<Q', vread(d, 0xd1dd0 + 8 * i, 8))[0]
            self.assertEqual(self.lib.mx_status_text(i).decode(), cstr(d, p))
        # every record's slots lie in the flat arrays and hash1 equals hashes[start]
        for r in range(111):
            rec = vread(d, 0xf9380 + 24 * r, 24)
            h1, start, slots = struct.unpack_from('<I', rec, 4)[0], rec[0x10], rec[0x11]
            self.assertLessEqual(start + slots, 145)
            self.assertEqual(h1, hashes[start], r)
        for i, s in enumerate(['Finish or quit the mission first', 'Restore the replayed mission first',
                               'Not done on this save', 'Not replayable (story setup)',
                               "Not in this game's story table", 'Restored',
                               'Not now: pause, loading or a cutscene', 'Held back by the story now',
                               'Restored (menu reload)']):
            self.assertEqual(self.lib.mx_message(i).decode(), s)
        self.assertEqual(cstr(d, 0xe9ae5), 'Finish or quit the mission first')
        self.assertEqual(cstr(d, 0xe7b42), 'Restore the replayed mission first')
        self.assertEqual(cstr(d, 0xe2bfb), 'none')
        self.assertEqual(cstr(d, 0xe8324), 'Replayed')
        self.assertEqual(cstr(d, 0xdee13), 'Restore')

    @unittest.skipUnless(ELF.exists() and OBJDUMP.exists(), 'ELF or objdump missing')
    def test_call_sites_in_elf(self):
        def dis(a, b):
            return subprocess.run([str(OBJDUMP), '-d', '--no-show-raw-insn', f'--start-address={a:#x}',
                                   f'--stop-address={b:#x}', str(ELF)], capture_output=True, text=True).stdout
        t = dis(0x63030, 0x630e0)
        for imm in (0x6dcc990, 0x6b36ac0, 0x6b36ea0, 0x6b378f0):     # dispatcher addresses; port = +BIAS
            self.assertIn('$%#x, %%e' % imm, t)
        self.assertIn('pushq\t$0x3\n', t)                            # kind 1 slot count
        self.assertEqual(0x6dcc990 + BIAS, 0x71cc990)
        self.assertIn('$0x6b36ea0, %eax', dis(0x630ae, 0x630c0)); self.assertIn('$0x6b378f0, %edi', dis(0x630ae, 0x630c0))
        self.assertIn('$0xc759118, %edi', dis(0x631b0, 0x631c0)); self.assertIn('$0xd0, %edx', dis(0x631b0, 0x631c0))
        self.assertIn('$0xc754bb8, %edi', dis(0x62fda, 0x63000))
        self.assertIn('$0xb5424a0, %edi', dis(0x63412, 0x63430))
        self.assertIn('$0xb424d90, %edi', dis(0x632e4, 0x63300))
        self.assertIn('cmpq\t$0x6f', dis(0x352f, 0x3540))     # status refresh over 0x6f records
        self.assertIn('$0xd801', dis(0xa0737, 0xa0770))              # p215 chapter row dword
        self.assertIn('$0xd901', dis(0xa0c65, 0xa0ca0))              # p216 row dword
        self.assertIn('$0x2dfb2f6a', dis(0xa0c65, 0xa0cc0))
        self.assertIn('$0xc9bcb24a', dis(0xa102a, 0xa1060))
        self.assertIn('$0x200480000', dis(0xa102a, 0xa1060))
        self.assertIn('$0x6c7c550', dis(0x642d, 0x6440))             # PLAYER_ID, dispatcher address

    @unittest.skipUnless(ELF.exists() and CLANG.exists(), 'ELF or clang missing')
    def test_verify_and_crosscompile(self):
        for f in ('mission_extra.h', 'mission_extra.c'):
            r = subprocess.run(['python3', str(REPO / 'tools/v06_port.py'), '--elf', str(ELF), '--verify',
                                str(SRC / f)], capture_output=True, text=True, timeout=120)
            self.assertIn('"mismatches": []', r.stdout, r.stdout + r.stderr)
        with tempfile.TemporaryDirectory() as t:
            r = subprocess.run([str(CLANG), '-I' + str(SRC), '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding',
                                '-fno-builtin', '-nostdlib', '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi',
                                '-mbmi2', '-Wall', '-Wextra', '-DOL_TICK_RPC', '-DOL_VO_RELAY', '-c',
                                str(SRC / 'mission_extra.c'), '-o', t + '/a.o'], capture_output=True, text=True)
            self.assertEqual((r.returncode, r.stderr), (0, ''))


if __name__ == '__main__':
    unittest.main()
