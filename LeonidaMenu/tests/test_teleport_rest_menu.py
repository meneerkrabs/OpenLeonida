"""Teleport p11/p88/p89: compare actual C rows to the supplied v0.6 JSON."""
import json
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


def table(file, name):
    # Isolate real initializers without linking unrelated menu UI/game globals.
    source = (SRC / 'tables' / file).read_text()
    return re.search(r'^const [^\n]*\b' + name + r'\[.*?^};', source, re.M | re.S)[0]


PROBE = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tables.h"
#include "globals.h"
#include "fx.h"
#include "teleport_rest_menu.h"

int32_t g_tpAutoWp, g_tpSeat, g_tpNearestMin, g_tpFwdDist, g_tpUpAlt;
extern int fx_host_count, fx_host_ok, fx_host_fail;
void fx_host_reset(void);
typedef struct { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern uintptr_t fx_host_rule_handler[16];
extern uint64_t fx_host_rule_result[16][4];
extern int fx_host_rules;

static void row(int page, MenuItem m)
{
    printf("%d|%d|%d|%d|%d|%s\n", page, m.type, m.action, m.arg, m.page, m.label);
}

static uint64_t model(unsigned i)
{
    return kVeh[i].u_00 | ((uint64_t)kVeh[i].u_04 << 32);
}

int main(int argc, char **argv)
{
    (void)argv;
    assert(teleport_rest_menu_page(TELEPORT_REST_VEHICLES_PAGE));
    assert(!teleport_rest_menu_page(TELEPORT_REST_VEHICLES_PAGE + 1));
    assert(!strcmp(teleport_rest_menu_title(TELEPORT_REST_VEHICLES_PAGE), "Teleport to vehicles"));
    assert(!teleport_rest_menu_title(-1));
    int n = teleport_rest_menu_count(TELEPORT_REST_VEHICLES_PAGE);
    MenuItem m;
    assert(!teleport_rest_menu_item(0, 0, &m, 0));
    assert(!teleport_rest_menu_item(TELEPORT_REST_VEHICLES_PAGE, -1, &m, 0));
    assert(!teleport_rest_menu_item(TELEPORT_REST_VEHICLES_PAGE, n, &m, 0));
    if (argc == 1) {
        for (unsigned i = 0; i < sizeof kTeleport / sizeof *kTeleport; ++i) row(11, kTeleport[i]);
        for (int i = 0; i < n; ++i) {
            assert(teleport_rest_menu_item(TELEPORT_REST_VEHICLES_PAGE, i, &m, 0));
            row(88, m);
            if (i == 0 || i == 3) assert(m.value == &g_tpSeat && m.names == kSeats);
            if (i == 2) assert(m.value == &g_tpNearestMin);
        }
        for (unsigned i = 0; i < sizeof kTpMove / sizeof *kTpMove; ++i) row(89, kTpMove[i]);
        return 0;
    }

    const char *names[] = {"All", "Cars", "Bikes", "Aircraft", "Boats"};
    assert(teleport_rest_menu_item(TELEPORT_REST_VEHICLES_PAGE, 1, &m, 0));
    assert(m.min == 0 && m.max == 4 && m.step == 0 && m.value == &g_tpNearestType && *m.value == 0);
    const uint64_t candidates[] = {UINT64_MAX, model(158), model(159), model(218), model(186)};
    for (int i = 0; i < 5; ++i) {
        assert(!strcmp(m.names[i], names[i]));
        *m.value = i;
        int chosen = -1;
        for (int candidate = 0; candidate < 5; ++candidate) {
            if (teleport_rest_nearest_matches(*m.value, candidates[candidate])) { chosen = candidate; break; }
        }
        assert(chosen == i);
    }
    assert(teleport_rest_nearest_matches(1, model(158)));
    assert(teleport_rest_nearest_matches(2, model(185)));
    assert(!teleport_rest_nearest_matches(2, model(186)));
    assert(!teleport_rest_nearest_matches(1, 0));
    assert(!teleport_rest_nearest_matches(5, model(0)));
    assert(!teleport_rest_nearest_matches(-1, model(0)));

    fx_host_reset();
    assert(!teleport_rest_menu_action(TELEPORT_REST_VEHICLES_PAGE, 9, 0));
    assert(!teleport_rest_menu_action(45, 55, 7));
    assert(!teleport_rest_menu_action(45, 55, 6));
    assert(!teleport_rest_menu_action(TELEPORT_REST_VEHICLES_PAGE, 55, 8));
    assert(!teleport_rest_menu_action(11, 55, 6));
    teleport_rest_menu_tick();
    assert(!fx_host_count && !fx_host_ok && !fx_host_fail);
    /* 55/6 zonder voertuig: alleen een fouttoon.
     * 55/8 (Reveal map) is sinds spooner_more.c een echte actie: hij accepteert de rij en zet de
     * onthulling aan. De cellen zelf gaan naar native 0x6d15a90, per tick 0x30 stuks. */
    assert(teleport_rest_menu_action(TELEPORT_REST_VEHICLES_PAGE, 55, 6));
    assert(teleport_rest_menu_action(45, 55, 8));
    assert(!fx_host_count && !fx_host_ok && !fx_host_fail);
    teleport_rest_menu_tick();
    assert(fx_host_fail == 1);
    assert(!teleport_rest_effects_action(TELEPORT_REST_VEHICLES_PAGE, 55, 6));
    assert(teleport_rest_effects_action(45, 55, 8));
    fx_host_reset();
    fx_host_rule_handler[0] = 0x6eeeb50;
    fx_host_rule_result[0][0] = 55; fx_host_rule_result[0][1] = 66;
    fx_host_rule_handler[1] = 0x6f64340;
    fx_host_rule_result[1][0] = fx_xy(3,-4); fx_host_rule_result[1][1] = fx_float(-2);
    fx_host_rules = 2;
    assert(teleport_rest_menu_item(159, 5, &m, 0) && m.action == 55 && m.arg == 6);
    assert(teleport_rest_menu_action(159, m.action, m.arg));
    assert(teleport_rest_menu_action(159, m.action, m.arg)); /* coalesce */
    assert(fx_host_count == 0);
    teleport_rest_menu_tick();
    assert(fx_host_calls[0].handler == 0x6eeeb50 && fx_host_calls[0].slots == 3 && !fx_host_calls[0].args[2]);
    assert(fx_host_calls[1].handler == 0x6f64340 && fx_host_calls[1].slots == 3 && !fx_host_calls[1].args[2]);
    FxHostCall c = fx_host_calls[2];
    assert(c.handler == 0x6f61490 && c.slots == 4 && c.args[0] == 55 && c.args[1] == 66);
    assert(c.args[2] == fx_xy(3,-4) && c.args[3] == fx_float(15) && fx_host_ok == 1);
    fx_host_reset();
    teleport_rest_menu_tick();
    for (int i=0; i<fx_host_count; ++i) assert(fx_host_calls[i].handler != 0x6f61490);
    return 0;
}
'''


class TeleportRest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        folder = Path(tmp.name)
        sources = folder / 'probe.c'
        sources.write_text(PROBE)
        tables = folder / 'tables.c'
        tables.write_text('#include "tables.h"\n#include "globals.h"\n#include "teleport_rest_menu.h"\n' + '\n'.join([
            table('menu_pages.c', 'kSeats'), table('menu_pages.c', 'kTeleport'), table('decoded.c', 'kVeh'),
        ]) + '\n')
        cls.exe = folder / 'probe'
        subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=', '-I', str(SRC),
                        str(sources), str(tables), str(SRC / 'teleport_rest_menu.c'),
                        str(SRC / 'teleport_rest_effects.c'), str(SRC / 'spooner_more.c'), str(SRC / 'tables/menu_teleport_rest.c'),
                        str(SRC / 'tables/menu_tp_move.c'), str(HERE / 'fx_host_stub.c'), str(HERE / 'fx_write_stub.c'), '-o', str(cls.exe)],
                       check=True, timeout=30)

    def test_rows_match_json_in_order(self):
        src = json.loads((HERE / 'teleport_rest_rows.json').read_text())
        self.assertEqual(len(src), 27)
        targets = {'Saved locations': 47, 'Map locations (clubs, stores ...)': 49,
                   'Strip clubs': 13, 'Nightclubs': 13, 'Places': 12, 'Teleport to vehicles': 159,
                   'Movement & height': 45, 'Secrets': 14, 'Personal vehicles': 16}
        # The reference's new decorative heading is out of scope (status 'kop', not a missing row).
        self.assertEqual([(r['page'], r['status']) for r in src if r['label'] == 'Locations'], [(11, 'kop')])
        want = [(r['page'], r['type'], r['action'], r['arg'], targets.get(r['label'], 0), r['label'])
                for r in src if r['label'] != 'Locations']
        # Open-only dynamic vehicle list remains reachable without breaking reference ordering.
        want.insert(14, (11, 1, 0, 0, 48, 'Nearby vehicles'))
        out = subprocess.check_output([self.exe], text=True, timeout=5)
        got = [tuple(map(int, f[:5])) + (f[5],) for f in (line.split('|', 5) for line in out.splitlines())]
        self.assertEqual(got, want)

    def test_filter_and_unresolved_requests(self):
        subprocess.run([self.exe, 'effects'], check=True, timeout=5)

    def test_wiring(self):
        anchors = {
            'pad.c': ('return teleport_rest_menu_count(page);', 'teleport_rest_menu_action(g_page, item->action, item->arg)',
                      'case 13: g_placeCat = arg;', 'case 202:', 'case 207:'),
            'items.c': ('return teleport_rest_menu_item(page, index, item, label);',),
            'gfx_tick.c': ('return teleport_rest_menu_title(page);',),
            'teleport.c': ('teleport_rest_menu_tick();', 'teleport_rest_nearest_matches(type, model)'),
        }
        for file, snippets in anchors.items():
            source = (SRC / file).read_text()
            for snippet in snippets:
                self.assertIn(snippet, source, file)
        teleport = (SRC / 'teleport.c').read_text()
        nearest = teleport.split('case 9: {', 1)[1].split('case 10:', 1)[0]
        self.assertIn('if (!teleport_rest_nearest_matches(type, model)) continue;', nearest)
        self.assertLess(nearest.index('teleport_rest_nearest_matches'), nearest.index('best_distance = distance;'))


if __name__ == '__main__':
    unittest.main()
