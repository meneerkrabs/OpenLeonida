import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


SRC = Path(__file__).resolve().parents[1] / "src"

# gfx_tick.c reads its transform and row geometry from the Settings > Layout module; the two harnesses below
# that include gfx_tick.c link its two sources too.
HOTKEYS = ("-D__attribute__(x)=", str(SRC / "settings_hotkeys_menu.c"), str(SRC / "tables/menu_settings_hotkeys.c"))


class LayoutAnchorTest(unittest.TestCase):
    def check_geometry(self, body, preamble="", flags=()):
        source = '''
#include "layout_anchor.h"
#include <assert.h>

static void near(double actual, double expected)
{
    assert(actual - expected < 1e-9 && expected - actual < 1e-9);
}
''' + preamble + '''

int main(void)
{
''' + body + '\n    return 0;\n}\n'
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "layout_anchor"
            build = subprocess.run(
                ["cc", "-std=c17", "-ffreestanding", "-Wall", "-Wextra",
                 "-Werror", "-I", str(SRC), "-x", "c", "-", *flags, "-o", str(exe)],
                input=source, text=True, capture_output=True, timeout=15,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], text=True, capture_output=True, timeout=5)
            self.assertEqual(run.returncode, 0, run.stderr)

    def test_right_keeps_stage_edge_at_scale_plus_offsets(self):
        self.check_geometry('''
    OlLayoutTransform t = ol_layout_anchor(0, 100, 0, 0);
    near(t.x, 0);
    near(t.y, 0);
    t = ol_layout_anchor(0, 50, -120, 120);
    near(t.x + t.scale_x * 3609, 3489);
    near(t.scale_x * 805, 403);
    near(t.y + t.scale_y * 367, 487);
    near(t.scale_y, 0.5);
''')

    def test_centre_truncates_half_stage_pixel_before_offsets(self):
        self.check_geometry('''
    OlLayoutTransform t = ol_layout_anchor(1, 100, -20, -10);
    near(t.x + t.scale_x * 2804, 1497);
    near(t.x + t.scale_x * 3609, 2302);
    near(t.y + t.scale_y * 367, 357);
    t = ol_layout_anchor(1, 150, 0, 0);
    near(t.x + t.scale_x * 2804, 1316);
    near(t.x + t.scale_x * 3609, 2524);
''')

    def test_left_keeps_stage_edge_at_scale_plus_offsets(self):
        self.check_geometry('''
    OlLayoutTransform t = ol_layout_anchor(2, 150, 100, -90);
    near(t.x + t.scale_x * 2804, 331);
    near(t.x + t.scale_x * 3609, 1539);
    near(t.y + t.scale_y * 367, 277);
    t = ol_layout_anchor(2, 50, 0, 0);
    near(t.x + t.scale_x * 2804, 231);
''')

    def test_dynamic_page_titles_use_their_menu_labels(self):
        strip = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
        self.check_geometry('''
    assert(!strcmp(tick_title(45), "Movement & height"));
    assert(!strcmp(tick_title(46), "Settings Menu"));
    assert(!strcmp(tick_title(47), "Saved locations"));
    assert(!strcmp(tick_title(48), "Nearby vehicles"));
    assert(!strcmp(tick_title(49), "Map locations"));
    assert(!strcmp(tick_title(171), "Layout"));
    assert(!strcmp(tick_title(172), "Hotkeys"));
    assert(!strcmp(tick_title(OL_SPOONER_DATABASE), "Manage Entity Database"));
    assert(!strcmp(tick_title(OBJECTBROWSER_CATEGORIES), "All objects"));
    assert(!strcmp(tick_title(999), "Main Menu"));
''', preamble='''
#include "runtime.h"
#include <string.h>
#include "gfx_tick.c"
int spooner_browser_page(int page) { return page == OL_SPOONER_DATABASE; }
const char* spooner_browser_title(int page) { (void)page; return "Manage Entity Database"; }
int objectbrowser_page(int page) { return page == OBJECTBROWSER_CATEGORIES; }
const char* objectbrowser_title(int page) { (void)page; return "All objects"; }
int32_t g_menuScale, g_maxVisible, g_showScrollbar, g_menuAnchor, g_menuOffX, g_menuOffY;
int camera_menu_page(int32_t page) { return page >= 98 && page <= 101; }
int playermodel_menu_page(int32_t page) { return page >= 136 && page <= 140; }
const char* playermodel_menu_title(int32_t page) { (void)page; return "Player Model"; }
const char* camera_menu_title(int32_t page) { (void)page; return "View & Camera"; }
int debug_menu_page(int32_t page) { return page == OL_DEBUG_NAV_PAGE; }
const char* debug_menu_title(int32_t page) { (void)page; return "Navigation"; }
int world_rest_menu_page(int32_t page) { return page >= 149 && page <= 153; }
const char* world_rest_menu_title(int32_t page) { (void)page; return "World"; }
int esp_menu_page(int32_t page) { return page >= 165 && page <= 170; }
const char* esp_menu_title(int32_t page) { (void)page; return "ESP"; }
int vehsub_menu_page(int32_t page) { (void)page; return 0; }
const char* vehsub_menu_title(int32_t page) { (void)page; return "Vehicle"; }
int vehx_menu_page(int32_t page) { (void)page; return 0; }
const char* vehx_menu_title(int32_t page) { (void)page; return "Vehicle Menu"; }
int wanted_menu_page(int32_t page) { (void)page; return 0; }
const char* wanted_menu_title(int32_t page) { (void)page; return "Wanted"; }
int stats_menu_page(int32_t page) { (void)page; return 0; }
const char* stats_menu_title(int32_t page) { (void)page; return "Stats"; }
int viceonline_menu_page(int32_t page) { (void)page; return 0; }
const char* viceonline_menu_title(int32_t page) { (void)page; return "ViceOnline"; }
int ipl_menu_page(int32_t page) { (void)page; return 0; }
const char* ipl_menu_title(int32_t page) { (void)page; return "IPL Menu"; }
int particles_menu_page(int32_t page) { (void)page; return 0; }
const char* particles_menu_title(int32_t page) { (void)page; return "Particles Menu"; }
int gamemods_menu_page(int32_t page) { (void)page; return 0; }
const char* gamemods_menu_title(int32_t page) { (void)page; return "TV Menu"; }
int xml_slots_menu_page(int32_t page) { (void)page; return 0; }
const char* xml_slots_menu_title(int32_t page) { (void)page; return "XML"; }
int patches_menu_page(int32_t page) { return page >= 104 && page <= 107; }
const char* patches_menu_title(int32_t page) { (void)page; return "Patches"; }
int teleport_rest_menu_page(int32_t page) { return page == 159; }
const char* teleport_rest_menu_title(int32_t page) { (void)page; return "Teleport to vehicles"; }
int g_page_holder_unused;
int32_t g_xmlGarageSlot, g_xmlOutfitSlot;
const char* xml_slots_slot_status(int32_t page, int32_t slot) { (void)page; (void)slot; return 0; }
''', flags=("-ffunction-sections", strip, "-O2", "-Wno-unused-function", *HOTKEYS))

    def test_root_transform_cache_tracks_anchor_only_changes(self):
        # Compile the real root tick, replacing only its Scaleform boundary.
        strip = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
        self.check_geometry('''
    UiValue scratch;
    layout_root_tick(&scratch, 0);
    assert(writes == 4);
    layout_root_tick(&scratch, 0);
    assert(writes == 4);
    g_menuAnchor = OL_LAYOUT_ANCHOR_CENTRE;
    layout_root_tick(&scratch, 0);
    assert(writes == 8);
    near(x + sx * 2804, 1718);
    /* The game can reset the MovieClip without changing our settings. */
    x = y = 0;
    sx = sy = 1;
    layout_root_tick(&scratch, 0);
    near(x + sx * 2804, 1718);
    assert(writes == 12);
    g_menuAnchor = OL_LAYOUT_ANCHOR_LEFT;
    layout_root_tick(&scratch, 0);
    assert(writes == 16);
    near(x + sx * 2804, 231);
    g_menuAnchor = OL_LAYOUT_ANCHOR_RIGHT;
    layout_root_tick(&scratch, 0);
    assert(writes == 20);
    near(x + sx * 3609, 3609);
    near(sx * 805, 403);
    near(y + sy * 367, 367);
''', preamble='''
#include "globals.h"
#include "layout.h"
#include "runtime.h"
#include <string.h>

int32_t g_menuScale = 50, g_menuOffX, g_menuOffY;
int32_t g_menuAnchor, g_maxVisible, g_showScrollbar;
static unsigned writes;
static double x, y, sx, sy;

static bool set_member(void* movie, uintptr_t object, const char* name, UiValue* v, int a, int b)
{
    (void)movie; (void)a; (void)b;
    assert(object == 1 && v->type == 5);
    double n;
    memcpy(&n, &v->value, sizeof n);
    if (!strcmp(name, "x")) x = n;
    else if (!strcmp(name, "y")) y = n;
    else if (!strcmp(name, "scaleX")) sx = n;
    else if (!strcmp(name, "scaleY")) sy = n;
    else assert(0);
    ++writes;
    return true;
}

static bool read_member(void* movie, uintptr_t object, const char* name, UiValue* v, int a, int b)
{
    (void)movie; (void)a; (void)b;
    assert(object == 1);
    double n;
    if (!strcmp(name, "x")) n = x;
    else if (!strcmp(name, "y")) n = y;
    else if (!strcmp(name, "scaleX")) n = sx;
    else if (!strcmp(name, "scaleY")) n = sy;
    else return false;
    v->type = 5;
    memcpy(&v->value, &n, sizeof n);
    return true;
}

#undef GAME_UI_GET_MEMBER
#define GAME_UI_GET_MEMBER read_member
#undef GAME_UI_SET_MEMBER
#define GAME_UI_SET_MEMBER set_member
#undef UI_ROOT
#define UI_ROOT ((uintptr_t)1)
#include "gfx_tick.c"
''', flags=("-ffunction-sections", strip, *HOTKEYS))
