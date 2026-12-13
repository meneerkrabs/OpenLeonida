"""Bodyguard Menu (Leonida v0.6 p63/66/85/159/181/237/238): row parity, state wiring and dispatch.

The expected rows are the v0.6 dump verbatim (page, type, action, arg, type-1 target page, label). The test
compiles the real tables and glue and compares what the menu would draw, so a dropped or reordered row fails.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'

# page|type|action|arg|target-v0.6-page (type 1 only)|label
EXPECTED = """63|4|0|0|0|Play on
63|3|0|0|0|Radius (m)
63|0|53|3|0|Type animation (dict clip)
63|0|53|4|0|Type facial animation (dict clip)
63|2|0|0|0|Loop
63|4|0|0|0|Blend (smooth loop)
63|0|53|5|0|Stop animation
63|1|0|0|161|Playing now
63|4|0|0|0|Walk style (mood)
63|4|0|0|0|Sync with partner (?)
63|1|0|1048581|70|Paired (ready)
63|1|0|0|85|Face, scenarios, voice
63|6|0|0|0|Quick
63|1|0|1048576|70|Dances
63|1|0|1048577|70|Strip club
63|1|0|1048578|70|Sexy
63|1|0|1048579|70|Gestures
63|1|0|1048580|70|Fun
63|6|0|0|0|All animations
63|1|0|0|70|Facial (182)
63|1|0|1|70|Dances (1362)
63|1|0|2|70|Workout (288)
63|1|0|3|70|Phone &amp; selfies (2018)
63|1|0|4|70|Smoking &amp; drinking (4393)
63|1|0|5|70|Gestures &amp; reactions (7972)
63|1|0|6|70|Animals (4276)
63|1|0|7|70|Vehicles (12065)
63|1|0|8|70|Combat (9311)
63|1|0|9|70|Sitting &amp; lying (5127)
63|1|0|10|70|Movement (6925)
63|1|0|11|70|Ambient &amp; scenarios (3319)
63|1|0|12|70|Cutscenes &amp; missions (7220)
63|1|0|13|70|Other (5661)
66|0|50|6|0|Spawn bodyguard(s)
66|0|50|7|0|Delete all bodyguards
66|0|50|9|0|Kill all bodyguards
66|0|53|5|0|Stop animation
66|0|50|8|0|Give weapon to guards
66|0|50|11|0|Revive dead ped next to me
66|2|0|0|0|Invincible
66|2|0|0|0|Follow me
66|2|0|0|0|Attack my target
66|2|0|0|0|Hold fire until I shoot
66|3|0|0|0|Max chase distance (m)
66|6|0|0|0|Guards
66|1|0|0|17|Pick model (Model Changer list)
66|0|50|12|0|Type model name
66|3|0|0|0|Count
66|4|0|0|0|Weapon
66|0|53|6|0|Type weapon name for guards
66|4|0|0|0|Formation
66|3|0|0|0|Spacing (m)
66|6|0|0|0|Menus
66|1|0|3|63|Animations (play on bodyguards)
66|1|0|2|22|Outfit Changer (dress guards)
66|3|0|0|0|Guard to dress (0 = all)
66|1|0|2|99|Consumables (guards use them)
66|3|0|0|0|Guard to use them (0 = all)
66|1|0|0|250|Outfits per bodyguard
66|1|0|0|159|Vehicle convoy
66|1|0|2|100|Weapon Editor (guards' guns)
66|1|0|0|237|Other peds
66|1|0|0|238|Player actions
85|4|0|0|0|Face dict
85|3|0|0|0|Face clip #
85|0|58|1282|0|Play face clip
85|0|58|1287|0|Stop face clip
85|4|58|1283|0|Scenario
85|0|58|1284|0|Stop scenario
85|6|0|0|0|Voice
85|3|0|0|0|Pain sound type
85|0|58|1286|0|Say ouch
159|2|0|0|0|Convoy (guards drive behind me)
159|5|0|0|0|Convoy
159|6|0|0|0|Convoy cars (up to 3)
159|0|74|1|0|Add nearest empty car
159|0|74|2|0|Add my car (I take another)
159|1|0|0|38|Spawn convoy car (vehicle list)
159|0|74|3|0|Remove convoy cars
181|4|0|0|0|Model
181|3|0|0|0|Count
181|4|0|0|0|Weapon
181|0|58|2049|0|Spawn attackers
181|4|58|2058|0|Vehicle attackers
181|4|58|2051|0|Clone of me as
181|0|58|2059|0|Passengers in my car
181|0|58|2060|0|Sentry here
181|0|58|2079|0|Attack dogs (?)
181|0|58|2050|0|Delete attackers
237|1|0|0|181|Spawn and attackers
237|6|0|0|0|Pet & chauffeur
237|4|58|2061|0|Pet
237|4|58|2062|0|Chauffeur to waypoint
237|0|58|2063|0|Dismiss chauffeur
237|6|0|0|0|Clean up
237|0|58|2057|0|Delete spawned peds
238|4|0|0|0|Walk me to waypoint
238|0|58|2065|0|Become nearest animal
238|0|58|2066|0|Return to my body
238|0|58|2067|0|Tennis swing (+racket, saved)"""

# This port's page id for every v0.6 page that the area's dump covers. Everything else stays a placeholder.
PORTED = {66: 66, 63: 67, 85: 68, 159: 69, 181: 70, 237: 71, 238: 72}
TITLES = {
    66: 'Bodyguard Menu',
    67: 'Animations (play on bodyguards)',
    68: 'Face, scenarios, voice',
    69: 'Vehicle convoy',
    70: 'Spawn and attackers',
    71: 'Other peds',
    72: 'Player actions',
}

PROBE = r'''
#include <stdio.h>
#include "tables.h"
#include "bodyguard_menu.h"

typedef struct Page { int page; const MenuItem* items; int count; } Page;
static const Page kProbe[] = {
    {66, kBodyguard, 30}, {67, kBodyguardAnimations, 33}, {68, kBodyguardFace, 9}, {69, kBodyguardConvoy, 7},
    {70, kBodyguardAttackers, 10}, {71, kBodyguardOtherPeds, 7}, {72, kBodyguardPlayerActions, 4},
};

int main(int argc, char** argv)
{
    (void)argv;
    if (argc > 1) {
        /* Action queue: every v0.6 action is accepted, anything else is ignored. */
        bodyguard_menu_action(50, 6);
        printf("queue|%d|%d|%u\n", g_bodyguard.pending_action, g_bodyguard.pending_arg, g_bodyguard.requests);
        bodyguard_menu_action(99, 1);
        printf("queue|%d|%d|%u\n", g_bodyguard.pending_action, g_bodyguard.pending_arg, g_bodyguard.requests);
        bodyguard_menu_action(74, 3);
        printf("queue|%d|%d|%u\n", g_bodyguard.pending_action, g_bodyguard.pending_arg, g_bodyguard.requests);
        MenuItem item;
        char label[192];
        bodyguard_menu_item(69, 1, &item, label);
        printf("convoy|%d|%s|%s\n", item.type, item.label, item.text);
        printf("empty|%d|%d|%d\n", bodyguard_menu_is_page(65), bodyguard_menu_count(65), bodyguard_menu_page_title(65) != 0);
        return 0;
    }
    for (unsigned p = 0; p < sizeof kProbe / sizeof kProbe[0]; ++p) {
        printf("page|%d|%d|%s\n", kProbe[p].page, bodyguard_menu_count(kProbe[p].page),
               bodyguard_menu_page_title(kProbe[p].page));
        if (bodyguard_menu_count(kProbe[p].page) != kProbe[p].count) return 1;
        for (int i = 0; i < kProbe[p].count; ++i) {
            MenuItem item;
            char label[192];
            if (!bodyguard_menu_item(kProbe[p].page, i, &item, label)) return 2;
            printf("row|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%s|%s\n", kProbe[p].page, i, item.type, item.page,
                   item.action, item.arg, item.value != 0, item.min, item.max, item.step, item.label,
                   item.text ? item.text : "");
        }
    }
    if (bodyguard_menu_item(66, 30, &(MenuItem){0}, (char[192]){0})) return 3;
    return 0;
}
'''


class BodyguardMenu(unittest.TestCase):
    def build(self, tmp, extra=()):
        exe = Path(tmp) / 'bodyguard'
        probe = Path(tmp) / 'probe.c'
        probe.write_text(PROBE)
        subprocess.run([
            'cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=',
            '-I', str(SRC), str(probe), str(SRC / 'bodyguard_menu.c'),
            str(SRC / 'tables' / 'menu_bodyguard.c'), *extra, '-o', str(exe),
        ], check=True, timeout=20)
        return exe

    def rows(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = self.build(tmp)
            run = subprocess.run([exe], capture_output=True, text=True, timeout=5)
        self.assertEqual(run.returncode, 0, run.stderr)
        pages, rows = {}, []
        for line in run.stdout.splitlines():
            f = line.split('|')
            if f[0] == 'page':
                pages[int(f[1])] = (int(f[2]), f[3])
            else:
                rows.append((int(f[1]), int(f[2]), int(f[3]), int(f[4]), int(f[5]), int(f[6]),
                             int(f[7]), int(f[8]), int(f[9]), int(f[10]), f[11], f[12]))
        return pages, rows

    def test_rows_match_the_v06_dump_in_order(self):
        pages, rows = self.rows()
        self.assertEqual({p: c for p, (c, _) in pages.items()},
                         {66: 30, 67: 33, 68: 9, 69: 7, 70: 10, 71: 7, 72: 4})
        for page, title in TITLES.items():
            self.assertEqual(pages[page][1], title)
        expected = []
        for line in EXPECTED.splitlines():
            v06, kind, action, arg, target, label = line.split('|', 5)
            expected.append((int(v06), int(kind), int(action), int(arg), int(target), label))
        # The module registers pages in this port's id order (66..72), not v0.6 page order.
        expected.sort(key=lambda row: PORTED[row[0]])
        self.assertEqual(len(expected), 100)
        self.assertEqual(len(rows), len(expected))
        for want, got in zip(expected, rows):
            v06, kind, action, arg, target, label = want
            ported = PORTED.get(target)
            page, _, ctype, cpage, caction, carg, has_value, cmin, cmax, step, clabel, text = got
            self.assertEqual(page, PORTED[v06], label)
            self.assertEqual(clabel, label)
            self.assertEqual(caction, action, label)
            self.assertEqual(carg, arg, label)
            if kind == 1 and ported:
                self.assertEqual((ctype, cpage), (1, ported), label)
            elif kind == 1 and target == 17:
                # v0.6 p17 (Model Changer-lijst) staat niet in de dump maar wordt sinds 13-2026
                # door bodyguard_model_picker.c geleverd uit kModelCats/kModels.
                self.assertEqual((ctype, cpage), (1, 220), label)
            elif kind == 1:
                self.assertEqual(ctype, 5, f'{label}: v0.6 p{target} is not in the dump and must not navigate')
                self.assertEqual(text, f'v0.6 p{target} not ported', label)
            else:
                self.assertEqual(ctype, kind, label)
            if kind in (2, 3, 4):
                self.assertEqual(has_value, 1, f'{label}: no state pointer')
            if kind == 3:
                self.assertLess(cmin, cmax, label)
                self.assertGreater(step, 0, label)

    def test_action_rows_are_marked_with_the_effect_they_need(self):
        table = (SRC / 'tables' / 'menu_bodyguard.c').read_text()
        actions = [line for line in table.splitlines() if line.lstrip().startswith('{.type = 0, .action')
                   or (line.lstrip().startswith('{.type = 4, .action'))]
        self.assertEqual(len(actions), 33)
        import re

        implemented = {
            ('BODYGUARD_ACTION_PEDS', 'BODYGUARD_PEDS_SPAWN'): ('bodyguard_effects.c', 1),
            ('BODYGUARD_ACTION_PEDS', 'BODYGUARD_PEDS_GIVE_WEAPON'): ('bodyguard_effects.c', 1),
            ('BODYGUARD_ACTION_PEDS', 'BODYGUARD_PEDS_DELETE'): ('bodyguard_effects.c', 1),
            ('BODYGUARD_ACTION_PEDS', 'BODYGUARD_PEDS_KILL'): ('bodyguard_effects.c', 1),
            ('BODYGUARD_ACTION_PEDS', 'BODYGUARD_PEDS_TYPE_MODEL'): ('bodyguard_extra.c', 1),
            ('BODYGUARD_ACTION_ANIM', 'BODYGUARD_ANIM_STOP'): ('bodyguard_extra.c', 2),
            ('BODYGUARD_ACTION_EXTRA', 'BODYGUARD_FACE_PLAY'): ('bodyguard_extra.c', 1),
            ('BODYGUARD_ACTION_EXTRA', 'BODYGUARD_FACE_STOP'): ('bodyguard_extra.c', 1),
            ('BODYGUARD_ACTION_EXTRA', 'BODYGUARD_FACE_SCENARIO'): ('bodyguard_extra.c', 1),
            ('BODYGUARD_ACTION_EXTRA', 'BODYGUARD_FACE_SCENARIO_STOP'): ('bodyguard_extra.c', 1),
            ('BODYGUARD_ACTION_EXTRA', 'BODYGUARD_FACE_OUCH'): ('bodyguard_extra.c', 1),
            ('BODYGUARD_ACTION_EXTRA', 'BODYGUARD_PED_ATTACK_DOGS'): ('bodyguard_effects.c', 1),
            ('BODYGUARD_ACTION_EXTRA', 'BODYGUARD_PED_DELETE_ATTACKERS'): ('bodyguard_effects.c', 1),
            ('BODYGUARD_ACTION_EXTRA', 'BODYGUARD_PED_DELETE_SPAWNED'): ('bodyguard_effects.c', 1),
            ('BODYGUARD_ACTION_PEDS', 'BODYGUARD_PEDS_REVIVE'): ('bodyguard_effects.c', 1),
            ('BODYGUARD_ACTION_EXTRA', 'BODYGUARD_PED_RETURN_BODY'): ('bodyguard_extra.c', 1),
        }
        lines = table.splitlines()
        seen = {}
        pending = 0
        for i, line in enumerate(lines):
            if line not in actions:
                continue
            pair = tuple(re.search(r'\.action = (\w+), \.arg = (\w+)', line).groups())
            comment = lines[i - 1].strip()
            if pair in implemented:
                module, _ = implemented[pair]
                self.assertTrue(comment.startswith(f'/* effect: {module};'), line)
                self.assertRegex(comment, r'(FUN_001[0-9a-f]+|(?:VMA|ELF) 0x[0-9a-f]+)')
                seen[pair] = seen.get(pair, 0) + 1
            else:
                self.assertTrue(comment.startswith('/* effect: needs '), line)
                pending += 1
        self.assertEqual(seen, {pair: spec[1] for pair, spec in implemented.items()})
        self.assertEqual(pending, 16)

    def test_toggles_sliders_and_lists_point_at_own_state(self):
        table = (SRC / 'tables' / 'menu_bodyguard.c').read_text()
        self.assertIn('.value = &g_bodyguard.invincible', table)
        self.assertIn('.value = &g_bodyguard.radius, .min = 5, .max = 100, .step = 5', table)
        self.assertIn('.value = &g_bodyguard.max_chase', table)
        source = (SRC / 'bodyguard_menu.c').read_text()
        self.assertIn('BodyguardState g_bodyguard = {', source)
        self.assertIn('.radius = 10,', source)
        self.assertIn('int bodyguard_menu_is_page(int page)', source)

    def test_wiring_into_menu_dispatch(self):
        items = (SRC / 'items.c').read_text()
        self.assertIn('if (page >= BODYGUARD_MENU_PAGE && page <= BODYGUARD_PLAYER_ACTIONS_PAGE)', items)
        self.assertIn('return bodyguard_menu_item(page, index, item, label);', items)
        pad = (SRC / 'pad.c').read_text()
        # action ids 53 and 58 are shared with the Weapon area, so run_action dispatches by page.
        self.assertIn('bodyguard_menu_action(item->action, item->arg);', pad)
        self.assertIn('if (g_page >= BODYGUARD_MENU_PAGE && g_page <= BODYGUARD_PLAYER_ACTIONS_PAGE)', pad)
        tick = (SRC / 'gfx_tick.c').read_text()
        self.assertIn('return bodyguard_menu_page_title(page);', tick)
        for page, title in TITLES.items():
            const = {66: 'BODYGUARD_MENU', 67: 'BODYGUARD_ANIMATIONS', 68: 'BODYGUARD_FACE',
                     69: 'BODYGUARD_CONVOY', 70: 'BODYGUARD_ATTACKERS', 71: 'BODYGUARD_OTHER_PEDS',
                     72: 'BODYGUARD_PLAYER_ACTIONS'}[page]
            self.assertIn(f'case {const}_PAGE:', tick)
        pages = (SRC / 'tables' / 'menu_pages.c').read_text()
        # the pages are served through the bodyguard hook, not through kPages tables
        self.assertIn('return bodyguard_menu_count(page);', (SRC / 'pad.c').read_text())
        self.assertIn('{1, BODYGUARD_MENU_PAGE, 0, 0, 0, "Bodyguard Menu"', pages)
        # the rows come from the module, so the tables are declared but not registered in kPages
        # (settings_collect walks kPages and these labels repeat).
        for table, count, page in (('kBodyguard', 30, 66), ('kBodyguardAnimations', 33, 67),
                                   ('kBodyguardFace', 9, 68), ('kBodyguardConvoy', 7, 69),
                                   ('kBodyguardAttackers', 10, 70), ('kBodyguardOtherPeds', 7, 71),
                                   ('kBodyguardPlayerActions', 4, 72)):
            self.assertIn(f'{table}[{count}]', (SRC / 'tables.h').read_text())

    def test_actions_queue_a_request_and_the_convoy_row_reports_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = self.build(tmp)
            run = subprocess.run([exe, 'actions'], capture_output=True, text=True, timeout=5)
        self.assertEqual(run.returncode, 0, run.stderr)
        lines = run.stdout.splitlines()
        self.assertEqual(lines[0], 'queue|50|6|1')
        self.assertEqual(lines[1], 'queue|50|6|1')  # action 99 is not a bodyguard action
        self.assertEqual(lines[2], 'queue|74|3|2')
        self.assertEqual(lines[3], 'convoy|5|Convoy|request 74/3 queued')
        self.assertEqual(lines[4], 'empty|0|0|0')


if __name__ == '__main__':
    unittest.main()
