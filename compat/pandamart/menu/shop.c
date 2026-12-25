/* Bounded adapter for one trusted script, on one tick thread. */
#include "shop.h"
#include "fs_client.h"
#include "globals.h"
#include "mdsl_runtime.h"
#include "vise_lua_bindings.h"
#include "rpc_box.h"
#include <lualib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef OL_VISE
#include "ship_stationary.h"
#include "ship_stationary_game.h"
#include "fx.h"
#include "runtime.h"
#include "fallback_board.h"
#endif

#define CHUNK (OL_FS_CAP - 256u)
#define PM_DIR "/data/leonida/pandamart"
#define FILE_STATE "test-state.bin"
#define FILE_DEED "cruise-deed.bin"
#define DEED_BYTES 24u

/* C ABI of core.rs. The price sheet is opaque; no pointers enter Luau. */
enum { PM_BAD_STATE = 1, PM_BAD_INI = 6 };
typedef struct { unsigned char version[4]; uint32_t paid[4]; } State;
typedef struct {
    uint32_t code, rows;
    char category[20], name[36];
    uint32_t owned, price, balance;
    State state;
} Row;
_Static_assert(sizeof(Row) == 96, "menu/core.rs ResultRow");
_Static_assert(sizeof(State) == 20, "PM01 disk format");
uint32_t pm_load(uint64_t *prices, size_t capacity, const unsigned char *data, size_t len);
uint32_t pm_categories(void);
Row pm_execute(const uint64_t *prices, size_t capacity, State state,
               uint32_t category, uint32_t row, uint32_t op);
uint32_t pm_deed_default(unsigned char *data, size_t len);
uint32_t pm_deed_valid(const unsigned char *data, size_t len);
Row pm_deed_execute(const uint64_t *prices, size_t capacity, unsigned char *deed, size_t len,
                    uint32_t category, uint32_t row, uint32_t op);

static enum { CLOSED, CONFIG, LIST, RESTORE, READY, SAVE, FAILED, DEED_RESTORE, SAVE_DEED } phase;
/* A posted callback outlives stop. Refuse re-init until it has drained. */
static bool waiting, reset;
static const char *failure;
static uint64_t prices[32 * 1024 / sizeof(uint64_t)];
static State state, pending;
static unsigned char deed[DEED_BYTES], pending_deed[DEED_BYTES];
static bool deed_present;
static unsigned char buffer[128 * 1024];
static unsigned used, total;

extern volatile int32_t g_viseOn;
static bool installed;
static unsigned focus;
enum { PM_CONTROLS = 0x6cf0, LOST = 1 };
static uint32_t sample, held, taps;
#define PREFIX "PandaMart | "
/* ol_row_columns: full-width action label, then a full-width status value. */
enum { HEADING_CAP = 43, STATUS_CAP = 49 };
static char heading[HEADING_CAP], status_line[STATUS_CAP] = "Closed";
static char message[sizeof PREFIX + HEADING_CAP + STATUS_CAP + 3];
static const vise_host_api_v1 *parent;

#ifdef OL_VISE
/* Fallback while the own cruise plate maker is unavailable: move the player to the
 * existing moored ship.  From afar the pier streams the ship; close in, the same
 * action boards deck 14.  Both coordinates are the console-proven Lazaretto points. */
static fb_plan fallback_plan;
static bool fallback_goaboard(void)
{
    FxEntity pe;
    FxVec3 pc;
    int have = fx_player(&pe) && fx_coords(pe, &pc);
    fb_target t;
    if (!fb_request(&fallback_plan, have ? pc.x : 0.0f, have ? pc.y : 0.0f,
                    have ? pc.z : 0.0f, have, &t)) return false;
    return tp_start_floor(t.x, t.y, t.z);
}
static void fallback_tick(void)
{
    if (!fallback_plan.stage) return;
    FxEntity pe;
    FxVec3 pc;
    int have = fx_player(&pe) && fx_coords(pe, &pc);
    fb_target t;
    if (fb_tick(&fallback_plan, have ? pc.x : 0.0f, have ? pc.y : 0.0f, have, &t))
        (void)tp_start_floor(t.x, t.y, t.z);
}
#endif

