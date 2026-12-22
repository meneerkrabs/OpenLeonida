#include "vehx_menu.h"
#include "vehx_effects.h"
#include "fx.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_ok, fx_host_fail, fx_host_rules;
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern FxEntity fx_host_player;
extern void fx_host_reset(void);
int32_t g_frame, g_vGod, g_vDirt;
int ship_deck_flatdeck_status(void) { return 0; }

static void rule(uint64_t handler, uint64_t a, uint64_t b)
{
    int i = fx_host_rules++;
    fx_host_rule_handler[i] = handler;
    fx_host_rule_result[i][0] = a;
    fx_host_rule_result[i][1] = b;
}

static void car(uint64_t id)
{
    fx_host_reset();
    g_frame = 0;
    rule(0x6eeeb50, id, id ? 0x4321 : 0);
}

static void check(int i, uint64_t handler, int slots, uint64_t a, uint64_t b, uint64_t c)
{
    assert(i < fx_host_count);
    FxHostCall* call = &fx_host_calls[i];
    assert(call->handler == handler && call->slots == slots);
    assert(call->args[0] == a && call->args[1] == b);
    if (slots > 2) assert(call->args[2] == c);
}

static void mut(int i, uint64_t handler, int slots, uint64_t v)
{
    check(i, handler, slots, 0x1234, 0x4321, v);
}

static void command(int action)
{
    assert(vehx_menu_action(VEHX_PAGE, action, 0));
    assert(!vehx_menu_action(VEHX_PAGE, action, 0)); /* no replacing a queued command */
    assert(fx_host_count == 0);
    vehx_menu_tick();
    assert(fx_host_ok == 1 && fx_host_fail == 0);
    check(0, 0x6eeeb50, 3, fx_host_player.slot[0], fx_host_player.slot[1], 0);
    int n = fx_host_count;
    vehx_menu_tick();
    assert(fx_host_count == n);
}

