#include "world_rest_menu.h"
#include "fx.h"
#include "tables.h"
#include "globals.h"
#include <assert.h>
#include <string.h>

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_fail;
void fx_host_reset(void);

static MenuItem row_at(int page, int row)
{
    MenuItem item = {0};
    if (world_rest_menu_page(page)) {
        assert(world_rest_menu_item(page, row, &item, 0));
    } else {
        assert(row >= 0 && (uint64_t)row < kPages[page].count);
        item = kPages[page].items[row];
    }
    return item;
}

static void check_count(int page, int n)
{
    if (world_rest_menu_page(page)) {
        assert(world_rest_menu_count(page) == n);
        assert(!world_rest_menu_item(page, -1, 0, 0));
        assert(!world_rest_menu_item(page, n, 0, 0));
    } else {
        assert(kPages[page].count == (uint64_t)n);
    }
}

static void check_row(int page, int row, int type, int action, int arg, const char* text)
{
    MenuItem item = row_at(page, row);
    assert(item.type == type && item.action == action && item.arg == arg);
    assert(strcmp(item.label, text) == 0);
}

static void check_density(int i, float density)
{
    assert(fx_host_calls[i].handler == 0x71c3b10);
    assert(fx_host_calls[i].slots == 1);
    assert(fx_host_calls[i].args[0] == fx_float(density));
}

int main(void)
{
#include "world_expected.inc"
    assert(row_at(29, 0).page == 30 && row_at(29, 1).page == 32 && row_at(29, 2).page == 36);
    assert(row_at(29, 5).page == 149 && row_at(29, 7).page == 151);
    assert(row_at(29, 8).page == 152 && row_at(29, 9).page == 150);
    assert(row_at(29, 10).page == 61 && row_at(29, 11).page == 64); /* v0.7.1 World links */
    assert(strcmp(world_rest_menu_title(149), "Clear area") == 0);
    assert(strcmp(world_rest_menu_title(150), "Traffic") == 0);
    assert(strcmp(world_rest_menu_title(151), "Ped god mode") == 0);
    assert(strcmp(world_rest_menu_title(152), "Interiors") == 0);
    assert(strcmp(world_rest_menu_title(153), "Pick nearby peds") == 0);
    assert(row_at(151, 2).page == 153);
    check_count(153, 0);
    assert(!world_rest_menu_page(29) && !world_rest_menu_page(148) && !world_rest_menu_page(154));
    assert(row_at(32, 1).text == g_tmConsole && strcmp(g_tmConsole, "not available") == 0);
    MenuItem black = row_at(29, 3), radius = row_at(149, 0), density = row_at(150, 0);
    assert(black.min == 0 && black.max == 2 && black.step == 0 && *black.value == 0);
    assert(!strcmp(black.names[0], "Off") && !strcmp(black.names[1], "City") && !strcmp(black.names[2], "Everything"));
    assert(radius.min == 10 && radius.max == 200 && radius.step == 10 && *radius.value == 50);
    assert(*row_at(149, 1).value == 1 && *row_at(149, 2).value == 1);
    assert(*row_at(149, 3).value == 0 && *row_at(149, 4).value == 0);
    assert(density.min == 0 && density.max == 100 && density.step == 10 && *density.value == 100);

    fx_host_reset();
    world_rest_menu_tick();
    assert(fx_host_count == 0);
    *density.value = 70;
    world_rest_menu_tick();
    world_rest_menu_tick();
    assert(fx_host_count == 2);
    check_density(0, 70.0f * 0.01f);
    check_density(1, 70.0f * 0.01f);
    *density.value = 0;
    world_rest_menu_tick();
    assert(fx_host_count == 3);
    check_density(2, 0.0f);
    *density.value = 100;
    world_rest_menu_tick();
    world_rest_menu_tick();
    *density.value = -1;
    world_rest_menu_tick();
    *density.value = 101;
    world_rest_menu_tick();
    assert(fx_host_count == 3);

    assert(!world_rest_menu_action(29, 45, 3));
    assert(!world_rest_menu_action(150, 45, 3));
    assert(!world_rest_menu_action(149, 45, 4));
    assert(!world_rest_menu_action(152, 68, 8));
    assert(!world_rest_menu_action(153, 0, 0));
    assert(g_worldRestReq == 0 && fx_host_fail == 0);
    assert(world_rest_menu_action(149, 45, 3));
    assert(g_worldRestReq == 1 && g_worldRestReqPage == 149 && g_worldRestReqAction == 45 && g_worldRestReqArg == 3);
    assert(world_rest_menu_action(150, 58, 1027));
    assert(g_worldRestReq == 2 && g_worldRestReqPage == 150 && g_worldRestReqAction == 58 && g_worldRestReqArg == 1027);
    for (int i = -1; i <= 7; ++i) {
        assert(world_rest_menu_action(152, 68, i));
        assert(g_worldRestReqPage == 152 && g_worldRestReqAction == 68 && g_worldRestReqArg == i);
    }
    assert(g_worldRestReq == 11 && fx_host_count == 3 && fx_host_fail == 11);
    assert(!world_rest_effects_action(149, 45, 3));
    return 0;
}
