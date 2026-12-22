"""Compile and drive the Vehicle subpage module, then compare it with the v0.6 row dump.

The reference is scratch/v06-areas/vehicle.json (area "Vehicle Menu", pages 42, 81, 90, 110, 177: 72 rows) rewritten
to this port's page ids (130 = p42, 131 = p81, 132 = p90, 133 = p110, 134 = p177) and printed in menu order: page
id, type, action, arg and label. The same rows are embedded below as EXPECTED so the test also runs on a machine
without the scratch file. Slider ranges, choice lists and defaults come from the v0.6 image
(tools/v06_row_metadata.py --page N) and are checked against the row dump printed by the C probe.
"""
import json
import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
TABLES = SRC / 'tables'
V06_JSON = Path('/path/to/home/.hermes/cache/scratch/v06-areas/vehicle.json')

V06_TO_PORT = {42: 130, 81: 131, 90: 132, 110: 133, 177: 134}
V06_PAGE_ORDER = [42, 81, 90, 110, 177]

# page id, type, action, arg, label: one line per v0.6 row in menu order.
EXPECTED = """\
R|130|0|6|0|0|Colour
R|130|1|3|0|0|Colour
R|130|2|4|0|0|Finish
R|130|3|6|0|0|Rainbow
R|130|4|2|0|0|Rainbow paint
R|130|5|3|0|0|Rainbow speed
R|130|6|6|0|0|Game shop paints
R|130|7|1|0|114|Paint types (pearl, flake)
R|130|8|1|0|115|Respray colours (by name)
R|130|9|1|0|84|Wraps & liveries (gold)
R|130|10|1|0|116|Body trim (gold, carbon)
R|131|0|6|0|0|Car
R|131|1|2|0|0|Freeze vehicle
R|131|2|2|0|0|Car on fire
R|131|3|2|0|0|Keep engine on
R|131|4|2|0|0|Drift mode (low tyre grip)
R|131|5|6|0|0|Driving
R|131|6|2|0|0|Instant stop (L2+X)
R|131|7|4|0|0|Car weapons (hold R3)
R|131|8|2|0|0|Hydraulics (L1 + stick)
R|131|9|2|0|0|Collision bomb
R|131|10|4|58|513|Trick (in a car, X runs it)
R|131|11|4|0|0|Speed limiter (my car)
R|131|12|2|0|0|Auto-drive to waypoint (driver)
R|131|13|4|0|0|R1 stunt (hold R1)
R|131|14|2|0|0|Spin
R|131|15|6|0|0|Lights and siren
R|131|16|4|0|0|Indicators
R|131|17|2|0|0|Siren
R|131|18|2|0|0|Mute siren
R|131|19|4|0|0|See-through
R|131|20|6|0|0|Seats
R|131|21|0|58|514|Next seat
R|131|22|0|58|516|Shuffle seat (animated)
R|131|23|6|0|0|Last car
R|131|24|4|0|0|Carry nearest car
R|131|25|0|58|534|Last car: come to me
R|131|26|0|58|533|Clone last car (model)
R|132|0|2|0|0|Spawn inside
R|132|1|2|0|0|Aircraft spawn in the air
R|132|2|2|0|0|Delete previous spawn
R|132|3|2|0|0|Random style
R|132|4|2|0|0|Spawn customized
R|132|5|0|26|0|Delete last spawned
R|133|0|6|0|0|Suspension
R|133|1|3|0|0|Ride height
R|133|2|3|0|0|Ride height front
R|133|3|3|0|0|Ride height rear
R|133|4|3|0|0|Camber
R|133|5|3|0|0|Camber front
R|133|6|3|0|0|Camber rear
R|133|7|6|0|0|Wheels
R|133|8|3|0|0|Track width
R|133|9|3|0|0|Track width front
R|133|10|3|0|0|Track width rear
R|133|11|3|0|0|Rim size
R|133|12|3|0|0|Rim size front
R|133|13|3|0|0|Rim size rear
R|133|14|3|0|0|Wheel size
R|133|15|3|0|0|Wheel size front
R|133|16|3|0|0|Wheel size rear
R|133|17|3|0|0|Wheel width
R|133|18|3|0|0|Wheel width front
R|133|19|3|0|0|Wheel width rear
R|133|20|1|0|0|Wheel design (Customize)
R|133|21|6|0|0|Lights
R|133|22|4|0|0|Tail light tint (?)
R|133|23|4|0|0|Headlight tint (?)
R|133|24|0|30|1|Reset to stock
R|134|0|4|0|0|Disguise
R|134|1|3|0|0|Height (m)
R|134|2|2|0|0|Disguise my car
"""

