#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
#include "settings.h"
#include "settings_hotkeys_menu.h"
#include "teleport_rest_menu.h"
#include "tables.h"

int32_t g_menuScale = 100, g_maxVisible = 18, g_showScrollbar = 1;
int32_t g_menuAnchor, g_menuOffX, g_menuOffY, g_tpReq, g_valRev, g_rev;
int32_t g_open, g_page, g_sel;
void go(int32_t page, int32_t sel) { (void)page; (void)sel; }
int32_t g_selfFirstPerson, g_selfNoClip, g_selfGod, g_settingsLoadOnStart;
char g_settings_status[64];
const MenuPage kPages[84] = {{0}};
/* settings.c appends p159 (teleport_rest) to the runtime set; that table is covered by test_settings.py. */
const TeleportRestPage kTeleportRestPages[1] = {{0, 0, 0, 0}};
bool ol_menu_ready(void) { return false; }

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_rules;
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
void fx_host_reset(void);

static void rows(void)
{
    for (int p = 171; p <= 172; ++p) {
        assert(settings_hotkeys_menu_page(p) && settings_hotkeys_menu_title(p));
        int n = settings_hotkeys_menu_count(p);
        assert(n > 0);
        MenuItem row;
        for (int i = 0; i < n; ++i) {
            assert(settings_hotkeys_menu_item(p, i, &row, NULL));
            printf("%d|%u|%u|%d|%s\n", p, row.type, row.action, row.arg, row.label);
        }
        assert(!settings_hotkeys_menu_item(p, -1, &row, NULL));
        assert(!settings_hotkeys_menu_item(p, n, &row, NULL));
    }
    assert(!settings_hotkeys_menu_page(170) && !settings_hotkeys_menu_page(173));
}

static void layout(void)
{
    const MenuItem legacy[] = {
        {.type = 3, .label = "Menu scale (%)", .value = &g_menuScale, .min = 50, .max = 150},
        {.type = 3, .label = "Max visible options", .value = &g_maxVisible, .min = 6, .max = 18},
    };
    const MenuPage pages[] = {{legacy, 2}};
    const MenuItem* list[24];
    unsigned n = settings_hotkeys_collect(pages, 1, list, 24);
    assert(n == 21 && settings_hotkeys_collect(pages, 1, NULL, 0) == n);
    assert(list[0]->min == 80 && list[1]->max == 19);
    assert(!strcmp(list[0]->label, "Menu scale (%)"));
    char json[2048];
    unsigned len = settings_build_json(list, n, json, sizeof json);
    assert(len && strstr(json, "\"Hotkeys (R3 + button)\":1"));
    const char update[] = "{\"Menu scale (%)\":70,\"No clip\":99,\"Max visible options\":25,\"Footer\":1}";
    assert(settings_apply_json(list, n, update, sizeof update - 1) == 4);
    assert(g_menuScale == 80 && g_olHotkeyNoClip == 10 && g_maxVisible == 19 && g_olFooter == 1);
    assert(settings_hotkeys_visible() == 18);
    assert(settings_apply_json(list, n, json, len) == (int)n);
    assert(g_menuScale == 100 && g_maxVisible == 18 && g_olHotkeyNoClip == 2 && g_olFooter == 0);
    assert(!settings_hotkeys_menu_action(172, 48, 0) && !settings_hotkeys_menu_action(171, 48, 1));
    assert(settings_hotkeys_menu_action(171, 48, 0));
    assert(g_menuScale == 115 && g_olMenuWidth == 700 && g_olHeaderHeight == 150 && g_olRowHeight == 56);
    assert(g_olCornerRadius == 16 && g_olHeaderImages && g_olLinkText && g_olFooter && g_showScrollbar);
    assert(g_olVersionText && g_olRowIcons && g_olBlur && g_olAnimations);
    assert(settings_hotkeys_strip_y() == 517 && settings_hotkeys_row_y(2) == 693);
    OlMenuGeometry g = settings_hotkeys_geometry(24);
    assert(g.body_height == 1008 && g.footer_y == 1589 && g.footer_center_y == 1626.5);
    OlLayoutTransform t = settings_hotkeys_transform();
    assert(t.scale_x == 1.0 && t.x == 0.0 && t.scale_y == 1.15);
    g_menuAnchor = 2;
    g_olMenuWidth = 1000;
    g_menuOffX = 120;
    g_menuOffY = -40;
    t = settings_hotkeys_transform();
    assert(t.x + 2804 * t.scale_x == 351 && t.y + 367 * t.scale_y == 327);
    const int min[] = {80,560,6,100,44,0,0,-1600,-260};
    const int max[] = {150,1000,19,220,80,40,2,1600,1200};
    const int step[] = {5,20,1,10,2,2,0,20,10};
    for (int i = 0; i < 9; ++i) {
        MenuItem row;
        assert(settings_hotkeys_menu_item(171, i, &row, NULL));
        assert(row.min == min[i] && row.max == max[i] && row.step == step[i]);
        assert(row.flags == (i == 0 ? 2 : 0));
    }
}

