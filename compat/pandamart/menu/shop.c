/* Host-only adapter for one trusted script, on one tick thread. */
#include "shop.h"
#include "fs_client.h"
#include "pad.h"
#include "rpc_box.h"
#include <lualib.h>
#include <stdint.h>
#include <string.h>

#define CHUNK (OL_FS_CAP - 256u)
#define PM_DIR "/data/leonida/pandamart"
#define FILE_STATE "test-state.bin"

/* C ABI of core.rs. The price sheet is opaque; no pointers enter Luau. */
typedef struct Prices Prices;
typedef struct { unsigned char version[4]; uint32_t paid[4]; } State;
typedef struct { uint32_t code; const char *name; uint32_t price, balance; State state; } Row;
_Static_assert(sizeof(State) == 20, "PM01 disk format");
Prices *pm_load(const unsigned char *data, size_t len);
void pm_free(Prices *prices);
Row pm_execute(const Prices *prices, State state, uint32_t row, uint32_t op);

static enum { CLOSED, CONFIG, LIST, RESTORE, READY, SAVE, FAILED } phase;
/* A posted callback outlives stop. Refuse re-init until it has drained. */
static bool waiting;
static Prices *prices;
static State state, pending;
static unsigned char buffer[128 * 1024];
static unsigned used, total;

bool pm_focused(void) { return phase != CLOSED && phase != FAILED; }
int pm_button(void *ctx, const char *name, size_t len) {
    static const struct { const char *name; uint32_t mask; } buttons[] = {
        {"up", 0x10}, {"right", 0x20}, {"down", 0x40}, {"left", 0x80}, {"cross", 0x4000}, {"circle", 0x2000}
    };
    for (unsigned i = 0; i < sizeof buttons / sizeof buttons[0]; ++i)
        if (len == strlen(buttons[i].name) && !memcmp(name, buttons[i].name, len))
            return (g_padButtons & buttons[i].mask) != 0;
    return 0;
}

static int stop(lua_State *L) {
    phase = CLOSED;
    if (prices) pm_free(prices);
    prices = NULL;
    return 0;
}
static int init(lua_State *L) {
    if (phase != CLOSED || waiting) return 0;
    phase = CONFIG;
    used = 0;
    state = (State){.version = "PM01"};
    lua_pushinteger(L, sizeof state.paid / sizeof state.paid[0]);
    return 1;
}

static void done(const OlFsResult *r, void *ctx) {
    waiting = false;
    if (phase == CLOSED) return;
    if (!r->ok) {
        if (!r->error || strcmp(r->error, "busy")) phase = FAILED;
        return;
    }
    if (phase == SAVE) {
        if (r->len != sizeof pending || r->total != sizeof pending) { phase = FAILED; return; }
        state = pending;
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
            prices = pm_load(buffer, used);
            phase = prices ? LIST : FAILED;
        } else {
            memcpy(&state, buffer, sizeof state);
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
    pump();
    if (phase == READY) return 0;
    lua_pushstring(L, !pm_focused() ? "error" : phase == SAVE ? "saving" : "loading");
    return 1;
}
static int execute(lua_State *L) {
    int row = luaL_checkinteger(L, 1), op = luaL_checkinteger(L, 2);
    if (phase != READY) return 0;
    Row r = pm_execute(prices, state, row, op);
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
    return 4;
}
void pm_register(lua_State *L) {
    static const luaL_Reg api[] = {{"init", init}, {"update", update}, {"execute", execute},
                                   {"stop", stop}, {NULL, NULL}};
    luaL_register(L, "pandamart", api);
    lua_setreadonly(L, -1, 1);
    lua_pop(L, 1);
}
