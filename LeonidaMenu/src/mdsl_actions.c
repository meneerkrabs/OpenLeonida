/* Data pages route only to existing menu controls or typed request owners.
 * No page number, value pointer, action ID or script path comes from the file. */
#include "mdsl_runtime.h"
#ifdef OL_MDSL
#include "globals.h"
#include "community_favorites_flow.h"
#include "community_presets_menu.h"
#include "savedloc.h"
#include "items.h"
#include "pad.h"
#include "tables.h"
#include "bodyguard_effects.h"
#include "bodyguard_menu.h"
#include "consumables_effects.h"
#include "consumables_menu.h"
#include "ipl_menu.h"
#include "weapon_menu.h"
#include "world_rest_menu.h"
#include "bodyguard_extra.h"
#include "bodyguard_more.h"
#include "chaos_more.h"
#include "debug_menu.h"
#include "fun_extra.h"
#include "fun_menu.h"
#include "playermodel_effects.h"
#include "playermodel_menu.h"
#include "runtime.h"
#include "teleport_rest_menu.h"
#include "vehsub_menu.h"
#include "viceonline_menu.h"
#include "weapon_give.h"
#include "xml_slots_effects.h"
#include "camera_menu.h"
#include "particles_menu.h"
#include "self_effects.h"
#include "self_possess.h"
#include "fun_vehicle.h"
#include "settings.h"
#include "settings_hotkeys_menu.h"
#include "spooner_browser.h"
#include "spooner_effects.h"
#include "spooner_trailer.h"
#include "vehsub_parts.h"
#include "vehx_menu.h"
#include "wanted_menu.h"

#ifdef OL_PANDAMART
#include "shop.h"
#endif
static unsigned scripts, refresh_pending, event;

/* Owners without a pad-safe request API run on the script tick. Only a
 * pointer into the immutable compiled allowlist crosses threads. */
static const mdsl_binding *pending;

static bool slot_free(const mdsl_binding *b)
{
    return b->adapter != MD_BIND_CLONE_CAR ||
           (g_vsIdx == -1 && !*(volatile uintptr_t *)&g_vsReq);
}

static void drain_owner(void)
{
    const mdsl_binding *b = __atomic_exchange_n(&pending, NULL, __ATOMIC_ACQ_REL);
    if (!b) return;
    md_row row = {.op = MD_OWNER_ACTION, .page = b->page, .key = b->key};
    if (mdsl_resolve(&row, NULL) != b || !slot_free(b)) return;
    switch (b->adapter) {
    case MD_BIND_POSSESS: (void)self_possess_action(b->owner, b->action, b->arg); break;
    case MD_BIND_CLONE_CAR: (void)vehsub_menu_action(b->owner, b->action, b->arg); break;
    case MD_BIND_LAST_CAR: (void)fun_vehicle_action(b->owner, b->action, b->arg); break;
    default: break;
    }
}

uint32_t mdsl_action_tick(bool scripts_ready, bool *refresh)
{
    drain_owner();
    *refresh = scripts_ready && __atomic_exchange_n(&refresh_pending, 0, __ATOMIC_ACQ_REL);
    unsigned enabled = scripts_ready && !*refresh;
    if (__atomic_exchange_n(&scripts, enabled, __ATOMIC_ACQ_REL) != enabled && mdsl_page(g_page))
        ++g_rev; /* refresh every script row, not just the current selection */
    return __atomic_load_n(&event, __ATOMIC_ACQUIRE);
}

static md_env environment(void)
{
    /* The installed allowlist uses only ALWAYS and SCRIPTS_ENABLED. */
    return (md_env){0, __atomic_load_n(&scripts, __ATOMIC_ACQUIRE)};
}

const char *mdsl_title(int page)
{
    md_page p;
    return md_page_at(mdsl_view(), (unsigned)page - MDSL_BASE, &p) ? p.name : "Menu DSL";
}

