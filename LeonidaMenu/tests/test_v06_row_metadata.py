"""v0.6 row metadata: the record parser of tools/v06_row_metadata.py and the six area tables that use its output.

Part 1 feeds the parser bytes copied by hand from a hex dump of the v0.6 menu image
(`xxd -s <vaddr + 0x1000> -l 64 -g 8 leonida06-menu.elf`; the image maps everything after .text 0x1000 lower
than its file offset). The dump lines are quoted next to each record, so the test needs no ELF.

Part 2 compiles the six area tables and compares every slider (min/max/step) and every choice row (option
strings, max = count - 1, 0 terminator) with parity/v06/row-metadata.json, the checked-in output of the tool.

Part 3 runs only where the v0.6 image is present: the checked-in JSON must be what the tool produces.
"""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ROOT = HERE.parents[1]
JSON = ROOT / 'parity' / 'v06' / 'row-metadata.json'
sys.path.insert(0, str(ROOT / 'tools'))
import v06_row_metadata as rowmeta  # noqa: E402


def words(text):
    """Bytes of an xxd -g 8 dump: the hex columns only."""
    return bytes.fromhex(''.join(text.split()))


# --- hand-verified records -------------------------------------------------------------------------------------
# p205 row 4 "Health (%)", slider 5..100 step 5.
#   000ce8b0: 0300000000000000 bc780d0000000000
#   000ce8c0: 48a0110000000000 0500000064000000
#   000ce8d0: 0500000000000000 0000000000000000
#   000ce8e0: 0000000000000000 0000000000000000
HEALTH = 0xCD8B0
HEALTH_ROW = words('''0300000000000000 bc780d0000000000 48a0110000000000 0500000064000000
                      0500000000000000 0000000000000000 0000000000000000 0000000000000000''')
#   000d88bc: 4865616c74682028 252900
HEALTH_LABEL = (0xD78BC, words('4865616c74682028 252900'))

# p206 row 3 "Run speed", choice with max 3 and names at 0xcdbf0.
#   000ced00: 0400000000000000 5f540e0000000000
#   000ced10: 6090110000000000 0000000003000000
#   000ced20: 0000000000000000 f0db0c0000000000
#   000ced30: 0000000000000000 0000000000000000
RUN = 0xCDD00
RUN_ROW = words('''0400000000000000 5f540e0000000000 6090110000000000 0000000003000000
                   0000000000000000 f0db0c0000000000 0000000000000000 0000000000000000''')
#   000e645f: 52756e2073706565 6400
RUN_LABEL = (0xE545F, words('52756e2073706565 6400'))
#   000cebf0: 88370e0000000000 e6a60d0000000000
#   000cec00: 9a8b0e0000000000 c9860e0000000000
RUN_NAMES = (0xCDBF0, words('88370e0000000000 e6a60d0000000000 9a8b0e0000000000 c9860e0000000000'))
RUN_STRINGS = {0xE3788: words('783200'), 0xDA6E6: words('783300'), 0xE8B9A: words('783400'), 0xE86C9: words('783500')}

# p93 row 1 "Cash in bag", slider 1000..1000000 step 1000 (e8030000 / 40420f00 / e8030000).
#   000cae70: 0300000000000000 a5530e0000000000
#   000cae80: 2c90110000000000 e803000040420f00
#   000cae90: e803000000000000 0000000000000000
#   000caea0: 0000000000000000 0000000000000000
CASH = 0xC9E70
CASH_ROW = words('''0300000000000000 a5530e0000000000 2c90110000000000 e803000040420f00
                    e803000000000000 0000000000000000 0000000000000000 0000000000000000''')
#   000e63a5: 4361736820696e20 62616700
CASH_LABEL = (0xE53A5, words('4361736820696e20 62616700'))

# p99 row 2 "Hand", choice with max 2 and names at 0xca430.
#   000cb4d0: 0400000000000000 54530e0000000000
#   000cb4e0: 58ed140000000000 0000000002000000
#   000cb4f0: 0000000000000000 30a40c0000000000
#   000cb500: 0000000000000000 0000000000000000
HAND = 0xCA4D0
HAND_ROW = words('''0400000000000000 54530e0000000000 58ed140000000000 0000000002000000
                    0000000000000000 30a40c0000000000 0000000000000000 0000000000000000''')
