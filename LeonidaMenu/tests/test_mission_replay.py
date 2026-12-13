"""Mission Replay: de v0.6-tabel, de groepering per hoofdstuk en de labelcache (host only).

De C-tabel in src/tables/mission_replay_data.c moet exact gelijk zijn aan de bytes in de
uitgepakte v0.6-menu-ELF. Die ELF staat niet in de repo; zet hem neer op het pad in
MENU_ELF of laat de omgevingsvariabele LEONIDA06_MENU_ELF wijzen naar een kopie.
Zonder ELF wordt alleen het C-deel getest.
"""
import ctypes as C
import os
import pathlib
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ELF = pathlib.Path(os.environ.get('LEONIDA06_MENU_ELF',
                                 pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'))

TABLE_VADDR = 0xF9380
TABLE_OFF = 0xFA380     # vaddr 0xf9380 in segment 2 (vaddr 0xbccf0, file offset 0x777456... zie docs)
RECORD = 24
COUNT = 111

STUB = r"""
#include <stdint.h>
#include "globals.h"

LabelEntry g_lbl[64];
bool g_lblQuiet;
int32_t g_lblNext;
"""


def build(tmp):
    stub = pathlib.Path(tmp) / 'stub.c'
    stub.write_text(STUB)
    lib = pathlib.Path(tmp) / 'mr.so'
    p = subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC),
                        '-shared', '-fPIC', str(SRC / 'mission_replay.c'),
                        str(SRC / 'tables/mission_replay_data.c'), str(stub), '-o', str(lib)],
                       capture_output=True, text=True)
    if p.returncode != 0:
        raise AssertionError(p.stderr)
    return C.CDLL(str(lib))


class MrRecord(C.Structure):
    _fields_ = [('hash', C.c_uint32 * 4), ('start', C.c_uint8), ('slots', C.c_uint8),
                ('chapter', C.c_uint8), ('locked', C.c_uint8)]


class MissionReplay(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.lib = build(cls.tmp.name)
        cls.lib.mr_chapter_count.restype = C.c_int
        cls.lib.mr_chapter_row.restype = C.c_int
        cls.lib.mr_chapter_title.restype = C.c_char_p
        cls.lib.mr_title.restype = C.c_char_p
        cls.recs = (MrRecord * COUNT).in_dll(cls.lib, 'mr_records')

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_dekking_alle_records_verdeeld(self):
        counts = [self.lib.mr_chapter_count(c) for c in range(6)]
        self.assertEqual(counts, [5, 23, 16, 31, 24, 12])
        self.assertEqual(sum(counts), COUNT)
        self.assertEqual(self.lib.mr_chapter_count(-1), 0)
        self.assertEqual(self.lib.mr_chapter_count(6), 0)

    def test_rijen_per_hoofdstuk_zijn_compleet(self):
        seen = []
        for chapter in range(6):
            n = self.lib.mr_chapter_count(chapter)
            rows = [self.lib.mr_chapter_row(chapter, r) for r in range(n)]
            self.assertNotIn(-1, rows)
            self.assertEqual(self.lib.mr_chapter_row(chapter, n), -1)
            self.assertEqual(len(set(rows)), len(rows))
            seen += rows
        self.assertEqual(sorted(seen), list(range(COUNT)))     # elke missie precies één keer

    def test_hoofdstuktitels(self):
        self.assertEqual(self.lib.mr_chapter_title(0), b'Other missions')
        self.assertEqual(self.lib.mr_chapter_title(3), b'Chapter 3')
        self.assertEqual(self.lib.mr_chapter_title(9), b'?')

    def test_lockvlag_en_endings(self):
        locked = sum(1 for r in self.recs if r.locked)
        self.assertEqual(locked, 5)
        slots = {}
        for r in self.recs:
            slots[r.slots] = slots.get(r.slots, 0) + 1
        self.assertEqual(slots, {1: 92, 2: 7, 3: 10, 4: 1, 5: 1})
        self.assertEqual(self.lib.mr_slots(2), 3)
        self.assertEqual(self.lib.mr_slots(-1), 0)

    def test_titel_loopt_via_de_labelcache(self):
        lib = self.lib
        C.c_int32.in_dll(lib, 'g_lblNext').value = 0
        C.c_bool.in_dll(lib, 'g_lblQuiet').value = False
        self.assertEqual(lib.mr_title(0, b'...'), b'...')          # nog geen naam: fallback
        self.assertEqual(C.c_int32.in_dll(lib, 'g_lblNext').value, 1)  # alleen de titelhash staat in de wachtrij
        lib.mr_prime_chapter(1)
        # prime zet titel en naam voor elk record van hoofdstuk 1 (23 stuks = 46 slots);
        # de titel van record 0 stond er al in, dus de teller komt op 46
        self.assertEqual(C.c_int32.in_dll(lib, 'g_lblNext').value, 46)
        # de resolver vult slot 0; daarna komt de naam uit de cache
        g_lbl = (C.c_uint32 * 3 * 64).in_dll(lib, 'g_lbl')
        entry = (C.c_char * 56).from_address(C.addressof(g_lbl) + 0)
        struct.pack_into('<Ii', entry, 0, self.recs[0].hash[0], 1)
        entry[8:8 + 6] = b'Bridge'
        self.assertEqual(lib.mr_title(0, b'...'), b'Bridge')
        # buiten bereik: geen crash, wel de fallback
        self.assertEqual(lib.mr_title(-1, b'x'), b'x')
        self.assertEqual(lib.mr_title(COUNT, b'x'), b'x')

    def test_wachtrij_stopt_bij_quietswitch(self):
        lib = self.lib
        C.c_int32.in_dll(lib, 'g_lblNext').value = 0
        C.c_bool.in_dll(lib, 'g_lblQuiet').value = True
        lib.mr_title(1, b'?')
        self.assertEqual(C.c_int32.in_dll(lib, 'g_lblNext').value, 0)

    @unittest.skipUnless(ELF.exists(), 'v0.6-menu-ELF ontbreekt')
    def test_c_tabel_is_gelijk_aan_de_elf(self):
        data = ELF.read_bytes()
        for i in range(COUNT):
            raw = data[TABLE_OFF + i * RECORD:TABLE_OFF + (i + 1) * RECORD]
            h = struct.unpack('<4I', raw[:16])
            r = self.recs[i]
            self.assertEqual(list(r.hash), list(h), f'record {i}: hashes')
            self.assertEqual((r.start, r.slots, r.chapter, r.locked), tuple(raw[16:20]),
                             f'record {i}: vlaggen')

    @unittest.skipUnless(ELF.exists(), 'v0.6-menu-ELF ontbreekt')
    def test_elf_offsets_kloppen_met_de_documentatie(self):
        data = ELF.read_bytes()
        # vaddr 0xf9380 valt in segment 2 (vaddr 0xbccf0, file offset 0x777456)
        self.assertEqual(777456 + (TABLE_VADDR - 0xbccf0), TABLE_OFF)   # 777456 is decimaal, geen hex
        # eerste record: hash1 is de eerste entry van de flat array op 0xf9130
        first = struct.unpack('<4I', data[TABLE_OFF:TABLE_OFF + 16])
        flat = 777456 + (0xF9130 - 0xbccf0)
        self.assertEqual(first[1], struct.unpack('<I', data[flat:flat + 4])[0])


if __name__ == '__main__':
    unittest.main(verbosity=2)
