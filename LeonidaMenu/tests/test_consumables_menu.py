"""Main > Consumables Menu: the v0.6 rows in order, their subpages, and the action-61 hand-off.

The expected rows below are the Consumables area of parity/v06/BACKLOG.json, which is the same list as
parity/v06/rea/leonida06-menu-tree.txt p99-p106: (v0.6 page, type, action, arg, label). When the parity tree is
reachable (repo root or LEONIDA_PARITY) the test cross-checks the list against it, so the embedded copy cannot
drift silently.

The C tables are parsed for the row metadata and then executed in a host harness, so the MenuItem values the menu
would read are checked at run time, not only by grepping the source.
"""
from pathlib import Path
import os
import re
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
TABLES = SRC / 'tables'
ROOT = SRC.parent.parent

# The port owns page ids 79-83; v0.6 used 99/102/103/104/106.
PAGE_MAP = {99: 79, 102: 80, 103: 81, 104: 82, 106: 83}
SUBPAGE_OF = {'Food': 80, 'Drinks': 81, 'Medical & armor': 82, 'Other': 83}
TABLE_OF_PAGE = {79: ('kConsumables', 7), 80: ('kConsFood', 22), 81: ('kConsDrinks', 37),
                 82: ('kConsMedical', 8), 83: ('kConsOther', 9)}
PAGE_TOKEN = {'0': 0, 'CONSUMABLES_FOOD_PAGE': 80, 'CONSUMABLES_DRINKS_PAGE': 81,
              'CONSUMABLES_MEDICAL_PAGE': 82, 'CONSUMABLES_OTHER_PAGE': 83}
ACTION_TOKEN = {'0': 0, 'CONSUMABLES_MENU_SPAWN': 61}

EXPECTED_ROWS = [
    (99, 3, 0, 0, 'Amount'),
    (99, 4, 0, 0, 'Spawn to'),
    (99, 4, 0, 0, 'Hand'),
    (99, 1, 0, 0, 'Food'),
    (99, 1, 0, 0, 'Drinks'),
    (99, 1, 0, 0, 'Medical & armor'),
    (99, 1, 0, 0, 'Other'),
    (102, 0, 61, 0, "Hors d'Oeuvres"),
    (102, 0, 61, 1, "Bam's Buns"),
    (102, 0, 61, 2, 'Granola Bar'),
    (102, 0, 61, 3, 'Candybox Milk Chocolate'),
    (102, 0, 61, 4, 'Meteorite Bar'),
    (102, 0, 61, 5, 'Angel-Os'),
    (102, 0, 61, 6, 'Muesli'),
    (102, 0, 61, 7, 'Bocadillos Chips'),
    (102, 0, 61, 8, "Flaming O's Chili Chips"),
    (102, 0, 61, 9, 'Maize Balls'),
    (102, 0, 61, 10, 'Phat Chips'),
    (102, 0, 61, 11, 'Quads Chips'),
    (102, 0, 61, 12, 'Belial Hot Sauce (inventory)'),
    (102, 0, 61, 13, 'Glazed Donut'),
    (102, 0, 61, 14, 'Empanada'),
    (102, 0, 61, 15, 'Fuel Tank Protein Bar'),
    (102, 0, 61, 16, 'Throb Protein Bar'),
    (102, 0, 61, 17, 'Apple'),
    (102, 0, 61, 18, 'Hot Dog'),
    (102, 0, 61, 19, 'Mac and Cheese'),
    (102, 0, 61, 20, 'Cheese Pasta'),
    (102, 0, 61, 21, 'Sandwich'),
    (103, 0, 61, 22, 'Barracho Beer'),
    (103, 0, 61, 23, 'Dreich Pilsner'),
    (103, 0, 61, 24, 'Lavazas Beer'),
    (103, 0, 61, 25, 'Logger Beer'),
    (103, 0, 61, 26, 'Patriot Beer'),
    (103, 0, 61, 27, 'Pindayho Beer'),
    (103, 0, 61, 28, 'Pisswasser Pilsner'),
    (103, 0, 61, 29, 'Stronzo Beer'),
    (103, 0, 61, 30, 'Pisswasser Can'),
    (103, 0, 61, 31, 'Pisswasser 6-Pack'),
    (103, 0, 61, 32, 'Patriot 6-Pack'),
    (103, 0, 61, 33, 'Logger 6-Pack'),
    (103, 0, 61, 34, 'Barracho 6-Pack'),
    (103, 0, 61, 35, 'Lavazas 6-Pack'),
    (103, 0, 61, 36, 'Pindayho 6-Pack'),
    (103, 0, 61, 37, 'Protein Shake'),
    (103, 0, 61, 38, 'Champagne'),
    (103, 0, 61, 39, 'La Nuit Etoilee Champagne'),
    (103, 0, 61, 40, 'Coffee (Mug)'),
    (103, 0, 61, 41, 'Coffee (Low)'),
    (103, 0, 61, 42, 'Coffee (Low 2)'),
    (103, 0, 61, 43, 'Coffee (Mid)'),
    (103, 0, 61, 44, 'Coffee (High)'),
    (103, 0, 61, 45, 'Coffee Grounds'),
    (103, 0, 61, 46, 'Sprunk Fuel Soda'),
    (103, 0, 61, 47, 'Smoothie'),
    (103, 0, 61, 48, 'Blitz Berry Smoothie'),
    (103, 0, 61, 49, 'Blitz Green Smoothie'),
    (103, 0, 61, 50, 'Soda Bottle'),
    (103, 0, 61, 51, 'eCola Soda'),
    (103, 0, 61, 52, 'Sprunk Soda'),
    (103, 0, 61, 53, 'Mr Enigma Soda'),
    (103, 0, 61, 54, 'Fizzazz Soda'),
    (103, 0, 61, 55, 'CBD Soda'),
    (103, 0, 61, 56, 'Raine Water'),
    (103, 0, 61, 57, 'Macbeth Whiskey'),
    (103, 0, 61, 58, 'Red: Crimson Harlot'),
    (104, 0, 61, 59, 'First Aid Kit'),
    (104, 0, 61, 60, 'Trauma Kit'),
    (104, 0, 61, 61, 'Adrenaline'),
    (104, 0, 61, 62, 'Zombix'),
    (104, 0, 61, 63, 'Energy Bar'),
    (104, 0, 61, 64, 'Vitality Manifestick'),
    (104, 0, 61, 65, 'Pure Manifestick'),
    (104, 0, 61, 66, 'Body Armor'),
    (106, 0, 61, 67, 'Ammo Pack'),
    (106, 0, 61, 68, 'Explosives Pack'),
    (106, 0, 61, 69, 'Cigarettes'),
    (106, 0, 61, 70, 'Macizo Cigar'),
    (106, 0, 61, 71, 'Driip Vape'),
    (106, 0, 61, 72, 'Joint'),
    (106, 0, 61, 73, 'Coke Baggie'),
    (106, 0, 61, 74, 'Pet Snacks x10 (inventory)'),
    (106, 0, 61, 75, 'Veterinary Pills'),
]