#   000e6354: 48616e6400
HAND_LABEL = (0xE5354, words('48616e6400'))
#   000cb430: 9a6e0d0000000000 47810e0000000000
#   000cb440: 11760e0000000000
HAND_NAMES = (0xCA430, words('9a6e0d0000000000 47810e0000000000 11760e0000000000'))
HAND_STRINGS = {0xD6E9A: words('47616d65207069636b7300'), 0xE8147: words('526967687400'), 0xE7611: words('4c65667400')}

# p159 row 1 "Convoy", info row whose text pointer lands in .data ("-").
#   000cd790: 0500000000000000 d2960e0000000000
#   000cd7a0: 0000000000000000 0000000000000000
#   000cd7b0: 0000000000000000 0000000000000000
#   000cd7c0: 0093110000000000 8e112e0c00000000
CONVOY = 0xCC790
CONVOY_ROW = words('''0500000000000000 d2960e0000000000 0000000000000000 0000000000000000
                      0000000000000000 0000000000000000 0093110000000000 8e112e0c00000000''')
#   000ea6d2: 436f6e766f7900          0011a300: 2d00
CONVOY_LABEL = (0xE96D2, words('436f6e766f7900'))
CONVOY_TEXT = (0x119300, words('2d00'))

# p4 row 5 "Float slider": byte 3 (flags) is 2, the number of decimals the value is shown with.
#   000c0c10: 0300000200000000 c4940d0000000000
#   000c0c20: cca0110000000000 0000000064000000
#   000c0c30: 0500000000000000 0000000000000000
#   000c0c40: 0000000000000000 0000000000000000
FLOAT = 0xBFC10
FLOAT_ROW = words('''0300000200000000 c4940d0000000000 cca0110000000000 0000000064000000
                     0500000000000000 0000000000000000 0000000000000000 0000000000000000''')

# p49 row 5 "Health & body": subpage row, target page 0xcd = 205, label hash in the tail.
#   000c55a0: 01cd000000000000 de520e0000000000
#   000c55b0: 0000000000000000 0000000000000000
#   000c55c0: 0000000000000000 0000000000000000
#   000c55d0: 0000000000000000 fa224d4f00000000
SUB = 0xC45A0
SUB_ROW = words('''01cd000000000000 de520e0000000000 0000000000000000 0000000000000000
                   0000000000000000 0000000000000000 0000000000000000 fa224d4f00000000''')


def image():
    chunks = {HEALTH: HEALTH_ROW, RUN: RUN_ROW, CASH: CASH_ROW, HAND: HAND_ROW, CONVOY: CONVOY_ROW,
              FLOAT: FLOAT_ROW, SUB: SUB_ROW}
    for vaddr, blob in (HEALTH_LABEL, RUN_LABEL, RUN_NAMES, CASH_LABEL, HAND_LABEL, HAND_NAMES, CONVOY_LABEL,
                        CONVOY_TEXT):
        chunks[vaddr] = blob
    chunks.update(RUN_STRINGS)
    chunks.update(HAND_STRINGS)
    # Relocated words, as `llvm-readelf -r` lists them for these records: label +8 always, value +0x10 on
    # toggles/sliders/choices, names +0x28 on choices, text +0x30 on info rows, and every slot of a names array.
    relocated = {HEALTH + 8, HEALTH + 0x10, RUN + 8, RUN + 0x10, RUN + 0x28, CASH + 8, CASH + 0x10,
                 HAND + 8, HAND + 0x10, HAND + 0x28, CONVOY + 8, CONVOY + 0x30, FLOAT + 8, FLOAT + 0x10, SUB + 8}
    relocated |= {RUN_NAMES[0] + 8 * i for i in range(4)} | {HAND_NAMES[0] + 8 * i for i in range(3)}
    return rowmeta.Image.from_chunks(chunks, relocated)


