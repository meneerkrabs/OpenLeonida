/* Run each input in a fresh process, like one menu installation. */
#include "mdsl_runtime.h"
#include "globals.h"
#include "items.h"
#include "mcp_menu.h"
#include "pad.h"
#include "tables.h"
#include "weapon_menu.h"
#include "bodyguard_effects.h"
#include "bodyguard_menu.h"
#include "consumables_effects.h"
#include "consumables_menu.h"
#include "stats_menu.h"
#include "camera_menu.h"
#include "bodyguard_extra.h"
#include "self_effects.h"
#include "particles_menu.h"
#include "settings.h"
#include "settings_hotkeys_menu.h"
#include "spooner_browser.h"
#include "spooner_effects.h"
#include "spooner_trailer.h"
#include "vehsub_parts.h"
#include "vehx_menu.h"
#include "wanted_menu.h"
#include "ipl_menu.h"
#include "world_rest_menu.h"
#include "fs_client.h"
#include "fs_frame.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint32_t ctrl[0x220 / 4];
#ifndef TEST_REAL_FS
static OlFsDone pending;
static unsigned start, cap;
static int busy = 1;

bool ol_fs_busy(void) { return pending != NULL || busy; }

bool ol_fs_read(const char *path, unsigned offset, unsigned max, OlFsDone done, void *ctx)
{
    assert(!ol_fs_busy() && !ctx && !strcmp(path, "/data/leonida/menu/menu.bin"));
    assert(max && max <= 8192);
    pending = done;
    start = offset;
    cap = max;
    return true;
}

static void reply(OlFsResult r)
{
    OlFsDone done = pending;
    assert(done);
    pending = NULL;
    done(&r, NULL);
}

static uint8_t bytes[MD_MAX_BYTES + 1];
#endif

/* Replace the pad and game-facing callbacks. The existing consumable request
 * owner is linked, so a recorded spawn must be observable through its API. */
