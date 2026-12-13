"""Fun Menu: v0.6 row order/type/action/arg, menu-local state and page links.

The compiled probe reads the real tables/menu_fun.c and fun_menu.c. EXPECTED is the
v0.6 Fun Menu (pages 78, 209-212, 190) renumbered onto Open pages 60-65; it is the
reference JSON order, and the tree check below proves that order against the checked-in
menu tree when the repository root is present.
"""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
TREE = HERE.parents[1] / 'parity' / 'v06' / 'rea' / 'leonida06-menu-tree.txt'

EXPECTED = [
    (60, 1, 0, 0, 'Chaos & zombies'),
    (60, 1, 0, 0, 'Nearby peds & vehicles'),
    (60, 1, 0, 0, 'Insanity'),
    (60, 1, 0, 0, 'World & sky'),
    (60, 1, 0, 0, 'Alien & UFO'),
    (60, 6, 0, 0, 'Effects'),
    (60, 2, 0, 0, 'Drunk mode'),
    (60, 4, 0, 0, 'Slow motion'),
    (60, 4, 0, 0, 'Light aura'),
    (60, 3, 0, 0, 'Aura range m'),
    (61, 2, 0, 0, 'Chaos mode'),
    (61, 3, 0, 0, 'Chaos every (s)'),
    (61, 4, 0, 0, 'Ped chaos'),
    (61, 0, 45, 1, 'Arm nearby peds'),
    (61, 2, 0, 0, 'Massacre'),
    (61, 2, 0, 0, 'Jump-around'),
    (61, 4, 0, 0, 'Waypoint blasts'),
    (61, 6, 0, 0, 'Lightning'),
    (61, 0, 45, 2, 'Lightning strike (aim)'),
    (61, 2, 0, 0, 'Lightning storm'),
    (61, 6, 0, 0, 'Zombies'),
    (61, 2, 0, 0, 'Zombie mode'),
    (61, 3, 0, 0, 'Zombies'),
    (62, 3, 0, 0, 'Nearby radius (m)'),
    (62, 6, 0, 0, 'Nearby peds'),
    (62, 0, 45, 5, 'Kill nearby peds'),
    (62, 0, 45, 6, 'Explode nearby peds'),
    (62, 0, 45, 7, 'Nearby peds into the sky'),
    (62, 0, 45, 8, 'Knock down nearby peds'),
    (62, 0, 45, 9, 'Set nearby peds on fire'),
    (62, 2, 0, 0, 'Everyone flees'),
    (62, 0, 52, 8, 'Strip nearest ped (30 m)'),
    (62, 0, 52, 11, 'Strip nearby peds'),
    (62, 2, 0, 0, 'Strip everyone (loop)'),
    (62, 6, 0, 0, 'Nearby vehicles'),
    (62, 0, 45, 10, 'Explode nearby vehicles'),
    (62, 0, 45, 11, 'Launch nearby vehicles'),
    (62, 0, 45, 12, 'Kill nearby engines'),
    (62, 0, 45, 13, 'Burst nearby tyres'),
    (62, 0, 45, 14, 'Set off car alarms'),
    (62, 2, 0, 0, 'Disco lights'),
    (63, 0, 45, 15, 'Launch everything into the sky'),
    (63, 2, 0, 0, 'Launch everything (loop)'),
    (63, 2, 0, 0, 'Crazy traffic'),
    (63, 2, 0, 0, 'Magnet mode'),
    (63, 2, 0, 0, 'Pinball mode'),
    (63, 4, 0, 0, 'Blood & gore'),
    (64, 2, 0, 0, 'No gravity (nearby)'),
    (64, 2, 0, 0, 'Meteor shower'),
    (64, 2, 0, 0, 'Fireworks'),
    (64, 2, 0, 0, 'Money rain'),
    (64, 6, 0, 0, 'Black hole'),
    (64, 2, 0, 0, 'Black hole'),
    (64, 3, 0, 0, 'Black hole strength'),
    (64, 2, 0, 0, 'Black hole follows aim'),
    (65, 6, 0, 0, 'Models'),
    (65, 0, 16, 618, 'Ufo Abduction Cattle'),
    (65, 0, 50, 2, 'Back to my character'),
    (65, 6, 0, 0, 'UFO'),
    (65, 2, 0, 0, 'Fly UFO'),
    (65, 6, 0, 0, 'Screen effects'),
    (65, 1, 0, 3, 'UFO effects'),
    (65, 0, 24, 0, 'Clear effect'),
]

PAGE_OF = {78: 60, 209: 61, 210: 62, 211: 63, 212: 64, 190: 65}