class Parser(unittest.TestCase):
    def setUp(self):
        self.image = image()

    def test_slider_health_has_min_max_step(self):
        row = rowmeta.parse_row(self.image, HEALTH)
        self.assertEqual((row['kind'], row['label'], row['value']), (3, 'Health (%)', '0x11a048'))
        self.assertEqual((row['min'], row['max'], row['step'], row['flags']), (5, 100, 5, 0))
        self.assertIsNone(row['choices'])

    def test_slider_cash_reads_32_bit_fields(self):
        row = rowmeta.parse_row(self.image, CASH)
        self.assertEqual((row['kind'], row['label']), (3, 'Cash in bag'))
        self.assertEqual((row['min'], row['max'], row['step']), (1000, 1000000, 1000))

    def test_choice_run_speed_follows_the_relocated_names_array(self):
        row = rowmeta.parse_row(self.image, RUN)
        self.assertEqual((row['kind'], row['label'], row['min'], row['max'], row['step']), (4, 'Run speed', 0, 3, 0))
        self.assertEqual((row['names'], row['choices_status']), ('0xcdbf0', 'static'))
        self.assertEqual(row['choices'], ['x2', 'x3', 'x4', 'x5'])

    def test_choice_hand_has_three_options(self):
        row = rowmeta.parse_row(self.image, HAND)
        self.assertEqual((row['label'], row['max'], row['value']), ('Hand', 2, '0x14ed58'))
        self.assertEqual(row['choices'], ['Game picks', 'Right', 'Left'])

    def test_info_row_text(self):
        row = rowmeta.parse_row(self.image, CONVOY)
        self.assertEqual((row['kind'], row['label'], row['text'], row['text_ptr']), (5, 'Convoy', '-', '0x119300'))
        self.assertEqual(row['hash'], '0xc2e118e')

    def test_slider_flags_are_the_decimals(self):
        row = rowmeta.parse_row(self.image, FLOAT)
        self.assertEqual((row['kind'], row['flags'], row['min'], row['max'], row['step']), (3, 2, 0, 100, 5))

    def test_subpage_row_has_target_page_and_hash_but_no_metadata(self):
        row = rowmeta.parse_row(self.image, SUB)
        self.assertEqual((row['kind'], row['target_page'], row['hash']), (1, 205, '0x4f4d22fa'))
        self.assertEqual((row['value'], row['min'], row['max'], row['step'], row['choices']), (None, 0, 0, 0, None))

    def test_a_word_without_relocation_is_not_a_pointer(self):
        chunks = {RUN: RUN_ROW, RUN_LABEL[0]: RUN_LABEL[1], RUN_NAMES[0]: RUN_NAMES[1]}
        chunks.update(RUN_STRINGS)
        # names field itself not relocated: no list at all
        row = rowmeta.parse_row(rowmeta.Image.from_chunks(chunks, {RUN + 8, RUN + 0x10}), RUN)
        self.assertEqual((row['choices'], row['choices_status']), (None, 'none'))
        # names array present but one slot never relocated: filled at run time, not a static list
        partial = {RUN + 8, RUN + 0x10, RUN + 0x28, 0xCDBF0, 0xCDBF8, 0xCDC00}
        row = rowmeta.parse_row(rowmeta.Image.from_chunks(chunks, partial), RUN)
        self.assertEqual((row['choices'], row['choices_status']), (None, 'dynamic'))
        self.assertIn('slot 3', row['choices_evidence'])
        # names array outside the file bytes (.bss): dynamic as well
        del chunks[RUN_NAMES[0]]
        row = rowmeta.parse_row(rowmeta.Image.from_chunks(chunks, {RUN + 8, RUN + 0x10, RUN + 0x28}), RUN)
        self.assertEqual((row['choices'], row['choices_status']), (None, 'dynamic'))

    def test_relr_decoding(self):
        # 00118218: f0cc0b0000000000 df9f808181818181   (first address entry, first bitmap of .relr.dyn)
        got = sorted(rowmeta.decode_relr(words('f0cc0b0000000000 df9f808181818181')))
        # llvm-readelf -r starts: bccf0 bccf8 bcd00 bcd08 bcd10 bcd20 bcd28 bcd30 bcd38 bcd40 bcd48 bcd50 bcd68 bcda8
        self.assertEqual(got[:14], [0xBCCF0, 0xBCCF8, 0xBCD00, 0xBCD08, 0xBCD10, 0xBCD20, 0xBCD28, 0xBCD30, 0xBCD38,
                                    0xBCD40, 0xBCD48, 0xBCD50, 0xBCD68, 0xBCDA8])
        self.assertNotIn(0xBCD18, got)


