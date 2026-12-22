/* Run each input in a fresh process, like one menu installation. */
#include "mdsl_runtime.h"
#include "menu_presentation.h"
#include "menu_confirm.h"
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
#include "bodyguard_more.h"
#include "chaos_more.h"
#include "fun_extra.h"
#include "playermodel_effects.h"
#include "playermodel_menu.h"
#include "teleport_rest_menu.h"
#include "vehsub_menu.h"
#include "viceonline_menu.h"
#include "xml_slots_effects.h"
#include "self_effects.h"
#include "self_possess.h"
#include "fun_vehicle.h"
#include "particles_menu.h"
#include "settings.h"
#include "savedloc.h"
#include "community_presets_menu.h"
#include "community_favorites_menu.h"
#include "community_favorites_flow.h"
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
bool ol_fs_list(const char *path, OlFsDone done, void *ctx)
{
    (void)path; (void)done; (void)ctx; assert(0); return false;
}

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
int32_t g_vWash, g_vsDelete, g_vsIdx = -1;
uintptr_t g_vsReq;
int32_t g_statsPoints = -1, g_maxVisible = 18;
const WeatherRow kWeather[14] = {[9] = {.hash = 12345}};
static int guards, ipl, interior;
int32_t g_frame, g_pv[7], g_mdlIdx;
volatile int32_t g_mdlReq;
uint32_t g_sndQueue[4], g_sndDue[4];
ModelState g_mdl;
PmFxState g_pmFx;
static int source, result, callbacks, keyboard_busy;
static MenuItem current;
int bodyguard_extra_keyboard_busy(void) { return keyboard_busy; }
int spooner_browser_keyboard_busy(void) { return 0; }
int bodyguard_more_keyboard_busy(void) { return 0; }
int32_t g_ui_active;
int weapon_give_keyboard_busy(void) { return 0; }
int viceonline_osk_busy(void) { return 0; }
bool debug_search_busy(void) { return false; }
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
static int browsers, reloads, fav_reloads, location_busy, extra;
char g_settings_status[64] = "Saved";
static MenuItem status = {.type = 5, .label = "Status", .text = g_settings_status};
static MenuItem reload = {.action = 203, .label = "Reload folder"};
bool savedloc_osk_busy(void) { return location_busy; }
int savedloc_reload(void) { return ++reloads == 1; }
bool community_favorites_flow_reload(void) { return ++fav_reloads == 1; }
static MenuItem club = {.type = 1, .page = 13, .arg = 1, .label = "Nightclubs"};
static MenuItem save = {.action = 6, .label = "Save current position"};
int pad_enter(const MenuItem *item, int p, int r)
{
    if (item->page == 41) {
        assert(item->type == 1 && p == 564 && ((r == 3 && item->arg == 114) || (r == 6 && item->arg == 115)));
        ++callbacks;
        return !refuse_entry;
    }
    if (item->page >= 47 && item->page <= 52) {
        assert(item->type == 1 && !item->arg && !item->action && !r && g_depth < 8);
        assert((p == 576 && item->page == 47) || (p == 551 && item->page == 50) ||
               (p == 575 && item->page == 51) || (p == 577 && item->page == 52));
        ++browsers;
        return !refuse_entry;
    }
    assert(item->type == 1 && item->page == 13 && item->arg == 1);
    assert(p == MDSL_BASE + 81 && r == 3 && g_depth < 8);
    ++enters;
    return !refuse_entry;
}
#define UNEXPECTED(type, fn) type fn(int32_t page, uint8_t action, int32_t arg) { \
    (void)page; (void)action; (void)arg; assert(0 && #fn); return 0; }
UNEXPECTED(int, bodyguard_extra_post)
static int received(const char *adapter, int page, int action, int arg)
{
    assert(page == source && action == current.action && arg == current.arg);
    assert(!strcmp(adapter, page == 61 ? "chaos_more_action" : page == 63 ? "fun_extra_action" :
                   page == 45 ? "teleport_rest_menu_action" : page == 186 ? "xml_slots_effects_action" :
                   page == 75 ? "spooner_effects_action" : page == 89 ? "self_possess_action" :
                   page == 131 && arg == 534 ? "fun_vehicle_action" :
                   page == 84 ? "self_effects_request" : page == 133 || page == 131 ? "vehsub_menu_action" :
                   page == 143 ? "viceonline_menu_enqueue" : page == 70 ? "bodyguard_effects_post" :
                   page == 65 || page == 136 || page == 137 ? "playermodel_effects_action" : "bodyguard_more_post"));
    ++callbacks;
    return result;
}
#define RECORD(type, fn) type fn(int32_t page, uint8_t action, int32_t arg) { \
    return received(#fn, page, action, arg); }
RECORD(int, bodyguard_more_post)
RECORD(int, chaos_more_action)
RECORD(int, fun_extra_action)
RECORD(int, self_effects_request)
RECORD(int, playermodel_effects_action)
RECORD(int, xml_slots_effects_action)
RECORD(int, viceonline_menu_enqueue)
RECORD(bool, teleport_rest_menu_action)
RECORD(bool, vehsub_menu_action)
bool playermodel_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    assert(page == source && action == current.action && arg == current.arg && page != 65);
    return true;
}
UNEXPECTED(int, spooner_browser_action)
RECORD(int, spooner_effects_action)
RECORD(int, self_possess_action)
RECORD(int, fun_vehicle_action)
UNEXPECTED(int, spooner_trailer_action)
static int parts_calls, repairs;
int vehsub_parts_post(int32_t page, uint8_t action, int32_t arg)
{
    assert(page == 131 && action == 58 && arg == 514);
    return ++parts_calls == 1 ? -1 : 1;
}
bool vehx_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    if (action == 32) {
        assert(page == 123 && !arg);
        ++callbacks;
        return result;
    }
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
    if (source && page == source) return 1;
    if (page == WEAPON_MENU_PAGE) return weapon_menu_count(page);
    if (page == 46 || page == 50) return 1;
    if (page == 47) return 2 + extra;
    if (page == 51 || page == 52) return community_presets_menu_count(page);
    if (page == 11) return 3 + duplicate;
    if (page == 37 || page == 123 || page == 131) return 1;
    return page == 79 ? 2 : page == 97;
}
int get_item(int page, int i, MenuItem *out, char *label)
{
    if (mdsl_page(page)) return mdsl_item(page, i, out);
    if (camera_menu_page(page)) return camera_menu_item(page, i, out, label);
    assert(i >= 0 && i < page_items(page));
    if (source && page == source) { *out = current; return 1; }
    if (page == WEAPON_MENU_PAGE) return weapon_menu_item(page, i, out, label);
    if (page == 46) { *out = status; return 1; }
    if (page == 47) {
        *out = i ? reload : (MenuItem){.action = 206, .label = "Save current location"};
        return 1;
    }
    if (page == 50) { *out = (MenuItem){.action = 209, .label = "Reload folder"}; return 1; }
    if (page == 51 || page == 52) return community_presets_menu_item(page, i, out, label);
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
int bodyguard_effects_post(int32_t page, uint8_t action, int32_t arg)
{
    if (page == 70) return received("bodyguard_effects_post", page, action, arg);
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

static void additional_routes(void)
{
    static const struct { int page, row, owner, action, arg; } jobs[] = {
        {515,0,65,50,2}, {516,24,67,53,3}, {518,27,66,53,6}, {521,6,61,45,2},
        {535,0,186,51,4}, {535,5,186,51,3}, {541,3,63,45,15}, {554,1,45,55,8},
        {561,0,137,52,3}, {567,1,136,50,2}, {567,11,136,53,1}, {568,0,72,58,2065},
        {579,2,84,43,1}, {584,7,70,58,2049}, {589,3,133,30,1}, {602,0,69,74,2},
        {560,2,71,58,2063}, {568,2,72,58,2067}, {574,1,75,222,13}, {574,3,75,222,5},
        {584,5,70,58,2059}, {584,6,70,58,2060}, {601,18,123,32,0},
        {602,1,69,74,1}, {602,3,69,74,3}, {603,0,143,57,103}, {603,1,143,57,106}
    };
    int parent = g_page;
    MenuItem item;
    for (unsigned i = 0; i < sizeof jobs / sizeof *jobs; ++i) {
        int p = jobs[i].page, r = jobs[i].row;
        source = jobs[i].owner;
        md_row descriptor;
        assert(md_row_at(mdsl_view(), p - MDSL_BASE, r, &descriptor));
        current = (MenuItem){.label = descriptor.key, .action = jobs[i].action, .arg = jobs[i].arg};
        callbacks = result = 0;
        assert(mdsl_item(p, r, &item) && item.action == MD_OWNER_ACTION);
        assert(ol_bulk_delete(p, r, &item) == (p == 574 && (r == 1 || r == 3)));
        ++current.arg;
        assert(!mdsl_run(p, r) && !callbacks);
        --current.arg;
        if (current.action == 53) {
            keyboard_busy = 1;
            assert(!mdsl_run(p, r) && !callbacks);
            keyboard_busy = 0;
        }
        assert(!mdsl_run(p, r) && callbacks == 1);
        result = 1;
        assert(mdsl_run(p, r) && callbacks == 2 && g_page == parent);
    }
    source = 130;
    current = (MenuItem){.type = 1, .page = 41, .arg = 114, .label = "Paint types (pearl, flake)"};
    assert(mdsl_run(564, 3));
    current.arg = 115;
    current.label = "Respray colours (by name)";
    assert(mdsl_run(564, 6));
    current.arg = 116;
    assert(!mdsl_run(564, 6) && !mdsl_run(564, 0) && callbacks == 4);
    source = 65;
    current = (MenuItem){.action = 16, .arg = 618, .label = "Ufo Abduction Cattle"};
    g_mdlReq = 1;
    assert(!mdsl_run(515, 4) && !g_mdlIdx && g_mdlReq == 1);
    g_mdlReq = 0;
    assert(mdsl_run(515, 4) && g_mdlIdx == 618 && g_mdlReq == 2);
    source = 4;
    current = (MenuItem){.action = 3, .label = "Action (plays a sound)"};
    assert(mdsl_run(572, 0) && g_sndQueue[0] == 0x45021b6f);
    current = (MenuItem){.action = 4, .label = "Reset preview values"};
    const int32_t defaults[] = {0, 1, 50, 25, 0, 1, 0};
    memset(g_pv, 1, sizeof g_pv);
    assert(mdsl_run(572, 4) && !memcmp(g_pv, defaults, sizeof defaults));
    source = 0;
    assert(!weapon_menu_try_action(41, 7) && !weapon_menu_try_action(53, 1) && !weapon_menu_take());
    assert(mdsl_run(608, 10) && !mdsl_run(608, 12) && weapon_menu_take() == WEAPON_REQ_MAX_AMMO);
    assert(mdsl_run(608, 12) && weapon_menu_take() == WEAPON_REQ_REFILL_CLIP);
    assert(mdsl_run(608, 13) && weapon_menu_take() == WEAPON_REQ_TYPE_NAME);
    assert(!mdsl_run(608, 6) && !weapon_menu_take()); /* browse-only */
}

static void reviewed_routes(void)
{
    static const struct { int page, row, owner, action, arg; } jobs[] = {
        {570,4,89,50,1}, {570,6,89,50,2}, {600,4,131,58,533}, {600,12,131,58,534}
    };
    int parent = g_page;
    for (unsigned i = 0; i < sizeof jobs / sizeof *jobs; ++i) {
        int p = jobs[i].page, r = jobs[i].row;
        md_row descriptor;
        assert(md_row_at(mdsl_view(), p - MDSL_BASE, r, &descriptor));
        source = jobs[i].owner;
        current = (MenuItem){.label = descriptor.key, .action = jobs[i].action, .arg = jobs[i].arg};
        callbacks = 0;
        if (current.arg == 533) {
            g_vsIdx = 1;
            assert(!mdsl_run(p, r));
            g_vsIdx = -1;
            g_vsReq = 123;
            assert(!mdsl_run(p, r) && g_vsReq == 123);
            g_vsReq = 0;
        }
        assert(mdsl_run(p, r) && !mdsl_run(p, r) && !callbacks);
        ++current.arg; /* revalidate on the consuming tick too */
        assert(!mdsl_tick(ctrl, true) && !callbacks);
        --current.arg;
        assert(mdsl_run(p, r) && !callbacks);
        assert(!mdsl_tick(ctrl, true) && callbacks == 1 && g_page == parent);
        assert(!mdsl_tick(ctrl, true) && callbacks == 1);
    }
    MenuItem item;
    source = 67;
    current = (MenuItem){.type = 5, .arg = 6, .label = "Animals (4276)", .text = "v0.6 p70 not ported"};
    assert(mdsl_item(516, 1, &item) && item.type == 5 && !strcmp(item.text, current.text));
    assert(!mdsl_run(516, 1) && !mdsl_set(516, 1, 1));
    current.text = "changed";
    assert(mdsl_item(516, 1, &item) && item.type == MENU_ITEM_BROWSE);
    source = 0;
    const int aliases[] = {8, 6, 10, 11};
    for (int i = 0; i < 4; ++i) {
        assert(mdsl_item(599, aliases[i], &item) && item.type == 2 && item.value == kPostFx[i + 5].value);
        assert(!mdsl_run(599, aliases[i]) && !mdsl_set(599, aliases[i], 2));
        assert(mdsl_set(599, aliases[i], 1) && *item.value == 1);
        assert(mdsl_set(599, aliases[i], 0) && !*item.value);
    }
}

static void browser_routes(void)
{
    MenuItem item;
    int parent = g_page;
    assert(mdsl_item(580, 7, &item) && item.type == 5 && !strcmp(item.label, "Saved settings"));
    assert(item.text == g_settings_status && !mdsl_run(580, 7) && !mdsl_set(580, 7, 0));
    status.text = "untrusted";
    assert(mdsl_item(580, 7, &item) && item.type == MENU_ITEM_BROWSE);
    status.text = g_settings_status;
    assert(mdsl_item(576, 0, &item) && item.action == MD_OWNER_BROWSER);
    reload.action = 202; /* a file selection must never act as the anchor */
    assert(!mdsl_run(576, 0) && !mdsl_run(576, 1) && !reloads);
    reload.action = 203;
    extra = 1;
    assert(mdsl_item(576, 0, &item) && item.type == MENU_ITEM_BROWSE && !mdsl_run(576, 0));
    extra = 0;
    g_depth = 8;
    assert(!mdsl_run(576, 0) && !browsers);
    g_depth = 0;
    assert(strstr(rpc("\"menu_run\"", "{\"page\":576,\"row\":0}"), "ran action=16"));
    assert(mdsl_run(551, 0) && mdsl_run(575, 0) && mdsl_run(577, 0));
    assert(browsers == 4 && !reloads && !fav_reloads);
    assert(mdsl_run(576, 1) && !mdsl_run(576, 1));
    assert(mdsl_run(551, 1) && !mdsl_run(551, 1));
    /* Real independent preset queues reject busy without switching pages. */
    assert(mdsl_run(575, 1) && !mdsl_run(575, 1));
    assert(mdsl_run(577, 1) && !mdsl_run(577, 1));
    assert(g_page == parent && g_tpReq == 6 && !mdsl_run(576, 2));
    g_tpReq = 0;
    location_busy = 1;
    assert(!mdsl_run(576, 2) && !g_tpReq);
    location_busy = 0;
    assert(mdsl_run(576, 2) && g_tpReq == 106);
}

static void notices(void)
{
    const md_menu *view = mdsl_view();
    int disabled = 0, browse = 0;
    int parent = g_page, depth = g_depth;
    for (unsigned i = 0; i < view->page_count; ++i) {
        md_page p;
        assert(md_page_at(view, i, &p));
        for (int j = 0; j < p.count; ++j) {
            md_row r;
            MenuItem item;
            int page = MDSL_BASE + (int)i;
            assert(md_row_at(view, i, j, &r));
            if (r.op != MD_DISABLED && r.op != MD_VIEW_ONLY) continue;
            assert(!r.argc && mdsl_item(page, j, &item) && item.type == 5);
            assert(!item.action && !item.page && !item.value && !strcmp(item.label, r.key));
            assert(item.text && *item.text);
            if (r.op == MD_VIEW_ONLY) {
                assert(!strcmp(item.text, "Browse only"));
                ++browse;
            } else {
                assert(strcmp(item.text, "Browse only"));
                ++disabled;
            }
            assert(!mdsl_run(page, j) && !mdsl_step(page, j, 1) && !mdsl_set(page, j, 0));
        }
    }
    assert(disabled == 103 && browse == 3 && parent == g_page && depth == g_depth);
    assert(strstr(rpc("\"menu_run\"", "{\"page\":608,\"row\":6}"), "row is not runnable"));
    assert(strstr(rpc("\"menu_set\"", "{\"page\":564,\"row\":0,\"value\":1}"), "row has no value"));
}

/* Traverse the installed UI, not just the offline graph. One stack slot is
 * already occupied by the static root. Every tail link must preserve Back. */
static void walk_navigation(int expected_links)
{
    const md_menu *view = mdsl_view();
    int queue[256] = {0}, depth[256] = {1}, tail = 1, links = 0;
    for (int head = 0; head < tail; ++head) {
        int p = queue[head], page = MDSL_BASE + p;
        md_page wire;
        MenuItem item;
        assert(md_page_at(view, p, &wire));
        int count = mdsl_count(page);
        assert(count >= wire.count && !mdsl_item(page, count, &item) && !mdsl_run(page, count));
        for (int j = 0; j < count; ++j) {
            assert(mdsl_item(page, j, &item));
            assert(ol_menu_link(page, &item) == (item.type == 0 &&
                (item.action == MD_SUBMENU || item.action == MD_OWNER_LINK || item.action == MD_OWNER_BROWSER)));
            if (j >= wire.count) {
                ++links;
                assert(!item.type && item.action == MD_SUBMENU && item.arg == j);
                assert(!mdsl_step(page, j, 1) && !mdsl_set(page, j, 0));
                g_depth = 8;
                assert(!mdsl_run(page, j) && g_depth == 8);
            }
            if (item.type || item.action != MD_SUBMENU) continue;
            g_depth = depth[p];
            assert(mdsl_run(page, j) && g_depth == depth[p] + 1);
            assert(g_stackPage[depth[p]] == page && g_stackSel[depth[p]] == j);
            int target = g_page - MDSL_BASE;
            assert(target >= 0 && target < view->page_count);
            /* Opening a mixed page must not land on a read-only notice. */
            int first = 0;
            MenuItem entry;
            while (mdsl_item(g_page, first, &entry) && entry.type == 5) ++first;
            assert(g_sel == (first == mdsl_count(g_page) ? 0 : first));
            if (j >= wire.count) assert(!strcmp(item.label, mdsl_title(g_page)));
            if (!depth[target]) {
                queue[tail++] = target;
                depth[target] = g_depth;
            }
        }
    }
    assert(tail == view->page_count && links == expected_links);
    g_depth = 0;
    printf("Navigation: reached %d pages, %d supplemental links\n", tail, links);
}

static void dispatch_release(void)
{
    const int base = MDSL_BASE;
    MenuItem item;
    assert(!mdsl_count(base - 1) && !mdsl_count(base + 101));
    assert(mdsl_count(base) == 21 && !strcmp(mdsl_title(base), "Main Menu"));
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
    assert(mdsl_run(base + 31, 1) && weapon_menu_take() == WEAPON_REQ_GIVE_PARACHUTE);
    assert(mdsl_run(base + 6, 8) && guards == 1);
    assert(mdsl_run(base + 84, 11) && g_tmReq == 20);
    assert(mdsl_run(base + 97, 8) && g_wxReq == 1);
    assert(mdsl_run(base + 97, 10) && g_wxReq == 12345);
    assert(mdsl_run(base + 45, 7) && g_nfReq == 4);
    assert(mdsl_run(base + 28, 13) && ipl == 1);
    assert(mdsl_run(base + 30, 0) && interior == 1);
    assert(mdsl_run(base + 34, 0) && mdsl_tick(ctrl, true));
    assert(!mdsl_tick(ctrl, true) && (ctrl[0x1c0 / 4] & 0xffff) == 0x630a);
    assert(mdsl_item(base + 34, 2, &item) && item.action == MD_RUN_SCRIPT);
    mdsl_display(base + 34, 2, &item);
    assert(item.type == 5 && !strcmp(item.text, "Not supported"));
    assert(!mdsl_run(base + 34, 2));
    assert(!mdsl_tick(ctrl, false) && (ctrl[0x1c0 / 4] & 0xffff) == 0x620a);
    assert(mdsl_item(base + 34, 0, &item) && item.type == MENU_ITEM_BROWSE);
    mdsl_display(base + 34, 0, &item);
    assert(item.type == 5 && !strcmp(item.label, "Refresh list") && !strcmp(item.text, "Scripts not ready"));
    assert(!mdsl_run(base + 34, 0) && !mdsl_tick(ctrl, true));
    assert(mdsl_item(base + 34, 0, &item));
    mdsl_display(base + 34, 0, &item);
    assert(!item.type && item.action == MD_RUN_SCRIPT);
    assert(!mdsl_run(base - 1, 0));
    owner_routes();
    browser_routes();
    additional_routes();
    reviewed_routes();
    notices();
    assert(!mdsl_item(base, -1, &item) && !mdsl_item(base, 21, &item));
    walk_navigation(9);
    assert(strstr(rpc("\"menu_run\"", "{\"page\":512,\"row\":20}"), "ran action=1"));
    assert(g_page == base + 18 && !strcmp(mdsl_title(g_page), "Fun Menu"));
    assert(strstr(rpc("\"menu_page\"", "{\"page\":523}"), "title=Consumables Menu count=7"));
    assert(strstr(rpc("\"menu_set\"", "{\"page\":523,\"row\":0,\"value\":7}"), "value=7"));
    assert(g_consAmount == 7);
    assert(strstr(rpc("\"menu_run\"", "{\"page\":529,\"row\":1}"), "ran action=6"));
    assert(consumables_menu_take(&what, &amount) && what == 17 && amount == 7);
    assert(strstr(rpc("\"menu_run\"", "{\"page\":546,\"row\":2}"), "isError"));
    puts("MDSL: 19 opcodes, MCP, camera reset, consumable handoff, guards and script stub checked");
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
    MenuItem root = {.action = MDSL_OPEN, .label = "Menu DSL"};
    mdsl_display(0, 20, &root);
    assert(root.type == 5 && !strcmp(root.text, "Not ready"));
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
        else if (!strcmp(mode, "notice-spoof")) {
            unsigned i = 0;
            while (i < input.row_count && input.rows[i * 10 + 6] != MD_DISABLED) ++i;
            assert(i < input.row_count);
            bytes[input.rows - bytes + i * 10 + 6] = MD_TOGGLE;
            assert(md_open(&input, bytes, n)); /* well-formed, never authorized */
        } else if (!strcmp(mode, "owner-spoof")) {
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
    if (rows == 4) {
        walk_navigation(2);
        assert(mdsl_count(MDSL_BASE + 2) == 2); /* no Hotkeys in this subset */
        assert(mdsl_run(MDSL_BASE + 2, 1) && g_page == MDSL_BASE + 1);
        assert(mdsl_run(MDSL_BASE, 1) && g_page == MDSL_BASE + 3);
    }
    if (rows == 3) assert(mdsl_count(MDSL_BASE) == 1 && mdsl_run(MDSL_BASE, 0) && g_page == MDSL_BASE + 1 &&
                          mdsl_run(g_page, 0) && g_tpReq == 11);
    printf("MDSL: %s -> code=%#x source=%u rows=%u\n", mode, code, source, rows);
    return 0;
}
#endif