#ifdef OL_VISE
static bool ship_probed;
static void ship_probe_once(void)
{
    if (ship_probed || !parent) return;
    ship_probed = true;
    ss_adapter a;
    ss_ops ops;
    ship_stationary_game_ops(&ops);
    ss_init(&a, &ops);
    ss_set_enabled(&a, true);
    ss_result r = ss_probe(&a, 0x53485031u);
    for (unsigned i = 0; i < 4 && r == SS_WAIT; ++i) r = ss_tick(&a);
    char b[192];
    int n = snprintf(b, sizeof b,
                     PREFIX "ship probe r=%d state=%d px=%d py=%d pz=%d heading=%d water=%d los=%d hit=%d",
                     (int)r, (int)a.state, (int)(a.reading.px * 100.0f),
                     (int)(a.reading.py * 100.0f), (int)(a.reading.pz * 100.0f),
                     (int)(a.reading.heading * 100.0f),
                     a.reading.water_valid && a.reading.water_ok ? 1 : 0,
                     a.reading.los_valid ? 1 : 0, a.reading.los_hit ? 1 : 0);
    if (n > 0 && (unsigned)n < sizeof b && parent->log)
        parent->log(parent->ctx, VISE_LOG_INFO, (vise_str_view_t){b, (size_t)n});
    (void)ss_leave(&a);
}
#endif

bool pm_available(void) {
    return g_viseOn && __atomic_load_n(&installed, __ATOMIC_ACQUIRE);
}
const char *pm_status(void) { return status_line; }
const char *pm_heading(void) { return *heading && pm_focused() ? heading : NULL; }

/* The pad/MDSL side only requests ownership. Lua and the file service
 * remain confined to the script tick, including cancellation. */
