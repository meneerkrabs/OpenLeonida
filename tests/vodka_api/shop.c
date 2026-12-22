#include "host.h"
#include "gameui.h"
#include "storage.h"
#include "ps5_vise_host.h"
#include <assert.h>
#include <stdio.h>
#include <png.h>
#include <string.h>

static void loaded(void) {}

static void prefixes(void)
{
    VwHost host = {0};
    vise_core_status_info_t s = {.size = sizeof s};
    VwGameUi api;
    assert(!vise_core_get_gameui_api(&api, sizeof api));
    assert(vise_core_get_status(&s) && !s.state);
    assert(vw_attach(&host, &s, NULL, loaded));
    s.size = 23;
    assert(!vise_core_get_status(NULL) && !vise_core_get_status(&s));
    s.size = 24;
    s.tick_count = 99;
    assert(vise_core_get_status(&s) && s.state == 2 && s.size == 24 && s.tick_count == 99);
    assert(!vise_core_get_gameui_api(NULL, 4) && !vise_core_get_gameui_api(&api, 3));
    for (unsigned n = 4; n <= 648; ++n) {
        unsigned char bytes[649];
        memset(bytes, 0x55, sizeof bytes);
        assert(vise_core_get_gameui_api(bytes, n));
        uint32_t size;
        memcpy(&size, bytes, 4);
        assert(size == n && bytes[n] == 0x55);
    }
    assert(vise_core_get_gameui_api(&api, sizeof api));
    assert(api.size == 648 && api.version == 1 && api.available && api.ctx);
    assert(!vw_script_tick(12, 4) && !vw_script_tick(12, 5) && !vw_script_tick(13, 3));
    s.size = sizeof s;
    assert(vise_core_get_status(&s) && s.tick_count == 1 && s.state == 2);
    void *old = api.ctx;
    requestPluginReload();
    assert(vw_tick(5) && vise_core_get_gameui_api(&api, sizeof api) && api.ctx != old);
    assert(vise_core_get_status(&s) && !s.tick_count);
    vw_detach();
    assert(!vise_core_get_gameui_api(&api, sizeof api));
    puts("OK: VISE bounded prefixes, ready state, accepted ticks and new session on reload");
}

extern BOOL apps_entry(HMODULE, DWORD, void *);
static void lifecycle(void)
{
    uint32_t ids[2] = {0};
    VwHost host = {0};
    ps5_vise_host_t runtime;
    ps5_vise_host_init(&runtime, NULL);
    VwClock c = {1, 0};
    assert(vw_attach(&host, ids, apps_entry, NULL));
    assert(vw_bind_vise(ps5_vise_host_api(&runtime), &c));
    ps5_vise_host_run_ticks(&runtime, 0.1);
    VwGameUi a;
    assert(vise_core_get_gameui_api(&a, sizeof a));
    assert(a.phone_app_remove(a.ctx, ids[0]) == VISE_ERR_UNAVAILABLE);
    assert(!vw_phone_launch(ids[0]) && vw_set_input(true, ids[0], NULL, 0));
    uint64_t icon;
    assert(vw_tile_icon(ids[0], &icon) && icon == 19);
    ++c.frame;
    ps5_vise_host_run_ticks(&runtime, 0.1);
    assert(!vw_phone_launch(ids[1]) && vw_phone_launch(ids[0]));
    ps5_vise_host_run_ticks(&runtime, 0.1); /* repeated frame */
    ++c.frame;
    ps5_vise_host_run_ticks(&runtime, 0.1);
    assert(!vw_phone_launch(ids[0]) && vw_set_input(false, 0, NULL, 0));
    ++c.frame;
    ps5_vise_host_run_ticks(&runtime, 0.1);
    requestPluginReload();
    ++c.frame;
    ps5_vise_host_run_ticks(&runtime, 0.1);
    int32_t open;
    assert(a.phone_is_open(a.ctx, &open) != VISE_OK);
    assert(vw_set_input(true, ids[1], NULL, 0) && !vw_tile_icon(ids[1], &icon));
    vw_detach();
    puts("OK: VISE tick -> two queued apps, focus vs launch, overlay lease, stale table");
}

extern BOOL picture_entry(HMODULE, DWORD, void *);
static void artwork(const char *dir)
{
    VwHost host = {.storage_dir = dir};
    uint64_t icons[2] = {0};
    assert(vw_attach(&host, icons, picture_entry, NULL));
    uint8_t png[256], pixels[] = {1, 2, 3, 255}, got[4];
    png_image image = {.version = PNG_IMAGE_VERSION, .format = PNG_FORMAT_RGBA, .width = 1, .height = 1};
    size_t size = sizeof png;
    assert(png_image_write_to_memory(&image, png, &size, 0, pixels, 0, NULL));
    assert(vw_file_write("bad.png", png, 9) && vw_file_write("icon.png", png, size));
    assert(vw_tick(1) && vw_picture_pixel(icons[0], 0, 0, got) && !memcmp(got, pixels, 4));
    assert(!vw_picture_pixel(icons[0], 0, 1, got));
    assert(vw_picture_pixel(icons[1], 0, 0, got) && got[0] == 4);
    assert(vw_tick(2) && !vw_picture_pixel(icons[0], 0, 0, got));
    assert(vw_picture_pixel(icons[1], 0, 0, got) && got[0] == 9);
    pluginsReload();
    assert(vw_tick(3) && !vw_picture_pixel(icons[1], 0, 0, got));
    vw_detach();
    puts("OK: PNG from private root, copied RGBA, named replacement and icon lifetime");
}

