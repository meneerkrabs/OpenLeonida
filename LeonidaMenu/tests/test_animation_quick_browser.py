"""Exercise the compiled, registered read-only Quick animation pages."""
import hashlib
import subprocess
import tempfile
import unittest
from pathlib import Path


SRC = Path(__file__).resolve().parents[1] / 'src'
PROBE = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tables.h"

int main(void)
{
    const MenuItem *link = NULL;
    for (size_t i = 0; i < kPages[0].count; i++) {
        const MenuItem *row = &kPages[0].items[i];
        if (!strcmp(row->label, "Animations Menu")) {
            assert(!link);
            link = row;
        }
    }
    assert(link && link->type == 1 && !link->action && !link->arg);
    assert(link->page < sizeof(kPages) / sizeof(kPages[0]));
    const MenuPage *browser = &kPages[link->page];
    assert(browser->items && browser->count == 6);
    assert(browser->items[0].type == 6);
    assert(!strcmp(browser->items[0].label, "Quick presets (view only)"));
    for (size_t i = 1; i < browser->count; i++) {
        const MenuItem *group = &browser->items[i];
        assert(group->type == 1 && !group->action && !group->arg);
        assert(group->page < sizeof(kPages) / sizeof(kPages[0]));
        printf("[%s]\n", group->label);
        const MenuPage *clips = &kPages[group->page];
        assert(clips->items && clips->count);
        for (size_t j = 0; j < clips->count; j++) {
            const MenuItem *clip = &clips->items[j];
            // Focusable, but not a link, an action or an editable setting.
            assert(clip->type == 7 && !clip->page && !clip->action && !clip->arg);
            assert(!clip->value && !clip->names && !clip->text);
            puts(clip->label);
        }
    }
}
'''


class AnimationQuickBrowser(unittest.TestCase):
    def test_root_reaches_five_read_only_groups_in_reference_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            probe = Path(tmp) / 'probe.c'
            exe = Path(tmp) / 'quick-browser'
            probe.write_text(PROBE)
            sources = ('globals.c', 'tables/menu_pages.c', 'tables/menu_settings.c', 'tables/menu_tp_move.c', 'tables/menu_fun.c', 'fun_menu.c', 'tables/menu_spooner.c', 'spooner_menu.c', 'tables/menu_consumables.c', 'consumables_menu.c', 'tables/menu_weapon.c', 'weapon_menu.c', 'tables/menu_bodyguard.c', 'bodyguard_menu.c', 'tables/menu_self.c', 'self_menu.c', 'tables/menu_world_rest.c', 'world_rest_menu.c', 'world_rest_effects.c', 'tables/menu_patches.c', 'patches_menu.c', 'patches_effects.c', 'mission_replay.c', 'tables/mission_replay_data.c', 'tables/menu_teleport_rest.c', 'teleport_rest_menu.c', 'teleport_rest_effects.c', 'spooner_more.c', 'tables/decoded.c')
            subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-D__attribute__(x)=',
                            '-I', str(SRC), str(probe), *(str(SRC / f) for f in sources), str(SRC.parent / 'tests' / 'fx_host_stub.c'), str(SRC.parent / 'tests' / 'fx_write_stub.c'), '-o', str(exe)],
                           check=True, timeout=20)
            run = subprocess.run([exe], capture_output=True, text=True, timeout=5)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.stdout.splitlines()[0], '[Dances]')
        self.assertEqual(run.stdout.splitlines()[1], 'Techno (male)')
        self.assertEqual([s for s in run.stdout.splitlines() if s.startswith('[')],
                         ['[Dances]', '[Strip club]', '[Sexy]', '[Gestures]', '[Fun]'])
        self.assertEqual(run.stdout.splitlines()[-1], 'Selfie (kneel)')
        self.assertEqual(len(run.stdout.splitlines()), 72)
        # Snapshot of the five p63 Quick links and 67 grouped p70 labels,
        # decoded independently from the local reference by animations_audit.py's layout.
        self.assertEqual(hashlib.sha256(run.stdout.encode('utf-8')).hexdigest(),
                         'fb2938115704c5bc8e3b84129e68fa182ea6ab121c90a2856ca6472a8028091c')