int32_t g_tpReq, g_tmReq, g_wxReq, g_nfReq, g_tpAutoWp;
int32_t g_stackPage[8], g_stackSel[8], g_page, g_sel, g_depth, g_rev;
int32_t g_vWash, g_vsDelete;
int32_t g_statsPoints = -1, g_maxVisible = 18;
const WeatherRow kWeather[14] = {[9] = {.hash = 12345}};
static int parachute, guards, ipl, interior;
static const char *const hands[] = {"Auto", "Right", "Left"};
static const MenuItem controls[] = {
    {.type = 2, .label = "Auto teleport to waypoint", .value = &g_tpAutoWp},
    {.type = 3, .label = "Amount", .min = 1, .max = 10, .step = 1, .value = &g_consAmount},
    {.type = 4, .label = "Hand", .max = 2, .names = hands, .value = &g_consHand},
    {.type = 3, .label = "Relationship points", .max = 100, .step = 5, .value = &g_statsPoints},
};
int32_t g_open, g_animTarget;
bool g_lblQuiet;
int objectbrowser_page(int p) { (void)p; return 0; }
int spooner_browser_page(int p) { (void)p; return 0; }
int spooner_browser_enter(int p, int a) { (void)p; (void)a; return 0; }
int self_menu_page(int32_t p) { (void)p; return 0; }
int anim_effects_quick(int g, int r, int t) { (void)g; (void)r; (void)t; return 0; }
/* Navigation must use the virtual origin, but the live target and category. */
static int enters, refuse_entry, duplicate;
static MenuItem club = {.type = 1, .page = 13, .arg = 1, .label = "Nightclubs"};
static MenuItem save = {.action = 6, .label = "Save current position"};
int pad_enter(const MenuItem *item, int p, int r)
{
    assert(item->type == 1 && item->page == 13 && item->arg == 1);
    assert(p == MDSL_BASE + 81 && r == 3 && g_depth < 8);
    ++enters;
    return !refuse_entry;
}
#define UNEXPECTED(type, fn) type fn(int32_t page, uint8_t action, int32_t arg) { \
    (void)page; (void)action; (void)arg; assert(0 && #fn); return 0; }
UNEXPECTED(int, bodyguard_extra_post)
UNEXPECTED(int, self_effects_request)
UNEXPECTED(int, spooner_browser_action)
UNEXPECTED(int, spooner_effects_action)
UNEXPECTED(int, spooner_trailer_action)
static int parts_calls, repairs;
int vehsub_parts_post(int32_t page, uint8_t action, int32_t arg)
{
    assert(page == 131 && action == 58 && arg == 514);
    return ++parts_calls == 1 ? -1 : 1;
}
bool vehx_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    assert(page == 123 && action == 31 && !arg);
    ++repairs;
    return true;
}
UNEXPECTED(bool, particles_menu_action)
UNEXPECTED(bool, wanted_menu_action)
UNEXPECTED(bool, settings_hotkeys_menu_action)
int settings_save(void) { assert(0); return 0; }
int settings_load(void) { assert(0); return 0; }
void run_action(const MenuItem *item) { (void)item; assert(0 && "untyped dispatch"); }
const char *menu_page_title(int page) { return mdsl_title(page); }
int32_t page_items(int32_t page)
{
    if (mdsl_page(page)) return mdsl_count(page);
    if (camera_menu_page(page)) return camera_menu_count(page);
    if (page == 11) return 3 + duplicate;
    if (page == 37 || page == 123 || page == 131) return 1;
    return page == 79 ? 2 : page == 97;
}
int get_item(int page, int i, MenuItem *out, char *label)
{
    if (mdsl_page(page)) return mdsl_item(page, i, out);
    if (camera_menu_page(page)) return camera_menu_item(page, i, out, label);
    assert(i >= 0 && i < page_items(page));
    if (page == 37 || page == 123) {
        /* Same parity group, different owners. Page 37 is not the repair owner. */
        *out = (MenuItem){.action = page == 37 ? 29 : 31, .label = "Repair vehicle"};
        return 1;
    }
    if (page == 131) {
        *out = (MenuItem){.action = 58, .arg = 514, .label = "Next seat"};
        return 1;
    }
    if (page == 11 && i > 0) {
        *out = i == 2 ? save : club;
        return 1;
    }
    *out = controls[page == 79 ? i + 1 : page == 97 ? 3 : 0];
    return 1;
}
void go(int32_t page, int32_t row) { g_page = page; g_sel = row; }
void change(const MenuItem *item, int32_t dir)
{
    assert(item->value == &g_tpAutoWp && dir == 1);
    *item->value ^= 1;
}
void weapon_menu_action(unsigned action, int32_t arg)
{
    assert(action == WEAPON_ACTION_ITEM && arg == 770);
    ++parachute;
}
int bodyguard_effects_post(int32_t page, uint8_t action, int32_t arg)
{
    assert(page == BODYGUARD_MENU_PAGE && action == BODYGUARD_ACTION_PEDS && arg == BODYGUARD_PEDS_GIVE_WEAPON);
    return ++guards;
}
int consumables_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    assert(page == CONSUMABLES_FOOD_PAGE && action == CONSUMABLES_MENU_SPAWN && arg == 17);
    consumables_menu_action(action, arg);
    return 1;
}
bool ipl_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    assert(page == IPL_PAGE_219 && action == 70 && arg == -1);
    return ++ipl;
}
bool world_rest_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    assert(page == OL_WORLD_INTERIORS_PAGE && action == 68 && arg == 2);
    return ++interior;
}

static const char *rpc(const char *tool, const char *args)
{
    static char buf[4096];
    char *end = buf;
    assert(ol_mcp_menu(tool, tool + strlen(tool), args, args + strlen(args), &end, buf + sizeof buf - 1));
    *end = 0;
    return buf;
}