extern BOOL stock_entry(HMODULE, DWORD, void *);
static void stock_test(void)
{
    int data[16] = {0};
    VwHost host = {0};
    assert(vw_attach(&host, data, stock_entry, NULL));
    assert(vw_tick(1) && phoneThreads(NULL, 0) == -1);
    VwPhoneBook book = {
        .sims = {{3, 10, 0}, {4, 20, 0}}, .sim_count = 2,
        .contacts = {{30, 2, {3, 4}}}, .contact_count = 1,
        .threads = {{12, 3}, {11, 1}}, .thread_count = 2,
        .messages = {{12, 51, 0x2010}, {12, 52, 0x401020}}, .message_count = 2
    };
    assert(vw_phone_book(&book));
    book.messages[1].thread = 19;
    assert(!vw_phone_book(&book));
    VwStockTile tiles[] = {{7, 0}, {8, VH_PHONE_TILE_BADGE}};
    assert(vw_stock_home(tiles, 2) && vw_set_input(true, 7, NULL, 0));
    tiles[1].flags = 0;
    assert(vw_tick(2) && data[0] > 0);
    assert(vw_stock_home(tiles, 2) && vw_stock_home(tiles, 2));
    tiles[1].id = 99;
    assert(!vw_stock_home(tiles, 2) && vw_tick(3));
    assert(vw_set_input(false, 0, NULL, 0) && vw_tick(4));
    assert(vw_set_input(true, 99, NULL, 0) && vw_tick(5));
    requestPluginReload();
    assert(vw_tick(6) && vw_tick(7));
    vw_detach();
    puts("OK: stock vs plugin grid, badge and reopen generations, SIMs, threads and messages");
}

extern BOOL hud_entry(HMODULE, DWORD, void *);
static void hud_test(void)
{
    int data[16] = {0};
    VwHost host = {0};
    assert(vw_attach(&host, data, hud_entry, NULL));
    VwHudItem item;
    assert(!hudObjective("wrong thread", 0) && hudSubtitleCount() == -1);
    assert(vw_stock_objective("story") && vw_stock_label(52, "Parcel"));
    assert(vw_script_tick(10, 100));
    assert(vw_hud_item(data[0], &item) && !strcmp(item.title, "Shop"));
    assert(vw_hud_item(data[2], &item) && !strcmp(item.text, "Collect order"));
    assert(!vw_hint_status(data[2], 42) && vw_hint_status(data[0], 42));
    assert(vw_stock_objective(NULL) && !vw_prompt_press(56) && vw_prompt_press(55));
    assert(!vw_script_tick(10, 600) && vw_script_tick(11, 599));
    assert(vw_hud_item(data[1], &item) && item.kind == VW_SUBTITLE);
    assert(vw_tick(600) && !vw_hud_item(data[1], &item) && !vw_hud_item(data[2], &item));
    pluginsReload();
    assert(vw_tick(601) && !vw_hud_item(data[4], &item) && !textLabelGet(52, NULL, 0));
    vw_detach();
    puts("OK: HUD clock, protected objective, messages, one-frame prompts and label fallback");
}

extern BOOL dialogs_entry(HMODULE, DWORD, void *);
static void dialogs_test(void)
{
    int data[16] = {0};
    VwHost host = {0};
    assert(vw_attach(&host, data, dialogs_entry, NULL));
    VwAlert a;
    assert(vw_tick(1) && vw_alert_read(data[0], &a) && !strcmp(a.heading, "Checkout"));
    assert(!vw_alert_press(data[0], 3) && vw_alert_press(data[0], 2));
    assert(!vw_alert_press(data[0], 2) && vw_tick(2));
    assert(vw_alert_read(data[0], &a) && !strcmp(a.body, "Again") && !strcmp(a.buttons, "Buy\nCancel"));
    assert(vw_alert_press(data[1], 1) && vw_alert_press(data[0], 1) && vw_tick(3));
    assert(vw_alert_read(data[8], &a) && !strcmp(a.buttons, "Back"));
    pluginsReload();
    assert(vw_tick(4) && !vw_alert_press(data[8], 1));
    vw_detach();
    puts("OK: alert validation, update, one-shot press, eviction only after poll");
}