WORLD_LABEL = '"\\127\\157\\162\\154\\144\\040\\115\\145\\156\\165"'  # "World Menu" as the generated table spells it


def c_tables():
    """{name: [ {type,page,action,arg,label,value,min,max,step,names}, ... ]} from menu_consumables.c."""
    text = (TABLES / 'menu_consumables.c').read_text()
    out = {}
    for name, count in TABLE_OF_PAGE.values():
        head = re.search(r'const MenuItem %s\[%d\][^=]*= \{' % (name, count), text)
        if not head:
            continue
        body = text[head.end():text.index('\n};', head.end())]
        rows = []
        for line in body.splitlines():
            m = re.search(r'\{([^{}]*)\}', line)
            if not m:
                continue
            fields = [f.strip() for f in m.group(1).split(',')]
            rows.append({'type': int(fields[0]), 'page': PAGE_TOKEN.get(fields[1], fields[1]),
                         'action': ACTION_TOKEN.get(fields[2], fields[2]), 'arg': int(fields[4]), 'label': fields[5].strip('"'),
                         'value': fields[6], 'min': int(fields[7]), 'max': int(fields[8]),
                         'step': int(fields[9]), 'names': fields[11]})
        out[name] = rows
    return out


def tree_rows():
    path = Path(os.environ.get('LEONIDA_PARITY', ROOT / 'parity' / 'v06' / 'rea')) / 'leonida06-menu-tree.txt'
    if not path.exists():
        return None
    lines = path.read_text().splitlines()
    start = next(i for i, line in enumerate(lines) if line.startswith('[1] Consumables Menu'))
    rows = []
    for line in lines[start + 1:]:
        if not line.startswith(' '):
            break
        m = re.match(r'\s*\[(\d+)\] (.+?)(?:\s+-> p(\d+))?$', line)
        if not m:
            break
        rows.append((int(m.group(1)), m.group(2), int(m.group(3)) if m.group(3) else None))
    return rows


