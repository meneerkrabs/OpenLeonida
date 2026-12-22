"""Compile and drive the Self Menu module, then compare it with the v0.6 row dump.

The expected block is the reference (scratch/v06-areas/self.json: area "Self Menu", 78 rows
over v0.6 pages 49, 205, 206, 80, 207, 208, 111, 112) rewritten to this port's page ids and
printed in menu order: page id, type, action, arg and label.
"""
import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
TABLES = SRC / 'tables'

# v0.6 page -> port page. 84..89 is the coordinated block (root + five subpages); the two
# pages nested inside Abilities keep their v0.6 numbers 111 and 112.
V06_TO_PORT = {49: 84, 205: 85, 206: 86, 80: 87, 207: 88, 208: 89, 111: 111, 112: 112}

EXPECTED = """\
P|84|Self Menu|10
R|84|0|2|0|0|God mode
R|84|1|0|43|1|Full heal
R|84|2|0|43|5|Refill armour
R|84|3|2|0|0|First person (on foot)
R|84|4|6|0|0|Menus
R|84|5|1|0|0|Health & body
R|84|6|1|0|0|Movement
R|84|7|1|0|0|Abilities
R|84|8|1|0|0|Stealth & invisibility
R|84|9|1|0|0|Possess, clone, forcefield
P|85|Health & body|17
R|85|0|6|0|0|Health
R|85|1|2|0|0|Infinite health (ragdoll)
R|85|2|2|0|0|No ragdoll
R|85|3|2|0|0|Infinite breath
R|85|4|3|0|0|Health (%)
R|85|5|0|58|264|Set health
R|85|6|0|50|5|Suicide
R|85|7|6|0|0|Stamina
R|85|8|2|0|0|Infinite stamina
R|85|9|2|0|0|Infinite focus
R|85|10|2|0|0|Focus on any model
R|85|11|6|0|0|Body
R|85|12|0|43|2|Clean player
R|85|13|2|0|0|Lock sweat
R|85|14|3|0|0|Sweat (%)
R|85|15|4|0|0|Wet clothes up to (% of body)
R|85|16|2|0|0|Auto-clean
P|86|Movement|9
R|86|0|2|0|0|Super jump
R|86|1|3|0|0|Jump height
R|86|2|2|0|0|Super run
R|86|3|4|0|0|Run speed
R|86|4|4|0|0|Slow motion
R|86|5|6|0|0|No clip
R|86|6|2|0|0|No clip (L1/R1 down/up, L3 fast)
R|86|7|4|0|0|No clip speed
R|86|8|2|0|0|Walk through walls
P|87|Abilities|12
R|87|0|2|0|0|Superman (R1 up, L1 down, L3 fast)
R|87|1|2|0|0|Freeze position
R|87|2|4|0|0|Fast swim
R|87|3|0|58|257|Ragdoll now
R|87|4|2|0|0|Seatbelt
R|87|5|2|0|0|Burn mode (fire-proof)
R|87|6|1|0|0|Walk on water / air, flight
R|87|7|1|0|0|Body, look, sound
R|87|8|6|0|0|Powers
R|87|9|2|0|0|Ghost rider
R|87|10|4|58|1285|Explode myself (deadly)
R|87|11|2|0|0|Hulk: god, jump, punch
P|88|Stealth & invisibility|5
R|88|0|2|0|0|Everyone ignores you
R|88|1|2|0|0|Undetectable (NPCs and police can't see you)
R|88|2|6|0|0|Invisible
R|88|3|2|0|0|Invisible
R|88|4|3|0|0|Invisible alpha (%)
P|89|Possess, clone, forcefield|9
R|89|0|4|0|0|Forcefield
R|89|1|6|0|0|Possess
R|89|2|3|0|0|Possess radius (m)
R|89|3|0|50|1|Possess nearest ped
R|89|4|0|50|2|Return to my character
R|89|5|2|0|0|Hold Square to possess
R|89|6|6|0|0|Clone
R|89|7|0|50|3|Clone yourself
R|89|8|0|50|4|Delete clones
P|111|Body, look, sound|9
R|111|0|2|0|0|Flash invisibility
R|111|1|4|0|0|Stance
R|111|2|2|0|0|Thin body (squeeze through gaps)
R|111|3|2|0|0|Mute pain sounds
R|111|4|4|0|0|Noise (?)
R|111|5|2|0|0|Keep model after death
R|111|6|3|0|0|Damage pack #
R|111|7|0|58|258|Apply damage pack
R|111|8|0|58|259|Clear blood
P|112|Walk on water / air, flight|7
R|112|0|4|0|0|Walk on
R|112|1|2|0|0|Magic carpet (air + board)
R|112|2|2|0|0|Jetpack (Superman keys)
R|112|3|0|58|260|Smash (lift, then slam)
R|112|4|2|0|0|Psychokinesis (cars float round me)
R|112|5|0|58|265|Throw the floating cars
R|112|6|2|0|0|Sink in water (infinite breath)
"""