extern BOOL map_entry(HMODULE, DWORD, void *);
static void map_test(void)
{
    int data[16] = {0};
    VwHost host = {0};
    assert(vw_attach(&host, data, map_entry, NULL));
    Entity van = {1, 2};
    Vector3 pos = {.x = 3};
    assert(vw_entity_position(van, &pos) && vw_texture("shop", "bag", 123));
    assert(!mapMarkerAdd(pos, 0) && vw_tick(1));
    VwMarker m;
    assert(vw_read_marker(data[0], &m) && m.pos.x == 3 && m.label == 52);
    assert(m.colour == VH_MARKER_COLOUR_RED && m.follow.b == 2);
    pos.x = 9;
    assert(vw_entity_position(van, &pos) && vw_tick(2));
    assert(vw_read_marker(data[0], &m) && m.pos.x == 9);
    assert(vw_sprite_value(77) == 123 && vw_sprite_value((uint32_t)data[2]) == 123);
    uint64_t icon;
    assert(vw_set_input(true, 24, NULL, 0) && vw_tick(3));
    assert(vw_tile_icon(24, &icon) && icon == 123); /* restore waits for reopen */
    assert(vw_read_marker(data[0], &m) && m.pos.x == 7 && !m.follow.a);
    assert(!vw_read_marker(data[1], &m) && !vw_sprite_value(77));
    assert(vw_set_input(false, 0, NULL, 0) && vw_set_input(true, 24, NULL, 0));
    assert(vw_tile_icon(24, &icon) && icon == 88 && vw_tick(4));
    assert(!vw_sprite_value((uint32_t)data[2]));
    vw_detach();
    puts("OK: delivery markers, entity following, dictionary readiness and deferred icon restore");
}

extern BOOL capture_entry(HMODULE, DWORD, void *);
static void capture_test(void)
{
    int data[16] = {0};
    VwHost host = {0};
    assert(vw_attach(&host, data, capture_entry, NULL));
    VwGameInput game;
    VhMouse mouse = {.size = sizeof mouse, .buttons = 3, .inside = 1, .x = .5f, .wheel = 120};
    VhPad pad = {.buttons = 0x5001};
    assert(vw_set_input(false, 0, &pad, VH_PAD_XBOX) && vw_set_mouse(&mouse));
    assert(!vw_layout(256, 0, "bad") && vw_layout('B', VW_SHIFT, "é"));
    assert(vw_key(16, 1, 0, 0, 0, 0, 0) && vw_key('A', 1, 0, 0, 0, 0, 0));
    assert(vw_key('B', 1, 0, 0, 0, 0, 0) && vw_script_tick(1, 100));
    assert(!vw_script_tick(1, 101) && vw_game_input(&game));
    assert(!game.down['A'] && game.down['B'] && game.pad.buttons == 0x4000);
    assert(!game.mouse.buttons && !game.mouse.wheel && game.mouse.x == .5f);
    assert(vw_key(16, 1, 0, 0, 0, 1, 1) && vw_set_mouse(NULL));
    assert(vw_tick(101) && vw_game_input(&game) && !game.down['B'] && game.pad.buttons == 0x5001);
    assert(vw_tick(102) && vw_game_input(&game) && game.down['A'] && game.down['B']);
    vw_detach();
    puts("OK: raw vs filtered mouse, keyboard and pad, layout and frame mask expiry");
}

extern BOOL claims_entry(HMODULE, DWORD, void *);
static void shortcuts(const char *dir)
{
    int data[16] = {0};
    VwHost host = {.storage_dir = dir};
    assert(vw_attach(&host, data, claims_entry, NULL));
    assert(getHookKey(-1) == -1 && getHookKey(VH_KEY_RELOAD) == 45 && !setHookKey(0, 0));
    assert(vw_tick(1) && vw_key(113, 1, 0, 0, 0, 0, 0));
    VwGameInput game;
    assert(vw_tick(2) && vw_game_input(&game) && game.console && !game.down[113]);
    int old = data[0];
    assert(vw_key(112, 1, 0, 0, 0, 0, 0) && vw_tick(3));
    assert(inputConflicts(old, NULL, 0) == -1 && getHookKey(VH_KEY_CONSOLE) == 113);
    vw_detach();
    assert(vw_attach(&host, data, NULL, loaded) && getHookKey(VH_KEY_RELOAD) == 112);
    vw_detach();
    host.storage_dir = NULL;
    assert(vw_attach(&host, data, NULL, loaded) && getHookKey(VH_KEY_RELOAD) == 45);
    vw_detach();
    puts("OK: normalized key claims, collisions, reserved edges, reload and private shortcuts");
}

void shop_tests(const char *dir)
{
    prefixes();
    shortcuts(dir);
    capture_test();
    map_test();
    dialogs_test();
    hud_test();
    stock_test();
    artwork(dir);
    lifecycle();
}
