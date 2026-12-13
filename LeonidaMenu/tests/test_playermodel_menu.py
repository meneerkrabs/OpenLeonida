"""Compile and drive the Player Model module, then compare it with the v0.6 row dump.

The expected block is the reference (scratch/v06-areas/playermodel.json: area "Player Model Menu",
the 43 rows with status "deels: ontbreekt" over v0.6 pages 19, 62, 213, 196, 197) rewritten to
this port's page ids and printed in menu order. The rows that already are rows of the generated
kPlayer table (Model Changer, Outfit Changer, Model favorites (XML)) are left out, see INTEGRATION.md.
"""
import json
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
TABLES = SRC / 'tables'
REPO = SRC.parent.parent

# v0.6 page -> port page. 136..142 is the coordinated block assigned to this area.
V06_TO_PORT = {19: 136, 62: 137, 213: 138, 196: 139, 197: 140}

EXPECTED = """\
P|136|Player Model Menu|20
R|136|0|6|0|0|Model
R|136|1|0|53|1|Type model name
R|136|2|0|50|2|Back to my character
R|136|3|6|0|0|Favorites
R|136|4|0|52|40|Favorite current model
R|136|5|6|0|0|Outfits
R|136|6|1|0|0|Outfit presets
L|136|6|137
R|136|7|6|0|0|Outfit options
R|136|8|2|0|0|Lock outfit
R|136|9|2|0|0|Keep look, allow accessories
R|136|10|4|0|0|Random outfit every (saved!)
R|136|11|6|0|0|Model options
R|136|12|2|0|0|Keep weapons on model change
R|136|13|2|0|0|Animal attack (R2)
R|136|14|5|0|0|Fight & grab on a model
T|136|14|try rows below
R|136|15|2|0|0|Use Lucia's animations
R|136|16|2|0|0|Use Jason's animations
R|136|17|6|0|0|Story
R|136|18|5|0|0|Shops & items on a model
T|136|18|need Soft swap
R|136|19|1|0|0|Soft swap (the story keeps working)
L|136|19|138
P|137|Outfit presets|18
R|137|0|3|0|0|Slot
R|137|1|5|0|0|In this slot
T|137|1|empty
R|137|2|0|52|1|Save current outfit here
R|137|3|0|52|2|Load (model, then outfit)
R|137|4|0|52|3|Clear this slot
R|137|5|1|0|0|Saved outfits (XML)
L|137|5|52
R|137|6|6|0|0|Current model
R|137|7|0|52|4|Naked (take off all clothes)
R|137|8|0|52|6|Random outfit
R|137|9|0|52|14|Remove tattoos
R|137|10|0|52|5|Undo last change
R|137|11|6|0|0|Nearest ped (30 m)
R|137|12|0|52|7|Random outfit for nearest ped
R|137|13|0|52|13|Remove tattoos of nearest ped
R|137|14|6|0|0|Jason / Lucia
R|137|15|1|0|0|Jason
L|137|15|139
R|137|16|1|0|0|Lucia
L|137|16|140
R|137|17|5|0|0|Presets file
T|137|17|
P|138|Soft swap|9
R|138|0|5|0|0|1.
T|138|0|Model Changer: pick a human
R|138|1|5|0|0|2.
T|138|1|Switch on Lucia or Jason
R|138|2|5|0|0|3.
T|138|2|Load a save: the swap starts
R|138|3|5|0|0|Both
T|138|3|repeat 1-2 for the other
R|138|4|6|0|0|Swap
R|138|5|2|0|0|Lucia plays as this model
R|138|6|2|0|0|Jason plays as this model
R|138|7|2|0|0|Keep the model's walk & voice
R|138|8|5|0|0|Status
T|138|8|off
P|139|Jason|2
R|139|0|1|0|3|Ready outfits
L|139|0|20
R|139|1|0|52|20|Load this slot on Jason
P|140|Lucia|2
R|140|0|1|0|2|Ready outfits
L|140|0|20
R|140|1|0|52|21|Load this slot on Lucia
"""

SOURCES = [SRC / 'playermodel_menu.c', TABLES / 'menu_playermodel.c']