static void effects(void)
{
    assert(!vehx_menu_page(37) && !vehx_menu_page(125));
    assert(vehx_menu_count(VEHX_HANDLING_PAGE) == 2);
    MenuItem helm;
    assert(vehx_menu_item(124, 1, &helm, 0));
    assert(helm.type == 2 && !strcmp(helm.label, "Flatdeck helm"));
    assert(helm.value && *helm.value == 0);
    assert(!vehx_menu_item(124, 2, &helm, 0));
    assert(strcmp(vehx_menu_title(VEHX_HANDLING_PAGE), "Handling") == 0);
    assert(!vehx_menu_item(VEHX_PAGE, -1, 0, 0));
    assert(!vehx_menu_item(VEHX_PAGE, vehx_menu_count(VEHX_PAGE), 0, 0));
    assert(!vehx_menu_action(42, 29, 0));
    assert(!vehx_menu_action(VEHX_HANDLING_PAGE, 31, 0));
    assert(!vehx_menu_action(VEHX_PAGE, 29, 1));
    assert(!vehx_menu_action(VEHX_PAGE, 58, 522));
    assert(!vehx_effects_action(VEHX_PAGE, 53, 7));

    car(0);
    assert(vehx_menu_action(VEHX_PAGE, 31, 0));
    vehx_menu_tick();
    assert(fx_host_count == 1 && fx_host_fail == 1 && !fx_host_ok);

    car(0x1234);
    g_vGod = 1;
    command(31);
    mut(1, 0x6f63a70, 3, 0);
    mut(2, 0x71a6780, 3, fx_float(1.0f));
    mut(3, 0x71a1450, 3, fx_float(1.0f));
    mut(4, 0x71b2700, 3, fx_float(1.0f));
    for (unsigned i = 0; i < 8; ++i) mut(5 + (int)i, 0x719ea20, 3, i);
    mut(13, 0x71a3fa0, 3, 0);
    mut(14, 0x7195430, 2, 0);
    mut(15, 0x6f63a70, 3, 1);
    assert(fx_host_count == 16);
    g_vGod = 0;

    car(0);
    rule(0x719f040, 0x1234, 0x4321);
    assert(vehx_menu_action(VEHX_PAGE, 58, 529));
    vehx_menu_tick();
    assert(fx_host_count == 2 && fx_host_ok == 1);
    assert(fx_host_calls[0].handler == 0x719f040 && fx_host_calls[0].slots == 0);
    mut(1, 0x7195430, 2, 0);

    const uint64_t window_handlers[] = {0x7194ae0, 0x71921c0, 0x719b0c0, 0x719d9a0};
    for (int choice = 0; choice < 4; ++choice) {
        car(0);
        rule(0x719f040, 0x1234, 0x4321);
        g_vehxAllWindows = choice;
        assert(vehx_menu_action(VEHX_PAGE, 58, 525));
        g_vehxAllWindows = (choice + 1) % 4; /* queue retains the pressed choice */
        vehx_menu_tick();
        assert(fx_host_count == (choice ? 13 : 2) && fx_host_ok == 1);
        assert(fx_host_calls[0].handler == 0x719f040 && fx_host_calls[0].slots == 0);
        for (int window = 0; window < (choice ? 12 : 1); ++window)
            mut(1 + window, window_handlers[choice], choice ? 3 : 2, (uint64_t)window);
    }
    car(0);
    g_vehxAllWindows = -1;
    assert(!vehx_menu_action(VEHX_PAGE, 58, 525));
    g_vehxAllWindows = 0;

    const uint64_t simple[][3] = {{32, 0x71a6780, 0x3f800000}, {33, 0x719a840, 0x3f800000}, {34, 0x71a6780, 0}, {35, 0x719a840, 0}};
    for (unsigned i = 0; i < sizeof simple / sizeof *simple; ++i) {
        car(0x1234);
        command((int)simple[i][0]);
        mut(1, simple[i][1], 3, simple[i][2]);
        assert(fx_host_count == 2);
    }

    car(0x1234);
    command(36);
    mut(1, 0x52f2620, 9, 0x85be39be);
    assert(fx_host_calls[1].args[3] == fx_float(1.0f) && fx_host_calls[1].args[4] == 1);
    for (int i = 5; i < 9; ++i) assert(!fx_host_calls[1].args[i]);
    assert(fx_host_count == 2);

    car(0x1234);
    command(37);
    const uint32_t parts[] = {0xdd48ef5e, 0x87c4912b, 0xbf7dcc43, 0x7570e9f7};
    for (int i = 0; i < 4; ++i) mut(i + 1, 0x52f2620, 9, parts[i]);
    assert(fx_host_count == 5);

    car(0x1234);
    command(39);
    mut(1, 0x71b2690, 5, 1);
    assert(!fx_host_calls[1].args[3] && !fx_host_calls[1].args[4]);

    car(0x1234);
    rule(0x6f67370, fx_xy(0, 1), fx_float(0));
    rule(0x6f64340, fx_xy(2, 3), fx_float(4));
    command(29);
    mut(1, 0x6f64340, 3, 0);
    mut(2, 0x6f67370, 2, 0);
    mut(3, 0x6f61490, 4, fx_xy(2, 18));
    assert(fx_host_calls[3].args[3] == fx_float(4));
    assert(fx_host_count == 4);

    car(0x1234);
    g_vehxInfiniteFuel = 1;
    g_frame = 5;
    vehx_menu_tick();
    mut(1, 0x719a840, 3, fx_float(1));
    g_vehxInfiniteFuel = 0;
    fx_host_count = 0;
    vehx_menu_tick();
    assert(fx_host_count == 0);

    car(0x1234);
    rule(0x6f62940, 1, 0);
    rule(0x6f5c270, fx_float(3), 0);
    g_vehxAutoFlip = 1;
    g_frame = 11;
    vehx_menu_tick();
    assert(fx_host_count == 3);
    fx_host_rule_result[2][0] = fx_float(2);
    fx_host_count = 0;
    vehx_menu_tick();
    mut(3, 0x71b2690, 5, 1);
    g_vehxAutoFlip = 0;
    fx_host_count = 0;
    vehx_menu_tick();
    assert(fx_host_count == 0);

    car(0x1234);
    g_vehxAlarm = 1;
    vehx_menu_tick();
    mut(1, 0x71a9040, 2, 0);
    mut(2, 0x7198850, 2, 0);
    car(0x7890);
    rule(0x71a9040, 1, 0);
    vehx_menu_tick();
    mut(1, 0x71a9040, 2, 0);
    mut(2, 0x71a9ec0, 3, 0);
    check(3, 0x71a9040, 2, 0x7890, 0x4321, 0);
    assert(fx_host_count == 4);
    car(0);
    g_vehxAlarm = 0;
    vehx_menu_tick();
    check(2, 0x71a9ec0, 3, 0x7890, 0x4321, 0);

    const uint64_t visual[] = {0x71ba9a0, 0x7196f10, 0x719a970, 0x71bd140, 0x71ae260};
    car(0x1234);
    g_vehxNoVisualDamage = 1;
    g_frame = 9;
    vehx_menu_tick();
    for (int i = 0; i < 5; ++i) mut(i + 1, visual[i], 3, i % 2);
    mut(6, 0x6f50df0, 2, 0);
    mut(7, 0x7191510, 2, 0);
    assert(fx_host_count == 8);
    car(0);
    g_vehxNoVisualDamage = 0;
    vehx_menu_tick();
    for (int i = 0; i < 5; ++i) mut(i + 1, visual[i], 3, 1 - i % 2);
    assert(fx_host_count == 6);
}

static void dump(void)
{
    for (int i = 0; i < vehx_menu_count(VEHX_PAGE); ++i) {
        MenuItem r;
        assert(vehx_menu_item(VEHX_PAGE, i, &r, 0));
        assert((r.value != 0) == (r.type >= 2 && r.type <= 4));
        printf("%u\t%u\t%d\t%s\t%u\t%u\t%d\t%d\t%d\t%d", r.type, r.action, r.arg, r.label,
               r.page, r.flags, r.min, r.max, r.step, r.value ? *r.value : 0);
        if (r.names) for (int j = 0; j <= r.max; ++j) printf("\t%s", r.names[j]);
        putchar('\n');
    }
}

int main(int argc, char** argv)
{
    if (argc > 1 && !strcmp(argv[1], "rows")) dump();
    else effects();
    return 0;
}