PROBE = r'''
#include <stdint.h>
#include <stdio.h>
#include "types.h"
#include "fun_menu.h"
#include "tables.h"

extern const MenuItem kFunRoot[10];
extern const MenuItem kFunChaos[13];
extern const MenuItem kFunNearby[18];
extern const MenuItem kFunInsanity[6];
extern const MenuItem kFunWorld[8];
extern const MenuItem kFunAlien[8];

static const MenuItem *const tables[] = {kFunRoot, kFunChaos, kFunNearby, kFunInsanity, kFunWorld, kFunAlien};
static const unsigned counts[] = {10, 13, 18, 6, 8, 8};
static const int pages[] = {FUN_MENU_PAGE, FUN_MENU_CHAOS_PAGE, FUN_MENU_NEARBY_PAGE,
                            FUN_MENU_INSANITY_PAGE, FUN_MENU_WORLD_PAGE, FUN_MENU_ALIEN_PAGE};

int main(void)
{
    for (unsigned t = 0; t < 6; t++)
        for (unsigned i = 0; i < counts[t]; i++) {
            const MenuItem *r = &tables[t][i];
            printf("%d|%d|%d|%d|%d|%p|%d|%d|%d|%d|%s\n", pages[t], (int)r->type, (int)r->page,
                   (int)r->action, (int)r->arg, (void *)(uintptr_t)r->value, (int)r->min,
                   (int)r->max, (int)r->step, r->names != 0, r->label);
        }
    const EffectList *list = &kFxLists[kFunAlien[6].arg];
    printf("UFO|%u|%s\n", (unsigned)list->count, list->name);
    for (unsigned i = 0; i < list->count; ++i)
        printf("UFOROW|%08x|%s\n", list->rows[i].hash, kPostFxText + list->rows[i].text_offset);
    printf("ACTIVE|%d\n", fun_menu_active_count());
    g_funDrunkMode = 1;
    g_funZombieMode = 1;
    g_funBloodGore = 1;
    g_funAuraRange = 0;
    printf("ACTIVE|%d\n", fun_menu_active_count());
    fun_menu_reset();
    printf("RESET|%d|%d|%d|%d|%d|%d|%d\n", fun_menu_active_count(), g_funDrunkMode,
           g_funBloodGore, g_funAuraRange, g_funChaosEvery, g_funNearbyRadius,
           g_funBlackHoleStrength);
    return 0;
}
'''