# v0.6 image: (page, row) -> slider (min, max, step, decimals, default) or choice (names, default).
SLIDERS = {
    (130, 1): (0, 140, 1, 0, 20), (130, 5): (1, 10, 1, 0, 3),
    (133, 1): (-30, 30, 1, 0, 0), (133, 2): (-30, 30, 1, 0, 0), (133, 3): (-30, 30, 1, 0, 0),
    (133, 4): (-10, 10, 1, 0, 0), (133, 5): (-10, 10, 1, 0, 0), (133, 6): (-10, 10, 1, 0, 0),
    (133, 8): (-8, 30, 1, 0, 0), (133, 9): (-8, 30, 1, 0, 0), (133, 10): (-8, 30, 1, 0, 0),
    (133, 11): (-15, 20, 1, 0, 0), (133, 12): (-15, 20, 1, 0, 0), (133, 13): (-15, 20, 1, 0, 0),
    (133, 14): (-8, 15, 1, 0, 0), (133, 15): (-8, 15, 1, 0, 0), (133, 16): (-8, 15, 1, 0, 0),
    (133, 17): (-6, 10, 1, 0, 0), (133, 18): (-6, 10, 1, 0, 0), (133, 19): (-6, 10, 1, 0, 0),
    (134, 1): (-100, 300, 10, 2, 50),
}
TINTS = ['Stock', 'None', 'Red', 'Smoked 30%', 'Smoked 50%', 'Smoked 70%', 'Smoked 90%', 'Blue', 'Cyan', 'Green',
         'Orange', 'Pink', 'Purple', 'Yellow']
CHOICES = {
    (130, 2): ['Gloss', 'Metallic', 'Matte', 'Satin', 'Matte metallic', 'Satin metallic', 'Chrome'],
    (131, 7): ['Off', 'MG', 'Grenade', 'Rocket', 'Flare', 'Bombs (aircraft)'],
    (131, 10): ['Kickflip', 'Backflip', 'Bunny hop', '360 spin', 'Launch', 'Front flip', 'Slingshot'],
    (131, 11): ['Off', '30 km/h', '50 km/h', '80 km/h', '120 km/h', '160 km/h'],
    (131, 13): ['Off', 'Wheelie', 'Stoppie', 'Two wheels L', 'Two wheels R'],
    (131, 16): ['Off', 'Hazards', 'Left', 'Right'],
    (131, 19): ['Off', '25 %', '50 %', '75 %', '90 %'],
    (131, 24): ['Off', 'Tow behind', 'On my roof', 'On the forks'],
    (133, 22): TINTS, (133, 23): TINTS,
    (134, 0): ['Bike ramp', 'Bowling ramp', 'Shipping container', 'Giant tyre', 'Hay bale', 'Dumpster', 'Sofa',
              'Piano', 'Portable toilet', 'Coffin', 'Shopping cart', 'Dinghy'],
}
# v0.6 .data defaults of the toggles (.bss toggles start at 0).
TOGGLE_DEFAULTS = {(132, 0): 1, (132, 2): 1}
# Subpage targets: v0.6 page 40/41 are the open menu's Customize (40) and Paint list (41); the argument stays.
SUBPAGES = {(130, 7): 41, (130, 8): 41, (130, 9): 41, (130, 10): 41, (133, 20): 40}

