/* Bounded adapter for one trusted script, on one tick thread. */
#include "shop.h"
#include "fs_client.h"
#include "globals.h"
#include "mdsl_runtime.h"
#include "vise_lua_bindings.h"
#include "rpc_box.h"
#include <lualib.h>
#include <stdint.h>
#include <string.h>

#define CHUNK (OL_FS_CAP - 256u)
#define PM_DIR "/data/leonida/pandamart"
#define FILE_STATE "test-state.bin"

/* C ABI of core.rs. The price sheet is opaque; no pointers enter Luau. */
enum { PM_BAD_STATE = 1, PM_BAD_INI = 6 };
typedef struct { unsigned char version[4]; uint32_t paid[4]; } State;
typedef struct { uint32_t code; const char *name; uint32_t price, balance; State state; } Row;
_Static_assert(sizeof(State) == 20, "PM01 disk format");
uint32_t pm_load(uint64_t *prices, size_t capacity, const unsigned char *data, size_t len);
Row pm_execute(const uint64_t *prices, size_t capacity, State state, uint32_t row, uint32_t op);

static enum { CLOSED, CONFIG, LIST, RESTORE, READY, SAVE, FAILED } phase;
/* A posted callback outlives stop. Refuse re-init until it has drained. */
static bool waiting, reset;
static const char *failure;
static uint64_t prices[32 * 1024 / sizeof(uint64_t)];
static State state, pending;
static unsigned char buffer[128 * 1024];
static unsigned used, total;

extern volatile int32_t g_viseOn;
static bool installed;
static unsigned focus;
enum { PM_CONTROLS = 0x60f0, LOST = 1 };
static uint32_t sample, held, taps;
static char status_line[96] = "Closed";
static const vise_host_api_v1 *parent;

bool pm_available(void) {
    return g_viseOn && __atomic_load_n(&installed, __ATOMIC_ACQUIRE);
}
const char *pm_status(void) { return status_line; }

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
        {"up", 0x10}, {"right", 0x20}, {"down", 0x40}, {"left", 0x80}, {"cross", 0x4000}, {"circle", 0x2000}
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
    state = (State){.version = {'P', 'M', '0', '1'}};
    lua_pushinteger(L, sizeof state.paid / sizeof state.paid[0]);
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
    } else if (phase == LIST) {
        /* An "open" failure cannot distinguish absent from unreadable state. */
        if (r->len != r->total || (r->len && (!r->data || r->data[r->len - 1]))) {
            phase = FAILED;
            return;
        }
        phase = READY;
        for (unsigned i = 0; i < r->len;) {
            const char *name = (const char *)r->data + i;
            if (!strcmp(name, FILE_STATE)) phase = RESTORE;
            i += strlen(name) + 1;
        }
    } else {
        /* The response bytes expire on return. Advance by actual bytes, not by CHUNK. */
        /* Only a successful first read can prove a malformed length. A failed
         * or inconsistent transport must never silently erase inventory. */
        if (phase == RESTORE && !used && r->total != sizeof state && r->len <= sizeof state &&
            r->len <= r->total && (!r->total || (r->len && r->data))) {
            reset = true;
            phase = READY;
            return;
        }
        if (used > r->total || r->total > sizeof buffer || (phase == RESTORE && r->total != sizeof state) ||
            (used && total != r->total) || r->len > CHUNK || r->len > r->total - used ||
            (r->len && !r->data) || (!r->len && used < r->total)) {
            phase = FAILED;
            return;
        }
        total = r->total;
        if (r->len) memcpy(buffer + used, r->data, r->len);
        used += r->len;
        if (used < total) return;
        if (phase == CONFIG) {
            unsigned rc = pm_load(prices, sizeof prices, buffer, used);
            if (rc) failure = rc == PM_BAD_INI ? "error: invalid INI" : "error: price buffer";
            phase = rc ? FAILED : LIST;
        } else {
            State saved;
            memcpy(&saved, buffer, sizeof saved);
            Row check = pm_execute(prices, sizeof prices, saved, 0, 0);
            if (!check.code) state = saved;
            else if (check.code == PM_BAD_STATE) reset = true;
            else { failure = "error: prices unavailable"; phase = FAILED; return; }
            phase = READY;
        }
        used = 0;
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
    default: break;
    }
}
static int update(lua_State *L) {
    if (!pm_focused()) { lua_pushstring(L, "error: focus lost"); return 1; }
    pump();
    if (phase == READY) return 0;
    lua_pushstring(L, phase == FAILED ? failure : phase == SAVE ? "saving" : "loading");
    return 1;
}
static int execute(lua_State *L) {
    int row = luaL_checkinteger(L, 1), op = luaL_checkinteger(L, 2);
    if (phase != READY || !pm_focused() || (unsigned)row >= 4 || (unsigned)op > 2) {
        lua_pushnil(L);
        lua_pushstring(L, "error: refused command");
        return 2;
    }
    Row r = pm_execute(prices, sizeof prices, state, row, op);
    if (r.code) {
        static const char *const errors[] = {NULL, "error", "insufficient funds", "already owned", "not owned"};
        lua_pushnil(L);
        lua_pushstring(L, r.code < sizeof errors / sizeof errors[0] ? errors[r.code] : "error");
        return 2;
    }
    if (op) {
        pending = r.state;
        phase = SAVE;
        pump();
        lua_pushnil(L);
        lua_pushstring(L, "saving");
        return 2;
    }
    lua_pushstring(L, r.name);
    lua_pushnumber(L, r.price);
    lua_pushnumber(L, r.balance);
    lua_pushboolean(L, state.paid[row] != 0);
    lua_pushboolean(L, reset);
    return 5;
}
/* Only this VM receives a pad and a log-to-text adapter; no game APIs. */
static vise_status_t capability(void *ctx, vise_str_view_t key, int32_t *present) {
    (void)ctx;
    *present = (key.len == 7 && !memcmp(key.data, "gamepad", 7)) ||
               (key.len == 11 && !memcmp(key.data, "script_tick", 11));
    return VISE_OK;
}
static void message(void *ctx, vise_log_level_t level, vise_str_view_t msg) {
    (void)ctx;
    static const char prefix[] = "PandaMart | ";
    size_t off = sizeof prefix - 1;
    if (msg.len > off && !memcmp(msg.data, prefix, off)) {
        size_t n = msg.len - off;
        if (n >= sizeof status_line) n = sizeof status_line - 1;
        memcpy(status_line, msg.data + off, n);
        status_line[n] = 0;
        ++g_scrollRev; /* g_valRev alone redraws only the selected row */
    }
    if (parent->log) parent->log(parent->ctx, level, msg);
}
void pm_installed(bool enabled) {
    if (!enabled) stop(NULL);
    memcpy(status_line, "Closed", sizeof "Closed");
    __atomic_store_n(&installed, enabled, __ATOMIC_RELEASE);
    ++g_scrollRev;
}
void pm_register(lua_State *L, vise_lua_bindings_t *bindings) {
    static const vise_host_api_v1 host = {.query_capability = capability, .log = message};
    parent = bindings->host;
    bindings->host = &host;
    bindings->pad = (vise_lua_pad_ops_t){.is_down = pm_button};
    static const luaL_Reg api[] = {{"init", init}, {"update", update}, {"execute", execute},
                                   {"stop", stop}, {NULL, NULL}};
    luaL_register(L, "pandamart", api);
    lua_setreadonly(L, -1, 1);
    lua_pop(L, 1);
}