# --- the six area tables against the tool's output -------------------------------------------------------------
# table symbol -> v0.6 page, in the order the area files define them
TABLES = [
    ('kSelf', 49), ('kSelfHealth', 205), ('kSelfMove', 206), ('kSelfAbilities', 80), ('kSelfStealth', 207),
    ('kSelfPossess', 208), ('kSelfLook', 111), ('kSelfFlight', 112),
    ('kFunRoot', 78), ('kFunChaos', 209), ('kFunNearby', 210), ('kFunInsanity', 211), ('kFunWorld', 212),
    ('kFunAlien', 190),
    ('kBodyguard', 66), ('kBodyguardAnimations', 63), ('kBodyguardFace', 85), ('kBodyguardConvoy', 159),
    ('kBodyguardAttackers', 181), ('kBodyguardOtherPeds', 237), ('kBodyguardPlayerActions', 238),
    ('kSpoonerRoot', 64), ('kSpoonerSpawn', 91), ('kSpoonerRemove', 92), ('kSpoonerExtras', 93),
    ('kSpoonerSettings', 94), ('kSpoonerTowing', 160),
    ('kConsumables', 99), ('kConsFood', 102), ('kConsDrinks', 103), ('kConsMedical', 104), ('kConsOther', 106),
    ('kWeaponMenu', 46), ('kWeaponInventory', 220), ('kWeaponAimbot', 221), ('kWeaponBullets', 222),
    ('kWeaponFunGuns', 223), ('kWeaponGunModes', 82),
]
AREA_FILES = ['menu_self.c', 'menu_fun.c', 'menu_bodyguard.c', 'menu_spooner.c', 'menu_consumables.c',
              'menu_weapon.c']
MODULES = ['self_menu.c', 'fun_menu.c', 'bodyguard_menu.c', 'spooner_menu.c', 'consumables_menu.c', 'weapon_menu.c']

PROBE = r'''
#include <stdio.h>
#include "tables.h"
#include "self_menu.h"
#include "fun_menu.h"
#include "bodyguard_menu.h"
#include "spooner_menu.h"
#include "consumables_menu.h"
#include "weapon_menu.h"

extern const MenuItem kSpoonerRoot[8], kSpoonerSpawn[9], kSpoonerRemove[5], kSpoonerExtras[8], kSpoonerSettings[2],
    kSpoonerTowing[10];

#define T(name, page) dump(#name, page, name, sizeof name / sizeof name[0])

static void dump(const char* name, int page, const MenuItem* rows, unsigned long count)
{
	for (unsigned long i = 0; i < count; ++i) {
		const MenuItem* r = &rows[i];
		if (r->type == 3)
			printf("S\t%s\t%d\t%lu\t%s\t%d\t%d\t%d\t%d\t%d\n", name, page, i, r->label, (int)r->min, (int)r->max,
			       (int)r->step, (int)r->flags, r->value ? (int)*r->value : -999999);
		if (r->type != 4) continue;
		printf("C\t%s\t%d\t%lu\t%s\t%d\t%d\t%d\t%d\t%d", name, page, i, r->label, (int)r->min, (int)r->max,
		       (int)r->step, r->names && r->names[r->max + 1] == 0, r->value ? (int)*r->value : -999999);
		for (int k = 0; r->names && k <= r->max; ++k) printf("\t%s", r->names[k] ? r->names[k] : "(null)");
		printf("\n");
	}
}

int main(void)
{
%s
	return 0;
}
'''


# v0.6 label -> current label, for rows renamed with v0.7.1 (data/parity/v0.7.1/reconcile.json).
RELABELS = {'Blend (smooth loop)': 'Blend', 'Walk style (mood)': 'Walk style',
            'Sync with partner (?)': 'Sync with partner'}