static void owner_routes(void)
{
    MenuItem item;
    const int tp = MDSL_BASE + 81, grading = MDSL_BASE + 15;
    /* Real menu and tick owner: reset is queued, not run on the input thread. */
    assert(mdsl_set(grading, 3, 20) && g_cameraExposure == 20);
    assert(mdsl_set(grading, 9, 65) && g_cameraSaturation == 65);
    assert(mdsl_item(grading, 8, &item) && item.action == MD_OWNER_ACTION);
    assert(!mdsl_set(grading, 8, 1) && !mdsl_step(grading, 8, 1));
    assert(strstr(rpc("\"menu_run\"", "{\"page\":527,\"row\":8}"), "ran action=14"));
    assert(g_cameraExposure == 20 && g_cameraSaturation == 65);
    camera_menu_tick();
    assert(g_cameraExposure == 0 && g_cameraSaturation == 50);
    assert(!mdsl_tick(ctrl, true) && (ctrl[0x1c0 / 4] & 0xffff) == 0x630e);
    assert(mdsl_run(601, 50) && repairs == 1);
    assert(!mdsl_run(600, 14) && parts_calls == 1); /* -1 is busy, not success */
    assert(mdsl_run(600, 14) && parts_calls == 2);
    assert(!mdsl_run(tp, 5) && g_tpReq == 7); /* busy */
    g_tpReq = 0;
    save.action = 7; /* same label cannot retarget the request */
    assert(mdsl_item(tp, 5, &item) && item.type == MENU_ITEM_BROWSE);
    assert(!mdsl_run(tp, 5) && !g_tpReq);
    save.action = 6;
    assert(mdsl_run(tp, 5) && g_tpReq == 6);
    /* No corresponding live row in this host: fail closed at render and use. */
    assert(mdsl_item(tp, 4, &item) && item.type == MENU_ITEM_BROWSE && !mdsl_run(tp, 4));
    assert(mdsl_item(MDSL_BASE + 84, 0, &item) && item.type == MENU_ITEM_BROWSE);
    assert(!mdsl_run(MDSL_BASE + 84, 0));
    assert(mdsl_item(tp, 3, &item) && item.action == MD_OWNER_LINK);
    assert(!mdsl_step(tp, 3, 1) && !mdsl_set(tp, 3, 13));
    club.type = MENU_ITEM_BROWSE;
    assert(!mdsl_run(tp, 3));
    club.type = 1;
    club.arg = 0;
    assert(!mdsl_run(tp, 3));
    club.arg = 1;
    club.page = 12;
    assert(!mdsl_run(tp, 3));
    club.page = 13;
    duplicate = 1;
    assert(!mdsl_run(tp, 3));
    duplicate = 0;
    g_depth = 8;
    assert(!mdsl_run(tp, 3) && !enters);
    g_depth = 0;
    refuse_entry = 1;
    assert(!mdsl_run(tp, 3) && enters == 1);
    refuse_entry = 0;
    assert(strstr(rpc("\"menu_run\"", "{\"page\":593,\"row\":3}"), "ran action=15"));
    assert(enters == 2 && !mdsl_tick(ctrl, true) && (ctrl[0x1c0 / 4] & 0xffff) == 0x630f);
}

static void dispatch_release(void)
{
    const int base = MDSL_BASE;
    MenuItem item;
    assert(!mdsl_count(base - 1) && !mdsl_count(base + 101));
    assert(mdsl_count(base) == 20 && !strcmp(mdsl_title(base), "Main Menu"));
    assert(mdsl_item(base + 11, 0, &item) && item.value == &g_consAmount && item.type == 3);
    assert(mdsl_run(base, 14) && g_page == base + 81 && g_depth == 1);
    assert(g_stackPage[0] == base && g_stackSel[0] == 14);
    g_depth = 8;
    assert(!mdsl_run(base, 14) && g_depth == 8);
    g_depth = 0;
    assert(!mdsl_step(base + 11, 0, -1) && g_consAmount == 1);
    assert(mdsl_step(base + 81, 0, 1) && g_tpAutoWp == 1);
    assert(!mdsl_set(base + 11, 0, 11) && g_consAmount == 1);
    assert(mdsl_set(base + 11, 0, 5) && g_consAmount == 5);
    assert(mdsl_set(base + 11, 3, 2) && g_consHand == 2);
    assert(!mdsl_set(base + 81, 10, 1) && g_tpReq == 0);
    assert(mdsl_run(base + 81, 10) && g_tpReq == 7);
    assert(mdsl_run(base + 17, 1));
    int32_t what, amount;
    assert(consumables_menu_take(&what, &amount) && what == 17 && amount == 5);
    assert(mdsl_set(base + 78, 9, 60) && g_statsPoints == 60);
    assert(mdsl_run(base + 31, 1) && parachute == 1);
    assert(mdsl_run(base + 6, 8) && guards == 1);
    assert(mdsl_run(base + 84, 11) && g_tmReq == 20);
    assert(mdsl_run(base + 97, 8) && g_wxReq == 1);
    assert(mdsl_run(base + 97, 10) && g_wxReq == 12345);
    assert(mdsl_run(base + 45, 7) && g_nfReq == 4);
    assert(mdsl_run(base + 28, 13) && ipl == 1);
    assert(mdsl_run(base + 30, 0) && interior == 1);
    assert(mdsl_run(base + 34, 0) && mdsl_tick(ctrl, true));
    assert(!mdsl_tick(ctrl, true) && (ctrl[0x1c0 / 4] & 0xffff) == 0x630a);
    assert(!mdsl_run(base + 34, 2));
    assert(!mdsl_tick(ctrl, false) && (ctrl[0x1c0 / 4] & 0xffff) == 0x620a);
    assert(!mdsl_run(base + 34, 0) && !mdsl_tick(ctrl, true));
    assert(!mdsl_run(base - 1, 0));
    owner_routes();
    assert(!mdsl_item(base, -1, &item) && !mdsl_item(base, 20, &item));
    assert(strstr(rpc("\"menu_page\"", "{\"page\":523}"), "title=Consumables Menu count=7"));
    assert(strstr(rpc("\"menu_set\"", "{\"page\":523,\"row\":0,\"value\":7}"), "value=7"));
    assert(g_consAmount == 7);
    assert(strstr(rpc("\"menu_run\"", "{\"page\":529,\"row\":1}"), "ran action=6"));
    assert(consumables_menu_take(&what, &amount) && what == 17 && amount == 7);
    assert(strstr(rpc("\"menu_run\"", "{\"page\":546,\"row\":2}"), "isError"));
    puts("MDSL: 15 opcodes, MCP, camera reset, consumable handoff, guards and script stub checked");
}