class FunMenu(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        tmp = Path(cls.tmp.name)
        probe = tmp / 'probe.c'
        exe = tmp / 'fun-menu'
        probe.write_text(PROBE)
        build = subprocess.run(
            ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=',
             '-I', str(SRC), str(probe), str(SRC / 'tables' / 'menu_fun.c'),
             str(SRC / 'fun_menu.c'), str(SRC / 'tables' / 'decoded.c'), '-o', str(exe)],
            capture_output=True, text=True, timeout=60)
        cls.build_error = build.stderr
        cls.proc = None
        if build.returncode == 0:
            cls.proc = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
        cls.lines = cls.proc.stdout.splitlines() if cls.proc and cls.proc.returncode == 0 else []

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def rows(self):
        self.assertEqual(self.proc is not None and self.proc.returncode, 0,
                         self.build_error or (self.proc.stderr if self.proc else ''))
        return [line.split('|') for line in self.lines if line[:1].isdigit()]

    def test_rows_match_the_v06_reference(self):
        fields = []
        for row in self.rows():
            page, kind, item_page, action, arg, _value, _min, _max, _step, _names, label = row
            if kind != '1':
                self.assertEqual(item_page, '0', row)
            fields.append((int(page), int(kind), int(action), int(arg), label))
        self.assertEqual(fields, EXPECTED)

    def test_toggles_sliders_and_choices_own_distinct_globals(self):
        state = [row for row in self.rows() if row[1] in ('2', '3', '4')]
        self.assertEqual(len(state), 30)
        pointers = [row[5] for row in state]
        self.assertNotIn('(nil)', pointers)
        self.assertNotIn('0x0', pointers)
        self.assertEqual(len(set(pointers)), len(pointers))
        for row in state:
            if row[1] == '3':
                low, high, step = int(row[6]), int(row[7]), int(row[8])
                self.assertGreaterEqual(low, 0)
                self.assertLess(low, high)
                self.assertGreater(step, 0)
                self.assertLessEqual(step, high - low)
            elif row[1] == '4':
                self.assertEqual(row[9], '1')
            else:
                self.assertEqual(row[9], '0')

    def test_headings_actions_and_links_have_no_value(self):
        for row in self.rows():
            kind = row[1]
            if kind in ('0', '1', '6'):
                self.assertIn(row[5], ('(nil)', '0x0'), row)
            if kind == '6':
                self.assertEqual(row[9], '0', row)
            if kind not in ('1',):
                self.assertEqual(row[2], '0', row)

    def test_root_links_to_the_five_v06_subpages(self):
        root = [row for row in self.rows() if row[0] == '60']
        links = [(int(row[3]), int(row[4]), row[10]) for row in root if row[1] == '1']
        self.assertEqual(links, [(0, 0, 'Chaos & zombies'), (0, 0, 'Nearby peds & vehicles'),
                                 (0, 0, 'Insanity'), (0, 0, 'World & sky'), (0, 0, 'Alien & UFO')])
        self.assertEqual([int(row[2]) for row in root if row[1] == '1'], [61, 62, 63, 64, 65])
        alien = [row for row in self.rows() if row[0] == '65' and row[1] == '1']
        self.assertEqual([(row[10], int(row[2]), int(row[4])) for row in alien],
                         [('UFO effects', 35, 3)])

    def test_ufo_effects_list(self):
        self.rows()  # check the compiled probe before reading its UFO trace
        self.assertEqual([line for line in self.lines if line.startswith('UFO')], [
            'UFO|3|UFO effects',
            'UFOROW|551667ac|Mission IEUFOAbductionDamageFireRoom',
            'UFOROW|67b4f541|Mission IEUFOAbductionDamageRadiationRoom',
            'UFOROW|c54d1965|Mission IEUFOAbductionMilk',
        ])
        pad = (SRC / 'pad.c').read_text()
        self.assertIn('case 35: g_fxList = arg;', pad)
        self.assertIn('case 23: g_fxReq = (int32_t)kFxLists[g_fxList].rows[item->arg].hash;', pad)

    def test_reset_restores_defaults(self):
        active = [line for line in self.lines if line.startswith('ACTIVE|')]
        self.assertEqual(active, ['ACTIVE|0', 'ACTIVE|2'])
        reset = [line for line in self.lines if line.startswith('RESET|')]
        self.assertEqual(reset, ['RESET|0|0|0|10|10|30|5'])

    def test_documentation_covers_every_non_link_row(self):
        source = (SRC / 'tables' / 'menu_fun.c').read_text()
        self.assertEqual(len(re.findall(r'^const MenuItem kFun', source, re.M)), 6)
        self.assertEqual(source.count('/* effect:'), 44)
        self.assertEqual(source.count('/* effect: needs'), 20)  # Meteor shower en Money rain zijn 12-2026 gekoppeld via spawn_moving.c
        verified = re.findall(r'/\* effect: verified; v0\.6 0x[0-9a-f]+\.c @ 0x[0-9a-f]+(?:\.\.0x[0-9a-f]+)?; (test_[^*]+)\*/', source)
        self.assertEqual(len(verified), 14)
        tests = '\n'.join((HERE / name).read_text() for name in (
            'test_fun_effects.c', 'test_fun_extra.py', 'test_self_effects.py',
            'test_fun_menu.py', 'test_playermodel_return.py'))
        for entry in verified:
            for name in entry.strip().split(' + '):
                self.assertIn(name + '(', tests)
        self.assertEqual(source.count('/* effect: ported by fun_extra.c; v0.6 '), 6)
        self.assertEqual(source.count('/* effect: existing'), 2)
        header = (SRC / 'fun_menu.h').read_text()
        for page in range(60, 66):
            self.assertIn(' %d ' % page, header)
        self.assertEqual(header.count('extern int32_t g_fun'), 30)

    @unittest.skipUnless(TREE.exists(), 'reference menu tree is not checked out')
    def test_tree_sequence_matches_each_v06_page(self):
        lines = TREE.read_text().splitlines()
        start = next(i for i, line in enumerate(lines) if line.startswith('[1] Fun Menu  -> p78'))
        end = next(i for i in range(start + 1, len(lines)) if lines[i].startswith('[1] '))
        root, children, current = [], {}, None
        for line in lines[start + 1:end]:
            match = re.fullmatch(r'( *)\[(\d)\] (.*?)(?:  -> p(\d+))?', line)
            self.assertIsNotNone(match, line)
            indent, kind, label, target = match.groups()
            if len(indent) == 2:
                root.append((int(kind), label))
                current = int(target) if target else None
                if current is not None:
                    children[current] = []
            else:
                self.assertEqual(len(indent), 4, line)
                children[current].append((int(kind), label))
        expected = {}
        for page, kind, _action, _arg, label in EXPECTED:
            expected.setdefault(page, []).append((kind, label))
        self.assertEqual(root, expected[60])
        for v06, open_page in PAGE_OF.items():
            if v06 == 78:
                continue
            self.assertEqual(children[v06], expected[open_page], v06)


if __name__ == '__main__':
    unittest.main()