# The menu module and its tables hold no game address at all (the effect code and the game seam are separate files
# and cite their call sites there).
SOURCES = [SRC / 'vehsub_menu.c', SRC / 'vehsub_menu.h', TABLES / 'menu_vehsub.c', SRC / 'vehsub_game.h']


class VehsubMenu(unittest.TestCase):
    def run_probe(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'vehsub-menu'
            subprocess.run([
                os.getenv('CC', 'cc'), '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=',
                '-I', str(SRC), str(HERE / 'test_vehsub_menu.c'),
                str(SRC / 'vehsub_menu.c'), str(SRC / 'vehsub_effects.c'), str(TABLES / 'menu_vehsub.c'),
                str(HERE / 'fx_host_stub.c'), '-lm', '-o', str(exe),
            ], check=True, timeout=30)
            return subprocess.run([exe], capture_output=True, text=True, timeout=10)

    def rows(self):
        run = self.run_probe()
        self.assertEqual(run.returncode, 0, run.stderr)
        lines = run.stdout.splitlines()
        self.assertEqual(lines[0], 'pages=5')
        self.assertEqual(lines[-1], 'state OK')
        pages = [l for l in lines if l.startswith('P|')]
        self.assertEqual(pages, ['P|130|Paint|11', 'P|131|Extras|27', 'P|132|Spawn Options Menu|6',
                                 'P|133|Stance & wheels|25', 'P|134|Funny car|3'])
        return [l for l in lines if l.startswith('R|')]

    def test_rows_match_the_v06_dump_in_order(self):
        rows = self.rows()
        core = ['|'.join(l.split('|')[:7]) for l in rows]
        self.assertEqual('\n'.join(core), EXPECTED.rstrip('\n'))
        self.assertEqual(len(rows), 72)

    def test_rows_match_the_v06_json_when_present(self):
        if not V06_JSON.exists():
            self.skipTest(f'{V06_JSON} not on this machine')
        data = json.loads(V06_JSON.read_text())
        ref = [r for r in data if r['area'] == 'Vehicle Menu' and r['page'] in V06_PAGE_ORDER]
        self.assertEqual(len(ref), 72)
        core = ['|'.join(l.split('|')[:7]) for l in self.rows()]
        # Per row: the port page id, the row index inside its v0.6 page, type, action, arg, label.
        seen = {}
        expected = []
        for r in ref:
            i = seen.get(r['page'], 0)
            seen[r['page']] = i + 1
            expected.append(f"R|{V06_TO_PORT[r['page']]}|{i}|{r['type']}|{r['action']}|{r['arg']}|{r['label']}")
        self.assertEqual(core, expected)

    def test_sliders_choices_and_defaults_come_from_the_v06_image(self):
        rows = self.rows()
        parsed = [l.split('|') for l in rows]
        self.assertEqual(len(parsed), 72)
        by_pos = {(int(p[1]), int(p[2])): p for p in parsed}
        for (page, row), (lo, hi, step, decimals, default) in SLIDERS.items():
            self.assertEqual(by_pos[(page, row)][7:], [f'min={lo}', f'max={hi}', f'step={step}',
                                                        f'decimals={decimals}', f'default={default}'],
                             f'page {page} row {row}')
            self.assertEqual(by_pos[(page, row)][3], '3')
        self.assertEqual(len(SLIDERS), 21)
        for (page, row), names in CHOICES.items():
            self.assertEqual(by_pos[(page, row)][3], '4')
            self.assertEqual(by_pos[(page, row)][7:], names, f'page {page} row {row}')
        self.assertEqual(sum(1 for p in parsed if p[3] == '4'), len(CHOICES))
        self.assertEqual(sum(1 for p in parsed if p[3] == '3'), len(SLIDERS))
        for (page, row), default in TOGGLE_DEFAULTS.items():
            self.assertEqual(by_pos[(page, row)][7:], [f'default={default}'])
        for (page, row), target in SUBPAGES.items():
            self.assertEqual(by_pos[(page, row)][7:], [f'page={target}'])

    def test_page_ids_stay_inside_the_assigned_block(self):
        pages = (TABLES / 'menu_pages.c').read_text()
        count = int(re.search(r'const MenuPage kPages\[(\d+)\]', pages).group(1))
        for page in V06_TO_PORT.values():
            self.assertGreaterEqual(page, count)
            self.assertTrue(130 <= page <= 135)
        header = (SRC / 'vehsub_menu.h').read_text()
        for page in V06_TO_PORT.values():
            self.assertIn(f' {page}', header)
        self.assertNotIn('kPages', (TABLES / 'menu_vehsub.c').read_text().split('#include "tables.h"')[1])

    def test_module_holds_no_game_addresses_outside_the_game_seam(self):
        for source in SOURCES:
            # Comments cite v0.6 call sites (evidence); the code itself must hold no address.
            text = re.sub(r'/\*.*?\*/', '', source.read_text(), flags=re.S)
            text = re.sub(r'//.*', '', text)
            self.assertEqual(re.findall(r'0x[0-9A-Fa-f]{6,}', text), [], source.name)

    def test_every_row_says_what_it_does_or_needs(self):
        # Every non-header row carries exactly one marker: werkt (effect implemented), deels (partly), link (points
        # at an open page and still needs the mapping) or "effect: needs" (request, with what is missing).
        text = (TABLES / 'menu_vehsub.c').read_text()
        row_lines = [l.lstrip() for l in text.splitlines() if l.lstrip().startswith('{.type')]
        self.assertEqual(len(row_lines), 72)
        counts = {'werkt': 0, 'deels': 0, 'link': 0, 'needs': 0}
        self.assertEqual(sum(1 for l in row_lines if l.startswith('{.type = 6')), 11)
        for line in row_lines:
            if line.startswith('{.type = 6'):
                self.assertNotIn('/*', line)
                continue
            found = [m for m in ('/* werkt', '/* deels', '/* link', '/* effect: needs') if m in line]
            self.assertEqual(len(found), 1, line)
            if '/* werkt' in line:
                counts['werkt'] += 1
            elif '/* deels' in line:
                counts['deels'] += 1
            elif '/* link' in line:
                counts['link'] += 1
            else:
                counts['needs'] += 1
        # 12-2026: de tien Extras-rijen zijn uit v0.6 getranscribeerd (fun_vehicle.c) en staan
        # daarmee op 'deels': de aanroepen zijn vastgelegd, de game-side grip/waypoint-writer
        # is een gat in v0.6 zelf. De verdeling verschuift dus van needs naar deels.
        self.assertEqual(counts, {'werkt': 40, 'deels': 11, 'link': 4, 'needs': 6})

    def test_integration_notes_carry_the_real_hook_lines(self):
        # The integration notes live in the deliverable until the main agent merges them into LeonidaMenu/INTEGRATION.md.
        notes_path = HERE.parent / 'INTEGRATION.md'
        notes = notes_path.read_text() if notes_path.exists() else ''
        if 'vehsub_menu' not in notes:
            self.skipTest('vehsub integration notes not merged into LeonidaMenu/INTEGRATION.md yet')
        for hook in (
            'if (vehsub_menu_page(page)) return vehsub_menu_item(page, index, item, label);',
            'case OL_VEHSUB_PAINT_PAGE:',
            'return vehsub_menu_count(page);',
            'if (vehsub_menu_action(g_page, item->action, item->arg)) return;',
            'return vehsub_menu_title(page);',
            'vehsub_menu_tick();',
        ):
            self.assertIn(hook, notes)


if __name__ == '__main__':
    unittest.main()