#ifdef TEST_REAL_FS
#include "bridge.h"
#include "rpc_box.h"

/* Exercise the actual file client, mailbox and loader with a temporary root. */
int ol_mcp_dispatch(const char *in, char *out, unsigned n)
{
    (void)in; (void)out; (void)n;
    assert(0 && "unexpected RPC");
    return 0;
}
static bool read_box(void *ctx, uint64_t off, void *dst, uint32_t len)
{
    assert(off <= sizeof ol_rpc_box && len <= sizeof ol_rpc_box - off);
    memcpy(dst, (char *)ctx + off, len);
    return true;
}
static bool write_box(void *ctx, uint64_t off, const void *src, uint32_t len)
{
    assert(off <= sizeof ol_rpc_box && len <= sizeof ol_rpc_box - off);
    memcpy((char *)ctx + off, src, len);
    return true;
}
int main(int argc, char **argv)
{
    assert(argc == 3);
    struct ol_bridge b = {.ctx = &ol_rpc_box, .rd = read_box, .wr = write_box, .root = argv[1], .dir = argv[1]};
    int file = !strcmp(argv[2], "file");
    for (int i = 0; i < (file ? 4 : 1); ++i) {
        assert(!mdsl_tick(ctrl, true) && !mdsl_view());
        assert(ol_rpc_box.kind == OL_RPC_FS_REQ && ol_rpc_box.state == OL_RPC_PENDING);
        assert(ol_bridge_step(&b) >= 0 && !mdsl_view());
        assert(ol_rpc_box.kind == OL_RPC_FS_RESP && ol_rpc_box.state == OL_RPC_DONE);
        ol_fs_tick();
    }
    assert(!mdsl_tick(ctrl, true) && !ol_fs_busy());
    assert(ctrl[0x1b4 / 4] == 0x60 && ctrl[0x1b8 / 4] == 930 && ctrl[0x1bc / 4] == (file ? 2u : 1u));
    printf("Real file bridge: %s code=%#x rows=%u source=%u\n", argv[2], ctrl[0x1b4 / 4], ctrl[0x1b8 / 4], ctrl[0x1bc / 4]);
    dispatch_release();
    return 0;
}
#else
int main(int argc, char **argv)
{
    assert(argc == 3);
    long total_field;
    assert(ol_ff_get_int("{\"total\":65536}", "total", &total_field) && total_field == 65536);
    assert(!ol_ff_get_int("{\"total\":4294967296}", "total", &total_field));
    assert(!ol_ff_get_int("{\"total\":99999999999999999999999}", "total", &total_field));
    const char *mode = argv[1];
    FILE *f = fopen(argv[2], "rb");
    assert(f);
    unsigned n = (unsigned)fread(bytes, 1, sizeof bytes, f);
    assert(!ferror(f) && feof(f) && n && n <= MD_MAX_BYTES);
    fclose(f);
    md_menu input;
    assert(md_open(&input, bytes, n));
    unsigned code = 0x61, source = 1, rows = 930;
    assert(!mdsl_tick(ctrl, true) && !pending && !mdsl_view());
    busy = 0;
    assert(!mdsl_tick(ctrl, true) && pending && !start);
    if (!strcmp(mode, "missing")) {
        reply((OlFsResult){.error = "open"});
        code = 0x60;
    } else if (!strcmp(mode, "timeout")) {
        for (int i = 0; i < 2048; ++i) assert(!mdsl_tick(ctrl, true));
        assert(mdsl_view());
        reply((OlFsResult){.ok = true, .data = bytes, .len = 1, .total = n});
    } else {
        if (!strcmp(mode, "file")) { source = 2; code = 0x60; rows = input.row_count; }
        else if (!strcmp(mode, "corrupt")) bytes[0] = 0;
        else if (!strcmp(mode, "owner-spoof")) {
            /* Still a valid zero-word operation, but not approved for this key. */
            unsigned i = 0;
            while (i < input.row_count && input.rows[i * 10 + 6] != MD_OWNER_LINK) ++i;
            assert(i < input.row_count);
            bytes[input.rows - bytes + i * 10 + 6] = MD_OWNER_ACTION;
            assert(md_open(&input, bytes, n));
        } else if (!strcmp(mode, "config")) {
            md_row r;
            assert(md_row_at(&input, 11, 0, &r) && r.config);
            bytes[(const uint8_t *)r.config - bytes] = 'X';
            assert(md_open(&input, bytes, n));
        } else if (!strcmp(mode, "redirect")) {
            bytes[input.words - bytes] = 0;
            assert(md_open(&input, bytes, n));
        } else if (!strcmp(mode, "predicate")) {
            bytes[input.rows - bytes + 17] = MD_IN_VEHICLE;
            assert(md_open(&input, bytes, n));
        } else if (!strcmp(mode, "spoof")) {
            bytes[input.words - bytes + 4] = 2; /* valid teleport target, wrong label */
            assert(md_open(&input, bytes, n));
        } else if (!strcmp(mode, "duplicate")) {
            memcpy(bytes + (input.rows - bytes) + 20, input.rows + 10, 2);
            bytes[input.words - bytes + 8] = 0;
            assert(md_open(&input, bytes, n));
        }
        unsigned offset = 0;
        do {
            assert(pending && start == offset && !mdsl_view());
            unsigned len = n - start < cap ? n - start : cap;
            unsigned total = n;
            if (!strcmp(mode, "oversize")) total = MD_MAX_BYTES + 1;
            if (!strcmp(mode, "drift") && start) ++total;
            if (!strcmp(mode, "stalled")) len = 0;
            if (!strcmp(mode, "overread")) len = cap + 1;
            reply((OlFsResult){.ok = true, .data = bytes + start, .len = len, .total = total});
            offset += len;
            assert(!mdsl_tick(ctrl, true));
        } while (pending && offset && offset < n);
    }
    memset(bytes, 0, sizeof bytes); /* callback storage has expired */
    assert(!mdsl_tick(ctrl, true) && !pending);
    assert(mdsl_view() && mdsl_view()->row_count == rows);
    assert(ctrl[0x1b4 / 4] == code && ctrl[0x1b8 / 4] == rows && ctrl[0x1bc / 4] == source);
    md_page page;
    assert(md_page_at(mdsl_view(), 0, &page) && !strcmp(page.name, "Main Menu"));
    if (rows == 930 && code == 0x60) dispatch_release();
    if (rows == 3) assert(mdsl_run(MDSL_BASE, 0) && g_page == MDSL_BASE + 1 &&
                          mdsl_run(g_page, 0) && g_tpReq == 11);
    printf("MDSL: %s -> code=%#x source=%u rows=%u\n", mode, code, source, rows);
    return 0;
}
#endif