class Tables(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.meta = json.loads(JSON.read_text())['pages']
        with tempfile.TemporaryDirectory() as tmp:
            probe = Path(tmp) / 'probe.c'
            exe = Path(tmp) / 'probe'
            calls = '\n'.join('\tT(%s, %d);' % pair for pair in TABLES)
            probe.write_text(PROBE.replace('%s\n\treturn 0;', calls + '\n\treturn 0;'))
            build = subprocess.run(
                ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=', '-I', str(SRC), str(probe),
                 *[str(SRC / 'tables' / f) for f in AREA_FILES], *[str(SRC / f) for f in MODULES], '-o', str(exe)],
                capture_output=True, text=True, timeout=120)
            cls.build_error = build.stderr
            cls.lines = []
            if build.returncode == 0:
                cls.lines = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10).stdout.splitlines()

    def rows(self, tag):
        self.assertTrue(self.lines, self.build_error)
        return [line.split('\t') for line in self.lines if line.startswith(tag + '\t')]

    def reference(self, page, index, label):
        ref = self.meta[str(page)][int(index)]
        self.assertEqual(RELABELS.get(ref['label'], ref['label']), label, 'p%s row %s' % (page, index))
        return ref

    def test_every_slider_has_the_v06_range(self):
        sliders = self.rows('S')
        self.assertEqual(len(sliders), 28)  # self 6, fun 5, bodyguard 9, spooner 2, consumables 1, weapon 5
        for _tag, table, page, index, label, low, high, step, flags, value in sliders:
            ref = self.reference(page, index, label)
            self.assertEqual(ref['kind'], 3, label)
            where = '%s[%s] %s' % (table, index, label)
            self.assertEqual((int(low), int(high), int(step), int(flags)),
                             (ref['min'], ref['max'], ref['step'], ref['flags']), where)
            self.assertTrue(int(low) <= int(value) <= int(high), where + ': default %s outside the v0.6 range' % value)

    def test_every_choice_row_has_the_v06_strings(self):
        choices = self.rows('C')
        self.assertEqual(len(choices), 43)  # self 10, fun 5, bodyguard 15, spooner 1, consumables 2, weapon 10
        for _tag, table, page, index, label, low, high, step, terminated, value, *names in choices:
            ref = self.reference(page, index, label)
            where = '%s[%s] %s' % (table, index, label)
            self.assertEqual((ref['kind'], ref['choices_status']), (4, 'static'), where)
            self.assertEqual(names, ref['choices'], where)
            self.assertEqual((int(low), int(high), int(step)), (0, len(ref['choices']) - 1, 0), where)
            self.assertEqual(terminated, '1', where + ': names[max + 1] must be the 0 terminator')
            self.assertTrue(0 <= int(value) <= int(high), where)

    def test_the_probe_saw_every_slider_and_choice_of_the_six_areas(self):
        want = sum(1 for _name, page in TABLES for row in self.meta[str(page)] if row['kind'] in (3, 4))
        self.assertEqual(len(self.rows('S')) + len(self.rows('C')), want)
        for _name, page in TABLES:
            for row in self.meta[str(page)]:
                if row['kind'] == 4:
                    self.assertEqual(row['choices_status'], 'static', row['label'])  # nothing left dynamic

    def test_no_placeholder_lists_are_left(self):
        for name in AREA_FILES:
            text = (SRC / 'tables' / name).read_text()
            for stale in ('"(not ported)"', '"not recovered"', 'kSelfPower', 'kSelfPercent', 'port placeholder',
                          'port default'):
                self.assertNotIn(stale, text, name)


@unittest.skipUnless(os.path.exists(rowmeta.DEFAULT_ELF), 'v0.6 menu image not present')
class Regenerate(unittest.TestCase):
    def test_checked_in_json_is_the_tool_output(self):
        doc = rowmeta.build(rowmeta.DEFAULT_ELF)
        self.assertEqual(doc, json.loads(JSON.read_text()))
        self.assertEqual(doc['summary']['rows'], 1077)
        self.assertEqual(doc['summary']['kinds']['slider'], 112)
        self.assertEqual(doc['summary']['choice_lists'], {'static': 109})
        self.assertEqual(doc['relocations'], 3217)  # llvm-readelf -r: ".relr.dyn ... contains 3217 entries"

    def test_hand_copied_records_are_the_bytes_of_the_image(self):
        with open(rowmeta.DEFAULT_ELF, 'rb') as fh:
            elf = rowmeta.Image(fh.read())
        for vaddr, blob in ((HEALTH, HEALTH_ROW), (RUN, RUN_ROW), (CASH, CASH_ROW), (HAND, HAND_ROW),
                            (CONVOY, CONVOY_ROW), (FLOAT, FLOAT_ROW), (SUB, SUB_ROW), RUN_NAMES, HAND_NAMES):
            self.assertEqual(elf.read(vaddr, len(blob)), blob, hex(vaddr))


if __name__ == '__main__':
    unittest.main()
