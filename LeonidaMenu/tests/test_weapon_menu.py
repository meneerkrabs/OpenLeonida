"""Weapon Menu parity and mechanics.

The reference below is the v0.6 Weapon Menu: the rows of p46 and of the five pages its rows open (p220 Inventory,
p221 Aimbot, p222 Bullets, p223 Fun guns, p82 Gun modes and aim), in the order of
parity/v06/rea/leonida06-menu-tree.txt (the same order as the per-area dump of the v0.6 menu), remapped to the
page ids this build has free (90-95). A tuple is (page, v0.6 type, action, arg, label, submenu target); the
target is the module page for a v0.6 type-1 row, or None when that page's rows are not part of the dump.

v0.7.1 retired the v0.6 row in RETIRED (docs/V071-DELTA.md). It is not in REFERENCE: this file proves the
current menu no longer carries it, while the historical record stays in tests/portgen/fixtures/v0.6.

test_weapon_menu.c proves the mechanics (row shape, where the toggles point, the action map); this file proves
the rows are the v0.6 ones, in order, and that the sources stay free of invented game addresses.
"""
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
TABLE = SRC / 'tables' / 'menu_weapon.c'
MODULE = SRC / 'weapon_menu.c'
HEADER = SRC / 'weapon_menu.h'
DOC = HERE.parent / 'INTEGRATION-weapon.md'

# The generated row tables carry ELF section names; on the host the attribute is dropped (as test_settings.py
# does), so the rows can be compiled and driven by cc.
CC = ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=', '-I' + str(SRC)]