class MenuRows(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tables = c_tables()

    def test_the_five_tables_hold_the_reference_rows_in_order(self):
        self.assertEqual(sorted(self.tables), ['kConsDrinks', 'kConsFood', 'kConsMedical', 'kConsOther', 'kConsumables'])
        for page, (name, count) in TABLE_OF_PAGE.items():
            got = [(r['type'], r['action'], r['arg'], r['label']) for r in self.tables[name]]
            want = [(t, a, g, label) for p, t, a, g, label in EXPECTED_ROWS if PAGE_MAP[p] == page]
            self.assertEqual(got, want, name)
            self.assertEqual(len(got), count, name)

    def test_categories_point_at_the_four_subpages(self):
        links = [r for r in self.tables['kConsumables'] if r['type'] == 1]
        self.assertEqual([r['label'] for r in links], ['Food', 'Drinks', 'Medical & armor', 'Other'])
        self.assertEqual([r['page'] for r in links], [SUBPAGE_OF[r['label']] for r in links])
        self.assertEqual([r['page'] for r in links], [80, 81, 82, 83])

    def test_every_item_row_uses_v06_action_61_and_a_global_arg(self):
        items = [r for name in ('kConsFood', 'kConsDrinks', 'kConsMedical', 'kConsOther') for r in self.tables[name]]
        self.assertEqual(len(items), 76)
        self.assertEqual([r['action'] for r in items], [61] * 76)
        self.assertEqual([r['arg'] for r in items], list(range(76)))
        self.assertEqual(items[0]['label'], "Hors d'Oeuvres")
        self.assertEqual(items[-1]['label'], 'Veterinary Pills')

    def test_slider_and_choices_own_their_state(self):
        amount, spawn_to, hand = self.tables['kConsumables'][:3]
        self.assertEqual((amount['type'], amount['label']), (3, 'Amount'))
        self.assertEqual((amount['min'], amount['max'], amount['step']), (1, 10, 1))
        self.assertEqual((spawn_to['type'], spawn_to['label'], spawn_to['max']), (4, 'Spawn to', 1))
        self.assertEqual((hand['type'], hand['label'], hand['max']), (4, 'Hand', 2))  # v0.6: Game picks, Right, Left
        for row in (amount, spawn_to, hand):
            self.assertTrue(row['value'].startswith('&g_cons'), row)
        for row in (spawn_to, hand):
            self.assertTrue(row['names'].startswith('kCons'), row)

    def test_the_tables_are_registered_in_kPages(self):
        pages = (TABLES / 'menu_pages.c').read_text()
        self.assertIn('const MenuPage kPages[84]', pages)
        for name, count in TABLE_OF_PAGE.values():
            self.assertIn('{ %s, %du }' % (name, count), pages)
        self.assertIn('{ kMain, 13u }', pages)

    def test_main_menu_links_the_area_after_world(self):
        pages = (TABLES / 'menu_pages.c').read_text()
        main = pages.split('const MenuItem kMain[13]')[1].split('};')[0]
        self.assertIn('{1, CONSUMABLES_MENU_PAGE, 0, 0, 0, "Consumables Menu"', main)
        self.assertLess(main.index(WORLD_LABEL), main.index('Consumables Menu'))

    def test_static_rows_are_served_past_the_dynamic_page_mask(self):
        self.assertIn('if (page >= 64 ||', (SRC / 'items.c').read_text())

    def test_action_61_and_the_page_titles_are_wired(self):
        pad = (SRC / 'pad.c').read_text()
        self.assertIn('#include "consumables_menu.h"', pad)
        self.assertNotIn('consumables_menu_action(', pad)  # no unvalidated second writer
        self.assertIn('consumables_effects_action(g_page, item->action, item->arg)', pad)
        self.assertIn('consumables_effects_tick();', (SRC / 'teleport.c').read_text())
        titles = (SRC / 'gfx_tick.c').read_text()
        for line in ('case CONSUMABLES_MENU_PAGE: return CONSUMABLES_MENU_TITLE;',
                     'case CONSUMABLES_FOOD_PAGE: return "Food";',
                     'case CONSUMABLES_DRINKS_PAGE: return "Drinks";',
                     'case CONSUMABLES_MEDICAL_PAGE: return "Medical & armor";',
                     'case CONSUMABLES_OTHER_PAGE: return "Other";'):
            self.assertIn(line, titles)

    def test_the_missing_game_side_is_marked(self):
        for path in (TABLES / 'menu_consumables.c', SRC / 'consumables_menu.c'):
            self.assertIn('effect: needs', path.read_text(), path.name)
        self.assertNotRegex((SRC / 'consumables_menu.c').read_text(), r'0x[0-9a-fA-F]{6,}',
                            'the page state must not invent game addresses')

    def test_embedded_rows_match_the_parity_tree(self):
        tree = tree_rows()
        if tree is None:
            self.skipTest('parity/v06 tree not reachable from this copy')
        # The tree prints each submenu's rows inline under its link row; links carry the target page.
        self.assertEqual([(t, label) for t, label, _ in tree if t != 1],
                         [(t, label) for _, t, _, _, label in EXPECTED_ROWS if t != 1])
        self.assertEqual([(label, target) for t, label, target in tree if t == 1],
                         [('Food', 102), ('Drinks', 103), ('Medical & armor', 104), ('Other', 106)])


HARNESS = r"""
#include <stdio.h>
#include "consumables_menu.h"
#include "tables.h"

static const MenuItem* rows_for(int page, int* count)
{
	switch (page) {
	case CONSUMABLES_MENU_PAGE: *count = 7; return kConsumables;
	case CONSUMABLES_FOOD_PAGE: *count = 22; return kConsFood;
	case CONSUMABLES_DRINKS_PAGE: *count = 37; return kConsDrinks;
	case CONSUMABLES_MEDICAL_PAGE: *count = 8; return kConsMedical;
	case CONSUMABLES_OTHER_PAGE: *count = 9; return kConsOther;
	}
	*count = 0;
	return 0;
}

static int number(const char* text, int fallback)
{
	int value = 0, sign = 1;
	if (!text) return fallback;
	if (*text == '-') { sign = -1; ++text; }
	if (*text < '0' || *text > '9') return fallback;
	while (*text >= '0' && *text <= '9') value = value * 10 + (*text++ - '0');
	return sign * value;
}

int main(int argc, char** argv)
{
	if (argc < 2) return 2;
	if (argv[1][0] == 'r') {
		for (int page = CONSUMABLES_MENU_PAGE; page <= CONSUMABLES_OTHER_PAGE; ++page) {
			int count = 0;
			const MenuItem* table = rows_for(page, &count);
			if (!table) return 3;
			for (int i = 0; i < count; ++i)
				printf("row %d %d %d %d %d %d %d %d %d %d %s\n", page, i, table[i].type, table[i].action,
				       table[i].arg, table[i].value != 0, table[i].min, table[i].max, table[i].step,
				       table[i].names != 0, table[i].label);
		}
		return 0;
	}
	if (argv[1][0] == 's') {
		g_consAmount = number(argc > 3 ? argv[3] : 0, 1);
		consumables_menu_action(CONSUMABLES_MENU_SPAWN, number(argc > 2 ? argv[2] : 0, -1));
	} else if (argv[1][0] == 'a') {
		consumables_menu_action((unsigned)number(argc > 2 ? argv[2] : 0, 0), number(argc > 3 ? argv[3] : 0, -1));
	} else {
		return 4;
	}
	{
		int32_t item = -99, amount = -99;
		int got = consumables_menu_take(&item, &amount);
		printf("state %d %d %d %d %d\n", got, item, amount, g_consItem, g_consReq);
	}
	return 0;
}
"""


class Harness(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        root = Path(cls.tmp.name)
        (root / 'harness.c').write_text(HARNESS)
        cls.exe = root / 'consumables'
        # Mach-O has no ".table.*" sections; the harness strips attributes and links only the two page files.
        subprocess.run([os.getenv('CC', 'cc'), '-std=c17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC),
                        '-D__attribute__(x)=', str(root / 'harness.c'), str(SRC / 'consumables_menu.c'),
                        str(TABLES / 'menu_consumables.c'), '-o', str(cls.exe)],
                       check=True, timeout=60)

    def run_harness(self, *args):
        result = subprocess.run([str(self.exe), *args], capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout

    def test_tables_render_the_reference_rows(self):
        rows = []
        for line in self.run_harness('rows').splitlines():
            tag, page, index, kind, action, arg, has_value, low, high, step, has_names, label = line.split(' ', 11)
            self.assertEqual(tag, 'row')
            rows.append((int(page), int(kind), int(action), int(arg), label,
                         int(has_value), int(has_names), int(low), int(high), int(step)))
        self.assertEqual(len(rows), 83)
        want = [(PAGE_MAP[p], t, a, g, label) for p, t, a, g, label in EXPECTED_ROWS]
        self.assertEqual([r[:5] for r in rows], want)
        self.assertEqual(rows[0][5:], (1, 0, 1, 10, 1))  # Amount: value, no names, 1..10 step 1
        for row in rows[1:3]:                            # Spawn to / Hand: value and names
            self.assertEqual(row[5], 1)
            self.assertEqual(row[6], 1)

    def test_spawn_records_one_request_and_rejects_bad_rows(self):
        self.assertEqual(self.run_harness('spawn', '0').strip(), 'state 1 0 1 0 0')
        self.assertEqual(self.run_harness('spawn', '42', '3').strip(), 'state 1 42 3 42 0')
        self.assertEqual(self.run_harness('spawn', '76').strip(), 'state 0 -99 -99 -1 0')
        self.assertEqual(self.run_harness('spawn', '-1').strip(), 'state 0 -99 -99 -1 0')
        self.assertEqual(self.run_harness('action', '60', '5').strip(), 'state 0 -99 -99 -1 0')


if __name__ == '__main__':
    unittest.main()