class PlayerModelMenu(unittest.TestCase):
    def run_probe(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'playermodel-menu'
            subprocess.run([
                'cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=',
                '-I', str(SRC), str(HERE / 'test_playermodel_menu.c'),
                str(SRC / 'playermodel_menu.c'), str(TABLES / 'menu_playermodel.c'), '-o', str(exe),
            ], check=True, timeout=30)
            return subprocess.run([exe], capture_output=True, text=True, timeout=10)

    def test_rows_match_the_v06_dump_in_order(self):
        run = self.run_probe()
        self.assertEqual(run.returncode, 0, run.stderr)
        lines = run.stdout.splitlines()
        self.assertEqual(lines[0], 'pages=5')
        self.assertEqual(lines[-1], 'state OK')
        self.assertEqual('\n'.join(lines[1:-1]), EXPECTED.rstrip('\n'))

    def test_v06_dump_when_available(self):
        """Cross-check the hardcoded block against the scratch dump and the row metadata."""
        dump = Path('/path/to/home/.hermes/cache/scratch/v06-areas/playermodel.json')
        meta = REPO / 'parity/v06/row-metadata.json'
        if not dump.exists() or not meta.exists():
            self.skipTest('scratch v0.6 row dump not on this machine')
        with open(dump) as f:
            rows = [r for r in json.load(f) if r['status'] == 'deels: ontbreekt']
        self.assertEqual(len(rows), 43)
        got = [l for l in EXPECTED.splitlines() if l.startswith('R|') and l.split('|')[3] != '6']
        missing = {'Model favorites (XML)', "Nearby peds' outfits"}
        order = [19, 62, 213, 196, 197]  # menu order of the pages, the dump lists 196/197 before 213
        wanted = sorted((r for r in rows if r['label'] not in missing), key=lambda r: (order.index(r['page']), rows.index(r)))
        self.assertEqual(len(got), len(wanted))
        for line, row in zip(got, wanted):
            _, page, index, kind, action, arg, label = line.split('|', 6)
            self.assertEqual(int(page), V06_TO_PORT[row['page']], row['label'])
            self.assertEqual((int(kind), int(action), int(arg), label),
                             (row['type'], row['action'], row['arg'], row['label']))
        # the two left-out rows are the ones the open menu already has / has no target page for
        self.assertEqual({r['label'] for r in rows if r['label'] in missing}, missing)
        with open(meta) as f:
            pages = json.load(f)['pages']
        slot = pages['62'][0]
        self.assertEqual((slot['min'], slot['max'], slot['step'], slot['value_initial']), (1, 20, 1, 1))
        every = pages['19'][14]
        self.assertEqual((every['min'], every['max'], every['choices']), (0, 3, ['Off', '5 s', '10 s', '30 s']))
        self.assertEqual(pages['19'][17]['value_initial'], 1)

    def test_page_ids_do_not_shadow_generated_pages(self):
        pages = (TABLES / 'menu_pages.c').read_text()
        count = int(re.search(r'const MenuPage kPages\[(\d+)\]', pages).group(1))
        ids = sorted(V06_TO_PORT.values())
        self.assertEqual(len(ids), len(set(ids)))
        for page in ids:
            self.assertTrue(136 <= page <= 142, page)
            self.assertGreaterEqual(page, count, f'page {page} would overwrite a generated page')
        header = (SRC / 'playermodel_menu.h').read_text()
        for page in ids:
            self.assertIn(f' {page}', header)

    def test_module_holds_no_game_addresses(self):
        """The menu module never calls the game: no address literal in its code (comments may cite
        the v0.6 evidence)."""
        for source in SOURCES + [SRC / 'playermodel_menu.h']:
            text = re.sub(r'/\*.*?\*/', '', source.read_text(), flags=re.S)
            self.assertEqual(re.findall(r'0x[0-9A-Fa-f]{4,}', text), [], source.name)

    def test_every_effect_row_says_what_it_does_or_needs(self):
        """Rows that are not a header, subpage or read-only text carry a trailing comment that
        either names the effect module (implemented, host-tested) or says "effect: needs"."""
        text = (TABLES / 'menu_playermodel.c').read_text()
        effects = (SRC / 'playermodel_effects.c').read_text()
        table = {}
        for line in text.splitlines():
            if '{.type = ' not in line:
                continue
            m = re.match(r'\s*\{\.type = (\d),.*?\.label = "([^"]*)".*?\},(?: /\* (.*?) \*/)?$', line)
            self.assertTrue(m, line)
            table[m.group(2)] = (m.group(1), m.group(3) or '')
        rows = [l.split('|', 6) for l in EXPECTED.splitlines() if l.startswith('R|')]
        counts = {'implemented': 0, 'needs': 0}
        for _, page, index, kind, action, arg, label in rows:
            if kind in ('1', '5', '6'):
                continue
            self.assertIn(label, table)
            self.assertEqual(table[label][0], kind, label)
            comment = table[label][1]
            is_open = comment.startswith('effect: needs')
            self.assertTrue(is_open or 'playermodel_effects.c' in comment, f'{label}: {comment!r}')
            counts['needs' if is_open else 'implemented'] += 1
        self.assertEqual(sum(counts.values()), 25)
        self.assertEqual(text.count('effect: needs'), counts['needs'])

    def test_integration_notes_carry_the_real_hook_lines(self):
        # the deliverable layout puts INTEGRATION.md next to LeonidaMenu/, the private copy keeps it there too
        candidates = [SRC.parent / 'INTEGRATION-playermodel.md', SRC.parent.parent / 'INTEGRATION.md', SRC.parent / 'INTEGRATION.md']
        notes = '\n'.join(c.read_text() for c in candidates if c.exists())
        for hook in (
            'if (playermodel_menu_page(page)) return playermodel_menu_item(page, index, item, label);',
            'return playermodel_menu_count(page);',
            'if (!playermodel_effects_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);',
            'return playermodel_menu_title(page);',
            'kPlayer[5]',
        ):
            self.assertIn(hook, notes)


if __name__ == '__main__':
    unittest.main()