REFERENCE = [
    (90, 1, 0, 0, 'Give weapon', None), (90, 1, 0, 0, 'All weapons & variants', None),
    (90, 0, 53, 2, 'Type weapon name', None), (90, 1, 0, 0, 'Weapon Editor (held gun)', None),
    (90, 1, 0, 0, 'Inventory', 91), (90, 1, 0, 0, 'Aimbot', 92),
    (90, 1, 0, 0, 'Bullets', 93), (90, 1, 0, 0, 'Fun guns', 94),
    (90, 1, 0, 0, 'Gun modes and aim', 95), (90, 6, 0, 0, 'Ammo', None),
    (90, 2, 0, 0, 'Infinite ammo', None), (90, 2, 0, 0, 'No reload', None),
    (90, 0, 41, 1, 'Max ammo', None), (90, 0, 41, 2, 'Refill clip', None),
    (90, 6, 0, 0, 'Crosshair', None), (90, 4, 0, 0, 'Crosshair style', None),
    (95, 6, 0, 0, 'Bullets', None), (95, 2, 0, 0, 'Airstrike gun (shoot > 10 m)', None),
    (95, 2, 0, 0, 'Tenfold bullets', None), (95, 2, 0, 0, 'Guided rocket', None),
    (95, 6, 0, 0, 'Gun modes', None), (95, 4, 0, 0, 'Gun mode', None),
    (95, 3, 0, 0, 'Objects: prop # (0 random)', None), (95, 6, 0, 0, 'Aim', None),
    (95, 4, 0, 0, 'Slow-mo aim', None), (95, 2, 0, 0, 'Night vision on aim (L2)', None),
    (95, 2, 0, 0, 'Invisible weapon', None), (95, 2, 0, 0, 'Triggerbot (aim)', None),
    (95, 2, 0, 0, 'Aim snap', None), (95, 2, 0, 0, 'Laser sight (L2)', None),
    (95, 4, 0, 0, 'Laser colour', None), (95, 6, 0, 0, 'Effects', None),
    (95, 4, 0, 0, 'Impact FX', None), (95, 2, 0, 0, 'Flamethrower (R2)', None),
    (95, 2, 0, 0, 'Firework muzzle', None),
    (91, 0, 41, 5, 'Put moved weapons back', None), (91, 0, 41, 4, 'Remove all weapons (reset owned)', None),
    (91, 0, 41, 7, 'Reset owned weapons', None), (91, 6, 0, 0, 'Guns on you', None),
    (91, 2, 0, 0, 'Carry every gun', None), (91, 0, 41, 6, 'Next carried gun', None),
    (91, 6, 0, 0, 'Loadout', None), (91, 0, 58, 774, 'Save loadout', None),
    (91, 0, 58, 775, 'Restore loadout', None), (91, 6, 0, 0, 'Parachute', None),
    (91, 0, 58, 770, 'Give parachute', None), (91, 2, 0, 0, 'Infinite parachutes', None),
    (92, 2, 0, 0, 'Aimbot (hold L2)', None), (92, 2, 0, 0, 'Silent aim', None),
    (92, 4, 0, 0, 'Silent aim mode', None), (92, 4, 0, 0, 'Aim at', None),
    (92, 6, 0, 0, 'Targets', None), (92, 2, 0, 0, 'Target animals', None),
    (92, 2, 0, 0, 'Target police', None), (92, 2, 0, 0, 'Target people in vehicles', None),
    (92, 6, 0, 0, 'Recoil', None), (92, 2, 0, 0, 'No recoil', None),
    (92, 2, 0, 0, 'No sway', None), (93, 4, 0, 0, 'Explosive bullets', None),
    (93, 2, 0, 0, 'One shot kill', None), (93, 2, 0, 0, 'Rapid fire (hold R2)', None),
    (93, 6, 0, 0, 'Explosions', None), (93, 2, 0, 0, 'No explosion effects', None),
    (93, 2, 0, 0, 'No explosion camera shake', None), (93, 2, 0, 0, 'Fire ammo (hit point burns)', None),
    (93, 4, 0, 0, 'Bullet type', None), (94, 2, 0, 0, 'Teleport gun', None),
    (94, 2, 0, 0, 'Shoot vehicles', None), (94, 2, 0, 0, 'Gravity gun (hold R2)', None),
    (94, 2, 0, 0, 'Black hole', None), (94, 3, 0, 0, 'Black hole strength', None),
    (94, 4, 0, 0, 'Shoot peds', None), (94, 2, 0, 0, 'Shoot anywhere', None),
    (94, 6, 0, 0, 'Gravity gun', None), (94, 3, 0, 0, 'Launch power', None),
    (94, 3, 0, 0, 'Grab reach (m)', None), (94, 2, 0, 0, 'Pull in / out (L1 / R1)', None),
    (94, 6, 0, 0, 'Melee', None), (94, 2, 0, 0, 'Super punch', None),
    (94, 3, 0, 0, 'Punch power', None), (94, 2, 0, 0, 'Explosive punch', None),
    (94, 2, 0, 0, 'One hit kill (melee)', None),
]

# Historical v0.6 rows the current menu must not offer: (page, action, arg, label).
RETIRED = [(91, 41, 3, 'Give all weapons')]

PAGES = [90, 91, 92, 93, 94, 95]
TITLES = {90: 'Weapon Menu', 91: 'Inventory', 92: 'Aimbot', 93: 'Bullets', 94: 'Fun guns',
          95: 'Gun modes and aim'}
# v0.6 p46 rows whose page is not part of the weapon dump (p47, p225, p100): no page id is spent on them, so
# they stay focusable without a target instead of linking to a page that does not exist.
UNPORTED = {'Give weapon', 'All weapons & variants', 'Weapon Editor (held gun)'}