static int equal(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

/* State owners, not arbitrary page IDs. Search the real, bounded page so
 * row insertion, a renamed control or a duplicate never retargets a write.
 * Omit patch controls and rows with secondary activation semantics. */
static const struct { const char *name; uint8_t page; } owners[] = {
    {"Preview",4}, {"Sub Menu",5}, {"Teleport Menu",11}, {"World Menu",29},
    {"Weather Menu",30}, {"Time Menu",32}, {"Water Menu",36}, {"Vehicle Menu",37},
    {"Movement & height",45}, {"Settings",46}, {"Fun Menu",60}, {"Chaos & zombies",61},
    {"Nearby peds & vehicles",62}, {"Insanity",63}, {"World & sky",64}, {"Alien & UFO",65},
    {"Bodyguard Menu",66}, {"Animations Menu",67}, {"Face, scenarios, voice",68},
    {"Vehicle convoy",69}, {"Spawn and attackers",70}, {"Other peds",71}, {"Player actions",72},
    {"Spooner / Extras",76}, {"Spooner / Settings",77}, {"Consumables Menu",79},
    {"Self Menu",84}, {"Health & body",85}, {"Movement",86}, {"Abilities",87},
    {"Stealth & invisibility",88}, {"Possess, clone, forcefield",89}, {"Weapon Menu",90},
    {"Inventory",91}, {"Aimbot",92}, {"Bullets",93}, {"Fun guns",94}, {"Gun modes and aim",95},
    {"Wanted Level Menu",96}, {"Stats Menu",97}, {"View & Camera",98}, {"Camera",99},
    {"Screen Effects",100}, {"Effects Menu",101}, {"Body, look, sound",111},
    {"Walk on water / air, flight",112}, {"Particles Menu",115}, {"More particles",116},
    {"Game Mods Menu",117}, {"Vehicle Menu",123}, {"Paint",130}, {"Vehicle / Extras",131},
    {"Spawn Options Menu",132}, {"Stance & wheels",133}, {"Funny car",134},
    {"Player Model Menu",136}, {"Outfit presets",137}, {"Soft swap (the story keeps working)",138},
    {"Clear area",149}, {"Traffic",150}, {"Ped god mode",151}, {"Interiors",152},
    {"Teleport to vehicles",159}, {"ESP",165}, {"Misc Menu",166}, {"Layout",171},
    {"Hotkeys",172}, {"Navigation",177}, {"Garage slot",186}, {"Outfit slot",187}
};

static int control(const md_row *r, MenuItem *out)
{
    if (r->op == MD_TOGGLE && equal(r->page, "VI-Patches Menu"))
        return mdsl_resolve(r, out) != NULL; /* Screen Effects aliases only */
    const int type = r->op == MD_SET_STAT ? 3 : r->op;
    int found = 0;
    for (unsigned i = 0; i < sizeof owners / sizeof *owners; ++i) {
        if (!equal(owners[i].name, r->page)) continue;
        int page = owners[i].page, count = page_items(page);
        if (count < 0 || count > 256) return 0;
        for (int j = 0; j < count; ++j) {
            char label[256];
            MenuItem item;
            if (!get_item(page, j, &item, label) || !equal(item.label, r->key)) continue;
            if (found || item.type != type || !item.value || item.action) return 0;
            if (type == 2 && (unsigned)*item.value > 1) return 0;
            if (type == 3 && (item.max < item.min || item.step < 1)) return 0;
            if (type == 4 && (!item.names || item.max < 0 || (unsigned)*item.value > (unsigned)item.max)) return 0;
            *out = item;
            out->label = r->key;
            out->text = NULL;
            found = 1;
        }
    }
    return found;
}

static int stateful(unsigned op)
{
    return op == MD_TOGGLE || op == MD_SLIDER || op == MD_CHOICE || op == MD_SET_STAT;
}

/* A notice has no live binding. Keep reason text outside the wire image. */
static const char *notice(const md_row *row)
{
    static const struct { const char *page, *key, *reason; uint8_t op; } notices[] = {
#define MD_NOTICE(op, page, key, reason) {page, key, reason, MD_##op},
#define MD_REFUSAL(page, key, evidence, reason) MD_NOTICE(DISABLED, page, key, reason)
#include "mdsl_notices.inc"
#undef MD_REFUSAL
#undef MD_NOTICE
    };
    for (unsigned i = 0; i < sizeof notices / sizeof *notices; ++i)
        if (row->op == notices[i].op && equal(row->page, notices[i].page) && equal(row->key, notices[i].key))
            return notices[i].reason;
    return "Unavailable";
}

#ifdef OL_PANDAMART
static int shop_status(const md_row *r)
{
    return r->op == MD_OWNER_STATUS && equal(r->page, "Lua/Luau Plugins Menu") &&
           equal(r->key, "PandaMart status");
}

static int shop_action(const md_row *r)
{
    return r->op == MD_RUN_SCRIPT && !r->args[0] && equal(r->page, "Lua/Luau Plugins Menu") &&
           equal(r->key, "PandaMart (test)");
}

/* A reordered/subset definition must not allow a blind checkout. */
static int shop_ready(unsigned index, unsigned row)
{
    md_row status;
    return pm_available() && md_row_at(mdsl_view(), index, row + 1, &status) && shop_status(&status);
}
#endif

/* Keep unavailable labels recognizable without changing pad focus, RPC
 * metadata or the guards in dispatch(). The renderer owns this copy. */
void mdsl_display(int page, int row, MenuItem *item)
{
    if (!page && !item->type && item->action == MDSL_OPEN && !mdsl_view()) {
        *item = (MenuItem){.type = 5, .label = item->label, .text = "Not ready"};
        return;
    }
    if (!mdsl_page(page)) return;
#ifdef OL_PANDAMART
    /* Give long quotes the whole row, including balance and ownership. */
    if (item->type == 5 && item->text == pm_status()) {
        unsigned n = 0;
        while (n <= 22 && item->text[n]) ++n;
        if (n > 22) item->label = "";
    }
#endif
    if (item->type != MENU_ITEM_BROWSE && (item->type || item->action != MD_RUN_SCRIPT)) return;
    md_row r;
    if (!md_row_at(mdsl_view(), page - MDSL_BASE, row, &r)) return;
    if (item->type == MENU_ITEM_BROWSE) {
        *item = (MenuItem){.type = 5, .label = r.key,
                           .text = r.when == MD_SCRIPTS_ENABLED ? "Scripts not ready" : "Unavailable"};
        return;
    }
#ifdef OL_PANDAMART
    if (shop_action(&r)) {
        const char *heading = pm_heading();
        if (heading) item->label = heading; /* display only: preserve the action and RPC key */
        return;
    }
#endif
    if (r.args[0] != 3) /* command() accepts Refresh list only */
        *item = (MenuItem){.type = 5, .label = r.key, .text = "Not supported"};
}

int mdsl_item(int page, int row, MenuItem *out)
{
    md_row r;
    unsigned index = (unsigned)page - MDSL_BASE;
    if (!out || (!md_row_at(mdsl_view(), index, row, &r) && !mdsl_shortcut(index, row, &r))) return 0;
    *out = (MenuItem){.type = MENU_ITEM_BROWSE, .label = r.key};
#ifdef OL_PANDAMART
    if (shop_status(&r) || (shop_action(&r) &&
        (!md_visible(&r, environment()) || !shop_ready(index, row)))) {
        *out = (MenuItem){.type = 5, .label = r.key,
                           .text = shop_status(&r) && pm_available() ? pm_status() : "Unavailable"};
        return 1;
    }
#endif
    if (!md_visible(&r, environment())) { out->label = "(unavailable)"; return 1; }
    if (!r.op) return 1;
    if (r.op == MD_DISABLED || r.op == MD_VIEW_ONLY) {
        *out = (MenuItem){.type = 5, .label = r.key, .text = notice(&r)};
        return 1;
    }
    if (r.op == MD_OWNER_STATUS) {
        (void)mdsl_resolve(&r, out);
        return 1;
    }
    if ((r.op == MD_OWNER_ACTION || r.op == MD_OWNER_LINK || r.op == MD_OWNER_BROWSER) &&
        !mdsl_resolve(&r, NULL)) return 1;
    if (stateful(r.op)) {
        MenuItem bound;
        if (control(&r, &bound)) *out = bound;
        return 1;
    }
    *out = (MenuItem){.action = r.op, .arg = row, .label = r.key};
    return 1;
}

static int enter(int parent, int row, int target)
{
    if ((unsigned)g_depth >= 8) return 0;
    int count = mdsl_count(target);
    if (!count) return 0;
    /* Match pad navigation: skip notices on entry. An information-only
     * page still opens at the top so its reasons can be read. */
    int first = 0;
    MenuItem item;
    while (first < count && mdsl_item(target, first, &item) && item.type == 5) ++first;
    g_stackPage[g_depth] = parent;
    g_stackSel[g_depth++] = row;
    go(target, first == count ? 0 : first);
    return 1;
}

int mdsl_enter(int parent, int row) { return enter(parent, row, MDSL_BASE); }

enum operation { RUN, STEP, SET };
typedef struct { int page, row, value; enum operation mode; unsigned code; } Request;

static int navigate(void *ctx, const md_row *r)
{
    Request *q = ctx;
    return enter(q->page, q->row, MDSL_BASE + (int)r->args[0]);
}

static int edit_control(void *ctx, const md_row *r)
{
    Request *q = ctx;
    MenuItem item;
    if (!control(r, &item)) { q->code = 0x62; return 0; }
    if (q->mode == STEP) {
        if (q->value != -1 && q->value != 1) return 0;
        if (item.type == 3 && (q->value < 0 ? *item.value <= item.min : *item.value >= item.max)) return 0;
        change(&item, q->value);
    } else {
        int lo = item.type == 3 ? item.min : 0, hi = item.type == 2 ? 1 : item.max;
        if (q->value < lo || q->value > hi) return 0;
        *item.value = q->value;
        if (item.value == &g_maxVisible) go(g_page, g_sel);
        ++g_valRev;
    }
    return 1;
}

/* Do not overwrite another pending request with a new one-shot command. */
static int post(int32_t *slot, int32_t value)
{
    int32_t empty = 0;
    return __atomic_compare_exchange_n(slot, &empty, value, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

/* Typed commands ask the menu for input; no text can come from the blob.
 * Do not disturb another keyboard owner or its pending weapon request. */
static int keyboard_free(void)
{
    return !g_ui_active && !savedloc_osk_busy() && !debug_search_busy() && !viceonline_osk_busy() &&
           !g_pmFx.typing && !bodyguard_extra_keyboard_busy() && !bodyguard_more_keyboard_busy() &&
           !spooner_browser_keyboard_busy() && !weapon_give_keyboard_busy() &&
           g_weapon.request != WEAPON_REQ_TYPE_NAME;
}

#ifdef OL_PANDAMART
bool mdsl_shop_focus(int page, int row)
{
    return g_open && g_page == page && g_sel == row && keyboard_free() && environment().scripts_enabled;
}
#endif

/* Do not change g_page to impersonate an owner or recurse into run_action.
 * Delegate navigation with the virtual parent so Back returns to this row. */
static int owner_request(void *ctx, const md_row *r)
{
    Request *q = ctx;
    const mdsl_binding *b = mdsl_resolve(r, NULL);
    if (!b) return 0;
    int page = b->owner, arg = b->arg;
    uint8_t action = b->action;
    switch (b->adapter) {
    case MD_BIND_POSSESS:
    case MD_BIND_CLONE_CAR:
    case MD_BIND_LAST_CAR: {
        const mdsl_binding *empty = NULL;
        return slot_free(b) && __atomic_compare_exchange_n(&pending, &empty, b, 0,
                                                           __ATOMIC_RELEASE, __ATOMIC_RELAXED);
    }
    case MD_BIND_BROWSER:
    case MD_BIND_LINK: {
        /* A browser hands control to the live list. Only a subsequent selection
         * there can read a file or teleport. Never replay a file index. */
        int browser = b->adapter == MD_BIND_BROWSER;
        MenuItem link = {.type = 1, .page = browser ? b->owner : b->target,
                         .arg = browser ? 0 : arg, .label = r->key};
        return (unsigned)g_depth < 8 && pad_enter(&link, q->page, q->row);
    }
    case MD_BIND_RELOAD_LOCATIONS: return savedloc_reload() > 0;
    case MD_BIND_SAVE_LOCATION: return keyboard_free() && post(&g_tpReq, 106);
    case MD_BIND_RELOAD_PRESETS: return community_presets_menu_reload(page);
    case MD_BIND_RELOAD_FAVORITES: return community_favorites_flow_reload();
    case MD_BIND_PREVIEW:
        if (!sound_enqueue(0x45021b6f)) return 0;
        if (action == 4) {
            pad_reset_preview(g_pv);
            ++g_rev;
        }
        return 1;
    case MD_BIND_MODEL_INDEX:
        if ((unsigned)arg >= sizeof kModels / sizeof *kModels || g_mdlReq ||
            g_mdl.state || g_mdl.outfit_active) return 0;
        g_mdlIdx = arg;
        g_mdlReq = 2;
        return 1;
    case MD_BIND_MODEL:
        if (action == 53 && !keyboard_free()) return 0;
        if (page != FUN_MENU_ALIEN_PAGE && !playermodel_menu_action(page, action, arg)) return 0;
        return playermodel_effects_action(page, action, arg) > 0;
    case MD_BIND_MORE:
        if (action == BODYGUARD_ACTION_ANIM && !keyboard_free()) return 0;
        return bodyguard_more_post(page, action, arg) > 0;
    case MD_BIND_CHAOS: return chaos_more_action(page, action, arg) > 0;
    case MD_BIND_FUN: return fun_extra_action(page, action, arg) > 0;
    case MD_BIND_GARAGE: return xml_slots_effects_action(page, action, arg) > 0;
    case MD_BIND_REVEAL: return teleport_rest_menu_action(page, action, arg);
    case MD_BIND_STANCE: return vehsub_menu_action(page, action, arg);
    case MD_BIND_SESSION:
        if (arg == 106 && !keyboard_free()) return 0;
        return viceonline_menu_enqueue(page, action, arg) > 0;
    case MD_BIND_WEAPON:
        if (action == WEAPON_ACTION_TYPE && !keyboard_free()) return 0;
        return weapon_menu_try_action(action, arg);
    case MD_BIND_SELF: return self_effects_request(page, action, arg);
    case MD_BIND_GUARD: return bodyguard_effects_post(page, action, arg);
    case MD_BIND_EXTRA: return bodyguard_extra_post(page, action, arg);
    case MD_BIND_CAMERA: return camera_menu_action(page, action, arg);
    case MD_BIND_PARTICLES: return particles_menu_action(page, action, arg);
    case MD_BIND_REMOVE: return spooner_effects_action(page, action, arg);
    case MD_BIND_TYPE_OBJECT: return spooner_browser_action(page, action, arg);
    case MD_BIND_TRAILER: return spooner_trailer_action(page, action, arg);
    case MD_BIND_WANTED: return wanted_menu_action(page, action, arg);
    case MD_BIND_VEHX: return vehx_menu_action(page, action, arg);
    case MD_BIND_PARTS: return vehsub_parts_post(page, action, arg) > 0;
    case MD_BIND_LAYOUT:
        if (!settings_hotkeys_menu_action(page, action, arg)) return 0;
        go(g_page, g_sel);
        ++g_valRev;
        ++g_rev;
        return 1;
    case MD_BIND_SETTINGS: return action == 200 ? settings_save() : action == 201 && settings_load();
    case MD_BIND_CLOCK: return post(&g_tmReq, arg);
    case MD_BIND_CLEAR_FX: return post(&g_fxReq, 1);
    case MD_BIND_WASH: return post(&g_vWash, 1);
    case MD_BIND_DELETE_LAST: return post(&g_vsDelete, 1);
    case MD_BIND_SAVE_POSITION: return post(&g_tpReq, 6);
    default: return 0;
    }
}

/* Same request words as pad.c. Only existing consumers run game effects. */
static int command(void *ctx, const md_row *r)
{
    Request *q = ctx;
    int a = (int)r->args[0];
    switch (r->op) {
    case MD_TELEPORT: {
        static const int requests[] = {11, 12, 7, 8, 100, 101};
        g_tpReq = requests[a];
        return 1;
    }
    case MD_SPAWN: {
        int page = consumables_item_page(a);
        if (g_consSpawnTo || g_consAmount < 1 || g_consAmount > 10 || (unsigned)g_consHand > 2) return 0;
        return consumables_effects_action(page, CONSUMABLES_MENU_SPAWN, a);
    }
    case MD_GIVE_WEAPON:
        if (a) return bodyguard_effects_post(BODYGUARD_MENU_PAGE, BODYGUARD_ACTION_PEDS,
                                            BODYGUARD_PEDS_GIVE_WEAPON);
        weapon_menu_action(WEAPON_ACTION_ITEM, 770);
        return 1;
    case MD_NATIVE_CALL:
        if (r->hash == UINT64_C(0xECE1B51627A201A3)) g_wxReq = 1;
        else if (r->hash == UINT64_C(0x04D21127C5AD3A60) && !r->args[1] && !r->args[2]) g_tmReq = a + 1;
        else return 0;
        return 1;
    case MD_WEATHER: g_wxReq = (int32_t)kWeather[a].hash; return 1;
    case MD_NOTIFY: g_nfReq = a; return 1;
    case MD_RUN_SCRIPT:
#ifdef OL_PANDAMART
        if (shop_action(r))
            return shop_ready((unsigned)q->page - MDSL_BASE, q->row) && pm_open(q->page, q->row);
#endif
        /* The manager owns the file list. No trusted single-script selection. */
        if (a != 3) { q->code = 0x62; return 0; }
        return !__atomic_exchange_n(&refresh_pending, 1, __ATOMIC_ACQ_REL);
    case MD_INTERIOR: {
        int arg = r->args[1] == 255 ? -1 : (int)r->args[1];
        q->code = 0x62; /* request owners exist, effects currently stubbed */
        return a ? world_rest_menu_action(OL_WORLD_INTERIORS_PAGE, 68, arg)
                 : ipl_menu_action(IPL_PAGE_219, 70, arg);
    }
    default: return 0;
    }
}

static int dispatch(int page, int row, enum operation mode, int value)
{
    static const md_handlers handlers = {.by_op = {
        [MD_SUBMENU] = navigate, [MD_TOGGLE] = edit_control, [MD_SLIDER] = edit_control,
        [MD_CHOICE] = edit_control, [MD_SET_STAT] = edit_control, [MD_TELEPORT] = command,
        [MD_SPAWN] = command, [MD_GIVE_WEAPON] = command, [MD_NATIVE_CALL] = command,
        [MD_RUN_SCRIPT] = command, [MD_WEATHER] = command, [MD_NOTIFY] = command,
        [MD_INTERIOR] = command, [MD_OWNER_ACTION] = owner_request, [MD_OWNER_LINK] = owner_request,
        [MD_OWNER_BROWSER] = owner_request
    }};
    const md_menu *view = mdsl_view();
    unsigned index = (unsigned)page - MDSL_BASE;
    md_row r;
    Request q = {page, row, value, mode, 0};
    int ok;
    if (md_row_at(view, index, row, &r)) {
        ok = ((mode != RUN) == stateful(r.op)) &&
             md_dispatch(view, index, row, environment(), &handlers, &q);
    } else {
        if (!mdsl_shortcut(index, row, &r)) return 0;
        ok = mode == RUN && navigate(&q, &r);
    }
    unsigned code = q.code ? q.code : ok ? 0x63 : 0x64;
    unsigned next = (__atomic_load_n(&event, __ATOMIC_RELAXED) + 0x10000u) & 0xffff0000u;
    __atomic_store_n(&event, next | (code << 8) | r.op, __ATOMIC_RELEASE);
    return ok;
}

int mdsl_run(int page, int row) { return dispatch(page, row, RUN, 0); }
int mdsl_step(int page, int row, int dir) { return dispatch(page, row, STEP, dir); }
int mdsl_set(int page, int row, int value) { return dispatch(page, row, SET, value); }
#endif