static void input(void)
{
    const unsigned r3 = 4, triangle = 4096, left = 128, down = 64, square = 32768, up = 16;
    assert(!settings_hotkeys_pad(r3 | triangle, false)); /* master starts Off */
    settings_hotkeys_menu_tick();
    assert(!g_selfFirstPerson);
    g_olHotkeysOff = 0;
    assert(settings_hotkeys_pad(r3 | triangle, false) == triangle); /* held from disabled */
    settings_hotkeys_menu_tick();
    assert(!g_selfFirstPerson);
    settings_hotkeys_pad(0, false);
    assert(!settings_hotkeys_pad(r3 | triangle, true)); /* menu open / toggle / OSK */
    settings_hotkeys_pad(r3 | triangle, false);
    settings_hotkeys_menu_tick();
    assert(!g_selfFirstPerson);
    settings_hotkeys_pad(triangle, false); /* button first */
    assert(settings_hotkeys_pad(r3 | triangle | left | down | square, false) == (triangle | left | down | square));
    assert(!g_selfFirstPerson && !g_tpReq); /* pad schedules only */
    settings_hotkeys_menu_tick();
    assert(g_selfFirstPerson && g_selfNoClip && g_selfGod && g_tpReq == 11);
    settings_hotkeys_pad(r3 | triangle | left | down | square, false);
    settings_hotkeys_menu_tick();
    assert(g_selfFirstPerson && g_selfNoClip && g_selfGod);
    settings_hotkeys_pad(r3, false); /* R3 first */
    g_tpReq = 106;
    settings_hotkeys_pad(r3 | triangle | left | down | square, false);
    settings_hotkeys_menu_tick();
    assert(!g_selfFirstPerson && !g_selfNoClip && !g_selfGod && g_tpReq == 106);
    g_olHotkeyFirstPerson = 10;
    settings_hotkeys_pad(r3, false);
    assert(!settings_hotkeys_pad(r3 | triangle, false));
    settings_hotkeys_menu_tick();
    assert(!g_selfFirstPerson);
    const unsigned masks[] = {16,64,128,32,32768,4096,8192,16384,1024,2048};
    for (unsigned i = 0; i < 10; ++i) {
        MenuItem row;
        static const char* const names[] = {"Up","Down","Left","Right","Square","Triangle","Circle","Cross","L1","R1"};
        assert(settings_hotkeys_menu_item(172, 1, &row, NULL));
        assert(row.max == 10 && !strcmp(row.names[10], "Off"));
        assert(!strncmp(row.names[i], "R3 + ", 5) && !strcmp(row.names[i] + 5, names[i]));
        g_olHotkeyFirstPerson = (int)i;
        g_selfFirstPerson = 0;
        settings_hotkeys_pad(0, false);
        assert(settings_hotkeys_pad(r3 | masks[i], false) == masks[i]);
        settings_hotkeys_menu_tick();
        assert(g_selfFirstPerson);
    }
    fx_host_reset();
    settings_hotkeys_pad(0, false);
    settings_hotkeys_pad(r3 | up, false);
    settings_hotkeys_menu_tick();
    assert(fx_host_count == 1 && fx_host_calls[0].handler == 0x6eeeb50);
    fx_host_reset();
    fx_host_rules = 3;
    fx_host_rule_handler[0] = 0x6eeeb50;
    fx_host_rule_result[0][0] = 0x333;
    fx_host_rule_result[0][1] = 0x444;
    fx_host_rule_handler[1] = 0x6f67370;
    fx_host_rule_result[1][0] = fx_xy(0, 0.6f);
    fx_host_rule_result[1][1] = fx_float(0.8f);
    fx_host_rule_handler[2] = 0x6f64340;
    fx_host_rule_result[2][0] = fx_xy(3, 5);
    fx_host_rule_result[2][1] = fx_float(7);
    settings_hotkeys_pad(0, false);
    settings_hotkeys_pad(r3 | up, false);
    settings_hotkeys_menu_tick();
    assert(fx_host_count == 4);
    assert(fx_host_calls[0].slots == 3 && fx_host_calls[0].args[2] == 0);
    assert(fx_host_calls[1].handler == 0x6f67370 && fx_host_calls[1].slots == 2);
    assert(fx_host_calls[2].handler == 0x6f64340 && fx_host_calls[2].slots == 3 && fx_host_calls[2].args[2] == 0);
    assert(fx_host_calls[3].handler == 0x6f61490 && fx_host_calls[3].slots == 4);
    for (int i = 1; i < 4; ++i)
        assert(fx_host_calls[i].args[0] == 0x333 && fx_host_calls[i].args[1] == 0x444);
    assert(fx_host_calls[3].args[2] == fx_xy(3, 14) && fx_host_calls[3].args[3] == fx_float(19));
    settings_hotkeys_menu_tick();
    assert(fx_host_count == 4); /* one-shot */
}

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    if (!strcmp(argv[1], "rows")) rows();
    else if (!strcmp(argv[1], "layout")) layout();
    else if (!strcmp(argv[1], "pad")) input();
    else return 2;
    return 0;
}
