#include "debug_menu.h"
#include <assert.h>
#include <string.h>

extern const MenuItem kDebug[], kPreview[], kNested[], kNotify[], kTextures[];
int32_t g_font[3], g_soundCount, g_pv[7], g_blipCount, g_imgDictCount, g_animCount;
const char* const kQuality[4] = {"Low", "Medium", "High", "Ultra"};
extern int fx_host_count, fx_host_ok, fx_host_fail;

static const MenuItem choices[] = {
    {.type = 0, .label = "Dock"}, {.type = 6, .label = "Needle heading"},
    {.type = 0, .label = "Long NEEDLE name"}, {.type = 5, .label = "Needle info"},
    {.type = 7, .label = "Second needle"}
};
static int demo_row(int page, int row, MenuItem* item, char* label)
{
    (void)label;
    assert(page == 4);
    if (row < 0 || row >= 5) return 0;
    *item = choices[row];
    return 1;
}
static int opens, polls, poll_result, allow_open = 1;
static int mock_open(const char* title, const char* initial)
{
    assert(!strcmp(title, "Search this page"));
    if (opens) assert(initial && !strcmp(initial, "needle"));
    else assert(!initial);
    ++opens;
    return allow_open;
}
static int mock_poll(char* out, unsigned cap)
{
    ++polls;
    assert(cap >= sizeof "needle");
    if (poll_result == 1) strcpy(out, "needle");
    return poll_result;
}
static const MenuItem* fetch(int page, int row)
{
    static MenuItem n;
    switch (page) {
    case 1: return &kDebug[row];
    case 4: return &kPreview[row];
    case 5: return &kNested[row];
    case 6: return &kTextures[row];
    case 21: return &kNotify[row];
    case OL_DEBUG_NAV_PAGE: assert(debug_menu_item(page, row, &n, 0)); return &n;
    default: assert(0); return 0;
    }
}
int main(void)
{
    static const struct { int page, row, type, action, arg; const char* label; } expected[] = {
#include "debug_expected.h"
    };
    for (unsigned i = 0; i < sizeof expected / sizeof *expected; ++i) {
        const MenuItem* r = fetch(expected[i].page, expected[i].row);
        assert(r->type == expected[i].type && r->action == expected[i].action && r->arg == expected[i].arg);
        assert(!strcmp(r->label, expected[i].label));
    }
    assert(fetch(1, 10)->page == OL_DEBUG_NAV_PAGE);
    assert(!strcmp(fetch(4, 12)->text, "v0.6") && !strcmp(fetch(5, 1)->text, "2"));
    assert(debug_menu_page(177) && !debug_menu_page(176) && !debug_menu_page(178));
    assert(debug_menu_count(177) == 3 && debug_menu_count(4) == 0);
    assert(!strcmp(debug_menu_title(177), "Navigation"));
    assert(!debug_menu_item(177, 3, 0, 0) && !debug_menu_item(177, -1, 0, 0));
    assert(!debug_menu_action(177, 18, 3) && !debug_effects_action(21, 18, 3));
    assert(*fetch(177, 0)->value == 1 && *fetch(177, 1)->value == 1 && *fetch(177, 2)->value == 0);
    assert(!debug_menu_hints(1, 1));
    *fetch(177, 2)->value = 1;
    assert(debug_menu_hints(1, 1) && !debug_menu_hints(0, 1));
    assert(strstr(debug_menu_hints(1, 1), "R3"));
    assert(strstr(debug_menu_hints(1, 1), "D-pad"));
    assert(strstr(debug_menu_hints(1, 0), "L3+Square"));
    assert(!strstr(debug_menu_hints(1, 0), "R3"));
    assert(!debug_search_post(512, 0, 21));
    *fetch(177, 1)->value = 0;
    assert(!strstr(debug_menu_hints(1, 1), "R3"));
    assert(!debug_search_post(4, 2, 5));
    *fetch(177, 1)->value = 1;
    debug_remember_row(4, 1, 0, 2);
    assert(debug_recalled_row(4, 1, 0, 5) == 2 && debug_recalled_row(4, 1, 0, 2) == -1);
    assert(debug_recalled_row(4, 1, 1, 5) == -1 && debug_recalled_row(4, 2, 0, 5) == -1);
    *fetch(177, 0)->value = 0;
    assert(debug_recalled_row(4, 1, 0, 5) == -1);
    assert(!debug_search_release(4, 1) && debug_search_release(0, 1));
    assert(!debug_search_release(4 | 0x10, 1) && !debug_search_release(0, 1));
    for (int i = 0; i < 13; ++i) assert(!debug_search_release(4, 1));
    assert(!debug_search_release(0, 1));
    assert(!debug_search_release(4, 0) && !debug_search_release(0, 1));
    assert(!debug_search_post(4, 0, 1) && debug_search_post(4, 0, 5));
    assert(!debug_search_post(4, 0, 5) && debug_search_busy());
    debug_search_tick(1, 0, 4, mock_open, mock_poll);
    assert(opens == 0 && polls == 0);
    debug_search_tick(1, 1, 4, mock_open, mock_poll);
    assert(opens == 1 && polls == 0);
    debug_search_tick(1, 1, 4, mock_open, mock_poll);
    assert(polls == 1 && debug_search_take(4, 5, demo_row) == -1);
    poll_result = 1;
    debug_search_tick(1, 1, 4, mock_open, mock_poll);
    assert(debug_search_take(4, 5, demo_row) == 2 && fx_host_ok == 1 && !debug_search_busy());
    assert(debug_search_next(4, 2, 5, "needle", demo_row) == 4);
    assert(debug_search_next(4, 4, 5, "NEEDLE", demo_row) == 2);
    assert(debug_search_next(4, 0, 5, "absent", demo_row) == -1);
    assert(debug_search_post(4, 0, 5));
    debug_search_tick(1, 1, 4, mock_open, mock_poll);
    debug_search_tick(1, 1, 4, mock_open, mock_poll);
    assert(debug_search_take(5, 5, demo_row) == -1 && !debug_search_busy());
    assert(debug_search_post(4, 0, 5));
    poll_result = -1;
    debug_search_tick(1, 1, 4, mock_open, mock_poll);
    debug_search_tick(1, 1, 4, mock_open, mock_poll);
    assert(!debug_search_busy() && fx_host_ok == 1 && fx_host_count == 0);
    assert(debug_search_post(4, 0, 5));
    allow_open = 0;
    debug_search_tick(1, 1, 4, mock_open, mock_poll);
    assert(!debug_search_busy() && fx_host_fail == 1);
    debug_menu_tick();
}