class WeaponMenu(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        exe = Path(cls._tmp.name) / 'weapon'
        subprocess.run(CC + [str(HERE / 'test_weapon_menu.c'), str(MODULE), str(TABLE), '-o', str(exe)],
                       check=True, timeout=60)
        cls.run_out = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def dump(self):
        self.assertEqual(self.run_out.returncode, 0, self.run_out.stdout + self.run_out.stderr)
        counts, rows = {}, {}
        for line in self.run_out.stdout.splitlines():
            field = line.split('\t')
            if field[0] == 'C':
                counts[int(field[1])] = int(field[2])
            elif field[0] == 'F':
                counts_ok, page, row, kind, sub, action, arg, label = field
                rows.setdefault(int(page), []).append(
                    (int(kind), int(sub), int(action), int(arg), label))
            elif field[0] == 'failures':
                self.assertEqual(int(field[1]), 0, self.run_out.stdout)
        return counts, rows

    def test_module_harness_reports_no_failures(self):
        self.dump()

    def test_pages_and_counts_are_the_v0_6_ones(self):
        counts, rows = self.dump()
        expected = {}
        for page, *_ in REFERENCE:
            expected[page] = expected.get(page, 0) + 1
        self.assertEqual(counts, expected)
        self.assertEqual({page: len(items) for page, items in rows.items()}, expected)
        self.assertEqual(sum(expected.values()), 82)

    def test_every_row_is_the_v0_6_row_in_order(self):
        _, rows = self.dump()
        seen = 0
        for page in PAGES:
            want = [r for r in REFERENCE if r[0] == page]
            got = rows[page]
            self.assertEqual(len(got), len(want), 'row count of page %d' % page)
            for (_, kind, action, arg, label, target), (gkind, gsub, gaction, garg, glabel) in zip(want, got):
                self.assertEqual((gaction, garg, glabel), (action, arg, label), 'row mismatch on page %d' % page)
                if kind == 1 and target is None:
                    self.assertEqual((gkind, gsub), (7, 0), label + ': unported submenu must stay targetless')
                    self.assertIn(label, UNPORTED)
                elif kind == 1:
                    self.assertEqual((gkind, gsub), (1, target), label + ': submenu target')
                else:
                    self.assertEqual((gkind, gsub), (kind, 0), label + ': type and (empty) page')
            seen += len(got)
        self.assertEqual(seen, 82)
        self.assertEqual(len(UNPORTED), 3)

    def test_retired_rows_are_gone_from_the_current_menu(self):
        _, rows = self.dump()
        current = {(page, row[2], row[3]) for page, items in rows.items() for row in items}
        labels = {row[4] for items in rows.values() for row in items}
        for page, action, arg, label in RETIRED:
            self.assertNotIn(label, labels)
            self.assertNotIn((page, action, arg), current)
            self.assertNotIn(label, [r[4] for r in REFERENCE])
        # "Give as pickup" is a separate, unported v0.7.1 action, not a relabel of the retired row.
        self.assertNotIn('Give as pickup', labels)

    def test_page_ids_are_the_six_free_ids(self):
        header = HEADER.read_text()
        ids = {name: int(value) for name, value in
               re.findall(r'#define (WEAPON_\w*_PAGE) (\d+)', header)}
        self.assertEqual(sorted(ids.values()), PAGES)
        self.assertEqual(len(set(ids.values())), len(ids))
        titles = dict(re.findall(r'#define (WEAPON_\w*_TITLE) "([^"]+)"', header))
        for name, text in titles.items():
            page = ids[name.replace('_TITLE', '_PAGE')]
            self.assertEqual(text, TITLES[page])
        self.assertEqual(len(titles), len(PAGES))

    def test_every_row_that_needs_the_game_says_so(self):
        lines = TABLE.read_text().splitlines()
        checked = 0
        for previous, line in zip(lines, lines[1:]):
            stripped = line.strip()
            if not stripped.startswith('{'):
                continue
            if stripped.startswith('{.type = MENU_ITEM_BROWSE'):
                continue
            kind = int(re.match(r'\{(\d+),', stripped).group(1))
            if kind not in (0, 2, 3, 4):
                continue
            # A row either still asks for its effect, or names the v0.6 evidence once the effect exists.
            note_by_row = {
                'Infinite ammo': 'weapon_effects_tick: v0.6 .text 0x18fee',
                'No reload': 'weapon_effects_tick: v0.6 .text 0x19058',
                'Max ammo': 'weapon_effects_tick: v0.6 .text 0x18a13 -> FUN_00168e48',
                'Refill clip': 'weapon_effects_tick: v0.6 .text 0x18962',
                'Type weapon name': 'weapon_give_tick: v0.6 prompt id 2 (.text 0x1cc27 -> open_osk 0x6662a, "Weapon name"); text -> hash -> kWeaponList -> give pair (elf 0x2fe12..0x2feba)',
                'Give parachute': 'v0.6 functions/0x13e60e.c category 3/sub 2 calls functions/0x19b6b6.c, .text 0x9b6b6..0x9b739.',
                'Infinite parachutes': 'v0.6 functions/0x195f54.c .text 0x96380..0x963ec: periodic inventory check and capped refill.',
                'Explosive bullets': 'weapon_gameplay_tick: v0.6 .text 0x192f7..0x19421; ADD_OWNED_EXPLOSION',
                'One shot kill': 'weapon_gameplay_tick: v0.6 v06-disasm.txt .text 0x19427..0x19524; functions/0x15c049.c at 0x15c049',
                'Rapid fire (hold R2)': 'weapon_gameplay_tick: v0.6 v06-disasm.txt .text 0x191ba..0x1924d and 0x1958d..0x196a4; functions/0x15c18a.c',
                'Teleport gun': 'weapon_gameplay_tick: v0.6 v06-disasm.txt .text 0x196a9..0x19743; functions/0x15e809.c at 0x15e809',
                'Slow-mo aim': 'weapon_gameplay_tick + Self time-scale writer: v0.6 .text 0x9612b..0x961b8',
                'Night vision on aim (L2)': 'weapon_gameplay_tick: v0.6 .text 0x961be..0x96232, Night Vision PostFX',
                'Airstrike gun (shoot > 10 m)': 'weapon_ballistics_tick: v0.6 .text 0x98948..0x98a0d + 0x9718a..0x971c4',
                'Invisible weapon': 'weapon_ballistics_tick: v0.6 .text 0x96268..0x9629c, five-slot visibility native',
            }
            label = stripped.split('"', 2)[1]
            if label in note_by_row:
                self.assertEqual(previous.strip(), f'/* {note_by_row[label]} */')
            else:
                self.assertIn('effect: needs', previous, 'row without an effect note: ' + stripped)
            checked += 1
        self.assertEqual(sum('/* effect: needs' in line for line in lines), 45)
        self.assertEqual(checked, 60)  # the v0.6 rows that act on the game, minus the retired one

    def test_no_invented_game_addresses(self):
        for path in (TABLE, MODULE, HEADER):
            text = re.sub(r'/\*.*?\*/|//[^\n]*', '', path.read_text(), flags=re.S)
            self.assertEqual(re.findall(r'\b0x[0-9a-fA-F]{6,}\b', text), [], path.name)
            self.assertNotIn('GAME_', text, path.name)

    def test_integration_doc_matches_the_api(self):
        self.assertTrue(DOC.exists(), 'missing INTEGRATION-weapon.md')
        doc = DOC.read_text()
        header = HEADER.read_text()
        for symbol in sorted(set(re.findall(r'weapon_menu_\w+', doc))):
            self.assertIn(symbol, header, 'INTEGRATION.md names an unknown symbol: ' + symbol)
        for snippet in (
                '{1, WEAPON_MENU_PAGE, 0, 0, 0, "Weapon Menu", 0, 0, 0, 0, 0, 0, 0},',
                'case WEAPON_MENU_PAGE: return weapon_menu_title(page);',
                'return weapon_menu_count(page);',
                'return weapon_menu_item(page, index, item, label);',
                'weapon_menu_action(item->action, item->arg);'):
            self.assertIn(snippet, doc, 'INTEGRATION.md is missing: ' + snippet)


if __name__ == '__main__':
    unittest.main()