bool pm_open(int page, int row) {
    if (!pm_available() || !mdsl_shop_focus(page, row)) return false;
    unsigned empty = 0;
    unsigned id = ((unsigned)page << 16) | (unsigned)row;
    if (!__atomic_compare_exchange_n(&focus, &empty, id, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED))
        return false;
    /* At the six-row minimum selection 5 can hide the adjacent quote. */
    int cap = g_maxVisible < 6 ? 6 : g_maxVisible > 18 ? 18 : g_maxVisible;
    if (row + 1 >= g_first + cap) {
        g_first = row + 2 - cap;
        ++g_scrollRev;
    }
    return true;
}
bool pm_focused(void) {
    unsigned id = __atomic_load_n(&focus, __ATOMIC_ACQUIRE);
    return id > LOST && pm_available() && mdsl_shop_focus(id >> 16, id & 0xffff);
}
void pm_cancel(void) {
    unsigned id = __atomic_load_n(&focus, __ATOMIC_ACQUIRE);
    if (id > LOST) __atomic_compare_exchange_n(&focus, &id, LOST, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}
/* Pad-side: consume only shop controls. Drain the closing edge through
 * release so the normal menu cannot interpret Circle as a second Back. */
uint32_t pm_pad_filter(uint32_t buttons) {
    static uint32_t drain;
    buttons &= PM_CONTROLS;
    if (!pm_focused()) {
        pm_cancel(); /* latch a one-sample interruption; drain keys already consumed */
        drain &= buttons;
        return drain;
    }
    drain = buttons;
    __atomic_store_n(&held, buttons, __ATOMIC_RELEASE);
    __atomic_fetch_or(&taps, buttons, __ATOMIC_RELEASE);
    return buttons;
}
/* Script-side: preserve short taps between pad samples and slower VM ticks.
 * VISE's pad_just_pressed still performs edge detection on held buttons. */
void pm_sample(void) {
    sample = __atomic_exchange_n(&taps, 0, __ATOMIC_ACQ_REL) | __atomic_load_n(&held, __ATOMIC_ACQUIRE);
}
static int pm_button(void *ctx, const char *name, size_t len) {
    (void)ctx;
    static const struct { const char *name; uint32_t mask; } buttons[] = {
        {"up", 0x10}, {"right", 0x20}, {"down", 0x40}, {"left", 0x80},
        {"l1", 0x400}, {"r1", 0x800}, {"cross", 0x4000}, {"circle", 0x2000}
    };
    if (!pm_focused()) return 0;
    for (unsigned i = 0; i < sizeof buttons / sizeof buttons[0]; ++i)
        if (len == strlen(buttons[i].name) && !memcmp(name, buttons[i].name, len))
            return (sample & buttons[i].mask) != 0;
    return 0;
}

static int stop(lua_State *L) {
    (void)L;
    __atomic_store_n(&held, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&taps, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&focus, 0, __ATOMIC_RELEASE);
    phase = CLOSED;
    prices[0] = 0;
    return 0;
}
static int init(lua_State *L) {
    if (!pm_focused()) {
        if (__atomic_load_n(&focus, __ATOMIC_ACQUIRE)) stop(L);
        return 0;
    }
    if (phase != CLOSED || waiting) return 0;
    phase = CONFIG;
    failure = "error: file service";
    reset = false;
    used = 0;
    deed_present = false;
    state = (State){.version = {'P', 'M', '0', '1'}};
    (void)pm_deed_default(deed, sizeof deed);
#ifdef OL_VISE
    ship_probe_once();
#endif
    lua_pushinteger(L, pm_categories());
    return 1;
}

static void done(const OlFsResult *r, void *ctx) {
    (void)ctx;
    waiting = false;
    if (phase == CLOSED) return;
    if (!r->ok) {
        if (!r->error || strcmp(r->error, "busy")) phase = FAILED;
        return;
    }
    if (phase == SAVE) {
        if (r->len != sizeof pending || r->total != sizeof pending) { phase = FAILED; return; }
        state = pending;
        reset = false;
        phase = READY;
        return;
    }
    if (phase == SAVE_DEED) {
        if (r->len != DEED_BYTES || r->total != DEED_BYTES) { phase = FAILED; return; }
        memcpy(deed, pending_deed, DEED_BYTES);
        reset = false;
        phase = READY;
        return;
    }
    if (phase == LIST) {
        if (r->len != r->total || (r->len && (!r->data || r->data[r->len - 1]))) {
            phase = FAILED;
            return;
        }
        bool state_present = false;
        deed_present = false;
        for (unsigned i = 0; i < r->len;) {
            const char *name = (const char *)r->data + i;
            if (!strcmp(name, FILE_STATE)) state_present = true;
            if (!strcmp(name, FILE_DEED)) deed_present = true;
            i += strlen(name) + 1;
        }
        used = 0;
        phase = state_present ? RESTORE : deed_present ? DEED_RESTORE : READY;
        return;
    }
    if (phase == RESTORE && r->total != sizeof state) {
        if (!used && r->len <= sizeof state && r->len <= r->total &&
            (!r->total || (r->len && r->data))) {
            reset = true;
            used = 0;
            phase = deed_present ? DEED_RESTORE : READY;
            return;
        }
        phase = FAILED;
        return;
    }
    if (phase == DEED_RESTORE && r->total != DEED_BYTES) {
        failure = "error: deed state";
        phase = FAILED;
        return;
    }
    unsigned expected = phase == RESTORE ? sizeof state : phase == DEED_RESTORE ? DEED_BYTES : 0;
    unsigned cap = phase == CONFIG ? sizeof buffer : expected;
    if (used > r->total || r->total > cap || (used && total != r->total) ||
        r->len > CHUNK || r->len > r->total - used || (r->len && !r->data) ||
        (!r->len && used < r->total)) {
        phase = FAILED;
        return;
    }
    total = r->total;
    if (r->len) memcpy(buffer + used, r->data, r->len);
    used += r->len;
    if (used < total) return;
    if (phase == CONFIG) {
        unsigned rc = pm_load(prices, sizeof prices, buffer, used);
        used = 0;
        if (rc) failure = rc == PM_BAD_INI ? "error: invalid INI" : "error: price buffer";
        phase = rc ? FAILED : LIST;
    } else if (phase == RESTORE) {
        State saved;
        memcpy(&saved, buffer, sizeof saved);
        Row check = pm_execute(prices, sizeof prices, saved, 0, 0, 0);
        if (!check.code) state = saved;
        else if (check.code == PM_BAD_STATE) reset = true;
        else { failure = "error: prices unavailable"; phase = FAILED; return; }
        used = 0;
        phase = deed_present ? DEED_RESTORE : READY;
    } else {
        if (pm_deed_valid(buffer, DEED_BYTES)) {
            failure = "error: deed state";
            phase = FAILED;
            return;
        }
        memcpy(deed, buffer, DEED_BYTES);
        used = 0;
        phase = READY;
    }
}

static void pump(void) {
    /* A refused post has no callback. Leave the phase queued for the next tick. */
    if (waiting) return;
    switch (phase) {
    case CONFIG: waiting = ol_fs_read(PM_DIR "/pandamart.ini", used, CHUNK, done, NULL); break;
    case LIST: waiting = ol_fs_list(PM_DIR, done, NULL); break;
    case RESTORE: waiting = ol_fs_read(PM_DIR "/" FILE_STATE, used, sizeof state - used, done, NULL); break;
    case SAVE: waiting = ol_fs_write(PM_DIR "/" FILE_STATE, (const unsigned char *)&pending,
                                     sizeof pending, 0, true, done, NULL); break;
    case DEED_RESTORE: waiting = ol_fs_read(PM_DIR "/" FILE_DEED, used, DEED_BYTES - used, done, NULL); break;
    case SAVE_DEED: waiting = ol_fs_write(PM_DIR "/" FILE_DEED, pending_deed, DEED_BYTES,
                                          0, true, done, NULL); break;
    default: break;
    }
}
/* Keep the complete quote and the log prefix outside the VM. Even a short
 * concatenation can require another Luau size-class page in the shared arena. */
static int publish(lua_State *L, const char *title, const char *text) {
    if (text && (strcmp(text, status_line) || strcmp(title, heading))) {
        if (strlen(text) >= sizeof status_line || strlen(title) >= sizeof heading) {
            stop(L);
            title = "";
            text = "error: status too long";
        }
        memcpy(heading, title, strlen(title) + 1);
        memcpy(status_line, text, strlen(text) + 1);
        ++g_scrollRev; /* g_valRev alone redraws only the selected row */
        if (parent->log) {
            int n = snprintf(message, sizeof message, PREFIX "%s%s%s", title, *title ? " | " : "", text);
            if (n > 0 && (size_t)n < sizeof message)
                parent->log(parent->ctx, VISE_LOG_INFO, (vise_str_view_t){message, (size_t)n});
        }
    }
    if (phase == CLOSED) return 0;
    lua_pushboolean(L, phase == READY);
    return 1;
}
static int status(lua_State *L, const char *text) {
    return publish(L, "", text);
}
static int finish(lua_State *L, const char *reason) {
    stop(L);
    return status(L, reason);
}
static int update(lua_State *L) {
#ifdef OL_VISE
    fallback_tick();
#endif
    if (lua_toboolean(L, 1)) return finish(L, phase == SAVE ? "closed" : "cancelled");
    if (!pm_focused()) return finish(L, "error: focus lost");
    pump();
    if (phase == FAILED) return finish(L, failure);
    return status(L, phase == READY ? NULL : phase == SAVE ? "saving" : "loading");
}
static int execute(lua_State *L) {
    unsigned category = luaL_checkinteger(L, 1), row = luaL_checkinteger(L, 2);
    int mode = luaL_checkinteger(L, 3), op = lua_toboolean(L, 4) ? mode : 0;
    if (phase != READY || !pm_focused() || (mode != 1 && mode != 2))
        return finish(L, "error: refused command");
    Row r;
    if (category) {
        unsigned char before[DEED_BYTES];
        memcpy(before, deed, DEED_BYTES);
        r = pm_deed_execute(prices, sizeof prices, deed, DEED_BYTES, category, row, op);
        if (!r.code && memcmp(before, deed, DEED_BYTES)) {
            memcpy(pending_deed, deed, DEED_BYTES);
            phase = SAVE_DEED;
            pump();
            return status(L, "saving");
        }
    } else {
        r = pm_execute(prices, sizeof prices, state, category, row, op);
    }
    if (r.code) {
        static const char *const errors[] = {NULL, NULL, "insufficient funds", "already owned", "not owned"};
        if (r.code >= sizeof errors / sizeof errors[0] || !errors[r.code])
            return finish(L, "error: prices unavailable");
        return status(L, errors[r.code]);
    }
    if (!category && op) {
        pending = r.state;
        phase = SAVE;
        pump();
        return status(L, "saving");
    }
    if (category && op == 1 && r.owned) {
        static char aboard_title[HEADING_CAP], aboard_line[STATUS_CAP];
        int h = snprintf(aboard_title, sizeof aboard_title, "%s %u/%u | aboard",
                         r.category, row + 1, r.rows);
        int n = snprintf(aboard_line, sizeof aboard_line, "GoAboard %s", r.name);
        if (h < 0 || (size_t)h >= sizeof aboard_title || n < 0 ||
            (size_t)n >= sizeof aboard_line)
            return finish(L, "error: aboard unavailable");
#ifdef OL_VISE
        if (strcmp(r.category, "cruise_ship") == 0) (void)fallback_goaboard();
#endif
        if (!publish(L, aboard_title, aboard_line)) return 0;
        lua_pushinteger(L, r.rows);
        return 2;
    }
    static char title[HEADING_CAP], quote[STATUS_CAP];
    const char *hint = !category && reset ? "inventory reset" :
                       !r.owned && r.price > r.balance ? "insufficient" :
                       !category ? "L1/R1 category" : r.owned ? "owned" : "quote";
    int h = snprintf(title, sizeof title, "%s %u/%u | %s", r.category, row + 1, r.rows, hint);
    int n = category ? snprintf(quote, sizeof quote, "%s $%u", r.name, r.price) :
            snprintf(quote, sizeof quote, "%s %s $%u | $%u%s", mode == 1 ? "buy" : "sell",
                     r.name, r.price, r.balance, r.owned ? " | owned" : "");
    if (h < 0 || (size_t)h >= sizeof title || n < 0 || (size_t)n >= sizeof quote)
        return finish(L, "error: quote unavailable");
    if (!publish(L, title, quote)) return 0;
    lua_pushinteger(L, r.rows);
    return 2;
}
/* Only this VM receives a pad; no game APIs. */
static vise_status_t capability(void *ctx, vise_str_view_t key, int32_t *present) {
    (void)ctx;
    *present = (key.len == 7 && !memcmp(key.data, "gamepad", 7)) ||
               (key.len == 11 && !memcmp(key.data, "script_tick", 11));
    return VISE_OK;
}
void pm_installed(bool enabled) {
    if (!enabled) stop(NULL);
    heading[0] = 0;
    memcpy(status_line, "Closed", sizeof "Closed");
    __atomic_store_n(&installed, enabled, __ATOMIC_RELEASE);
    ++g_scrollRev;
}
void pm_register(lua_State *L, vise_lua_bindings_t *bindings) {
    static const vise_host_api_v1 host = {.query_capability = capability};
    parent = bindings->host;
    bindings->host = &host;
    bindings->pad = (vise_lua_pad_ops_t){.is_down = pm_button};
    static const luaL_Reg api[] = {{"init", init}, {"update", update}, {"execute", execute},
                                   {"stop", stop}, {NULL, NULL}};
    luaL_register(L, "pandamart", api);
    lua_setreadonly(L, -1, 1);
    lua_pop(L, 1);
}