SOURCES = [SRC / 'self_menu.c', TABLES / 'menu_self.c']


class SelfMenu(unittest.TestCase):
    def run_probe(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'self-menu'
            subprocess.run([
                os.getenv('CC', 'cc'), '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=',
                '-I', str(SRC), str(HERE / 'test_self_menu.c'),
                str(SRC / 'self_menu.c'), str(TABLES / 'menu_self.c'), '-o', str(exe),
            ], check=True, timeout=30)
            return subprocess.run([exe], capture_output=True, text=True, timeout=10)

    def test_rows_match_the_v06_dump_in_order(self):
        run = self.run_probe()
        self.assertEqual(run.returncode, 0, run.stderr)
        lines = run.stdout.splitlines()
        self.assertEqual(lines[0], 'pages=8')
        self.assertEqual(lines[-1], 'state OK')
        self.assertEqual('\n'.join(lines[1:-1]), EXPECTED.rstrip('\n'))

    def test_page_ids_do_not_shadow_generated_pages(self):
        pages = (TABLES / 'menu_pages.c').read_text()
        count = int(re.search(r'const MenuPage kPages\[(\d+)\]', pages).group(1))
        ids = sorted(V06_TO_PORT.values())
        self.assertEqual(len(ids), len(set(ids)))
        for page in ids:
            self.assertGreaterEqual(page, count, f'page {page} would overwrite a generated page')
        header = (SRC / 'self_menu.h').read_text()
        for page in ids:
            self.assertIn(f' {page}', header)

    def test_module_holds_no_game_addresses(self):
        for source in SOURCES + [SRC / 'self_menu.h']:
            # v0.6 ELF/decomp offsets in evidence comments are not game addresses in the table.
            text = re.sub(r'/\*.*?\*/', '', source.read_text(), flags=re.S)
            self.assertEqual(re.findall(r'0x[0-9A-Fa-f]{6,}', text), [], source.name)

    def test_every_effect_row_says_what_it_needs(self):
        rows = [line for line in EXPECTED.splitlines() if line.startswith('R|')]
        effects = [r for r in rows if r.split('|')[3] not in ('1', '6')]
        text = (TABLES / 'menu_self.c').read_text()
        harness = (HERE / 'test_self_effects.c').read_text() + (HERE / 'test_playermodel_effects.c').read_text()
        annotations = re.findall(r'\{\.type = (?:0|2|3|4),[^\n]*? /\* (effect: [^\n]*?) \*/', text)
        self.assertEqual(len(annotations), len(effects))
        for annotation in annotations:
            if annotation.startswith('effect: needs '):
                continue
            evidence = re.fullmatch(r'effect: connected; v0\.6 (?:0x[0-9a-f]+\.c|leonida06-menu\.elf) @ '
                                    r'0x[0-9a-f]+(?:/0x[0-9a-f]+)?; (test_\w+)(?:; .+)?', annotation)
            if evidence is None:
                # Tweede bewijsvorm: op de console gemeten in plaats van uit de v0.6-ELF.
                # Ook dan moet er een test met die naam bestaan, anders is het een claim zonder bewijs.
                measured = re.fullmatch(r'effect: connected; measured \d{4}-\d{2}-\d{2} [^;]+; (test_\w+)(?:; .+)?',
                                        annotation)
                if measured is None:
                    self.fail(annotation)
                self.assertTrue((HERE / f'{measured[1]}.py').exists(), f'geen testbestand voor {measured[1]}')
                continue
            self.assertRegex(harness, rf'\b{evidence[1]}(?:\(\);|\}};)')
        self.assertEqual(len(rows), 78)
        self.assertEqual(len({r.split('|')[1] for r in rows}), 8)

    def test_runtime_routes_self_rows_and_ticks(self):
        # Check the compiled sources rather than an external INTEGRATION.md snapshot.
        routes = {
            'items.c': ['if (self_menu_page(page)) return self_menu_item(page, index, item, label);'],
            'pad.c': ['case OL_SELF_PAGE:', 'return self_menu_count(page);',
                      'if (!self_effects_request(g_page, item->action, item->arg)) sound_hash(0x45021b6f);'],
            'gfx_tick.c': ['return self_menu_title(page);'],
            'hooks.c': ['self_focus_tick();', 'self_move_tick();', 'self_swim_tick();',
                        'self_camera_tick();', 'self_stealth_tick();'],
            'teleport.c': ['self_effects_tick();', 'self_noclip_tick();'],
        }
        for name, hooks in routes.items():
            code = re.sub(r'/\*.*?\*/|//[^\n]*', '', (SRC / name).read_text(), flags=re.S)
            for hook in hooks:
                self.assertIn(hook, code, name + ': ' + hook)


if __name__ == '__main__':
    unittest.main()
