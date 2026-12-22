/* Shared phone and pad snapshots. No renderer or system events. */
#include "host.h"
#include "internal.h"
#include <limits.h>
#include <string.h>

enum { TILE_LIMIT = 14, KEY_LIMIT = 64, HANDLERS = 32, OWNERS = 64 };
typedef struct {
    DWORD vk;
    WORD repeats;
    BYTE scan;
    BOOL extended, alt, was, up;
} Key;
typedef struct { int id; KeyboardHandler fn; } Handler;
typedef struct { int id; uint32_t mask; char name[101]; } Owner;

typedef struct {
    uint32_t id;
    uint64_t icon, visible_icon;
    int shown;
} Tile;

static struct {
    Tile tiles[TILE_LIMIT];
    Key keys[KEY_LIMIT];
    Handler handlers[HANDLERS];
    Owner owners[OWNERS];
    unsigned queued, depth;
    WORD previous;
    bool open, connected;
    uint32_t focus;
    VhPad pad;
    int kind;
} input;

void vw_input_reset(void)
{
    vw_phone_reset();
    memset(&input, 0, sizeof input);
}

static Tile *find_tile(uint32_t id)
{
    for (unsigned i = 0; i < TILE_LIMIT; ++i)
        if (input.tiles[i].id == id) return &input.tiles[i];
    return NULL;
}

BOOL phoneAppAdd(uint32_t id, uint64_t icon)
{
    if (!vw_in_script() || !id || vw_gameui_app(id) || vw_stock_slot(id) >= 0) return FALSE;
    Tile *tile = find_tile(id);
    if (!tile) tile = find_tile(0);
    if (!tile) return FALSE;
    tile->id = id;
    tile->icon = icon;
    return TRUE;
}

BOOL phoneAppRemove(uint32_t id)
{
    Tile *tile = vw_participant() && id ? find_tile(id) : NULL;
    if (!tile) return FALSE;
    *tile = (Tile){0};
    if (id == input.focus) {
        input.focus = 0;
        vw_gameui_home(input.open, 0, -1);
    }
    return TRUE;
}

int phoneAppShown(uint32_t id)
{
    Tile *tile = vw_participant() && id ? find_tile(id) : NULL;
    return tile ? tile->shown : -1;
}

uint32_t phoneFocusedApp(void)
{
    return vw_participant() ? vw_gameui_focus() : 0;
}

BOOL getPadState(VhPad *out)
{
    if (!out) return FALSE;
    bool ok = vw_in_script() && input.connected;
    *out = ok ? input.pad : (VhPad){0};
    return ok;
}

int getPadKind(void)
{
    return vw_in_script() ? input.kind : 0;
}

bool vw_tile_icon(uint32_t id, uint64_t *icon)
{
    if (!vw_idle_driver() || !input.open || !icon) return false;
    if (phoneAppShown(id) < 1) return vw_gameui_icon(id, icon);
    *icon = find_tile(id)->visible_icon;
    return true;
}

bool vw_set_input(bool open, uint32_t focus, const VhPad *pad, int kind)
{
    if (!vw_idle_driver() || (pad ? (kind < VH_PAD_XBOX || kind > VH_PAD_OTHER) : kind != 0))
        return false;
    if (open && !input.open) {
        for (unsigned i = 0; i < TILE_LIMIT; ++i) {
            Tile *tile = &input.tiles[i];
            if (!tile->id) continue;
            if (tile->shown < INT_MAX) ++tile->shown;
            tile->visible_icon = vw_ui_picture(tile->icon);
        }
    }
    vw_phone_open(open);
    input.open = open;
    input.focus = open && phoneAppShown(focus) > 0 ? focus : 0;
    int slot = input.focus ? (int)(find_tile(focus) - input.tiles) : vw_stock_slot(focus);
    vw_gameui_home(open, focus, open ? slot : -1);
    input.connected = pad != NULL;
    if (pad) {
        input.pad = *pad;
        input.kind = kind;
    }
    return true;
}

void keyboardHandlerRegister(KeyboardHandler handler)
{
    if (!vw_participant() || !handler) return;
    Handler *slot = NULL;
    for (unsigned i = 0; i < HANDLERS; ++i) {
        Handler *h = &input.handlers[i];
        if (h->fn == handler) return;
        if (!slot && !h->fn) slot = h;
    }
    if (slot) {
        int id = vw_next_id();
        if (id) *slot = (Handler){id, handler};
    }
}

void keyboardHandlerUnregister(KeyboardHandler handler)
{
    if (!vw_participant() || !handler) return;
    for (unsigned i = 0; i < HANDLERS; ++i)
        if (input.handlers[i].fn == handler) input.handlers[i] = (Handler){0};
}

bool vw_key(DWORD key, WORD repeats, BYTE scan, BOOL extended, BOOL alt, BOOL was, BOOL up)
{
    if (!vw_idle_driver() || !key || key >= 255 || !repeats || input.queued == KEY_LIMIT) return false;
    input.keys[input.queued++] = (Key){key, repeats, scan, extended, alt, was, up};
    return true;
}

typedef struct { KeyboardHandler fn; Key key; } KeyCall;
static void key_call(void *arg)
{
    KeyCall *call = arg;
    Key k = call->key;
    call->fn(k.vk, k.repeats, k.scan, k.extended, k.alt, k.was, k.up);
}

static bool notify(const Handler *snapshot, Key k)
{
    if (k.vk == (DWORD)getHookKey(VH_KEY_RELOAD) || k.vk == (DWORD)getHookKey(VH_KEY_CONSOLE)) {
        vw_capture_key(k.vk, true);
        if (!k.was && !k.up) {
            if (k.vk == (DWORD)getHookKey(VH_KEY_RELOAD)) requestPluginReload();
            else vw_console_toggle();
        }
        return true;
    }
    vw_capture_key(k.vk, k.up != 0);
    bool ran = false;
    for (unsigned i = 0; i < HANDLERS; ++i) {
        if (!snapshot[i].id || snapshot[i].id != input.handlers[i].id) continue;
        KeyCall call = {snapshot[i].fn, k};
        vw_as_script(key_call, &call);
        ran = true;
    }
    return ran;
}

bool vw_input_tick(void)
{
    Handler snapshot[HANDLERS];
    memcpy(snapshot, input.handlers, sizeof snapshot);
    bool ran = false;
    for (unsigned i = 0; i < input.queued; ++i) ran |= notify(snapshot, input.keys[i]);
    input.queued = 0;
    /* In VK_GAMEPAD_A..RIGHT_THUMBSTICK_BUTTON order. Use the two
     * unused XInput bits internally for the analog trigger edges. */
    static const WORD bits[] = {
        0x1000, 0x2000, 0x4000, 0x8000, 0x0200, 0x0100, 0x0400, 0x0800,
        0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080
    };
    WORD down = 0;
    if (input.connected) {
        down = input.pad.buttons & 0xf3ff;
        if (input.pad.leftTrigger > 30) down |= 0x0400;
        if (input.pad.rightTrigger > 30) down |= 0x0800;
    }
    for (unsigned i = 0; i < sizeof bits / sizeof *bits; ++i) {
        if (!((input.previous ^ down) & bits[i])) continue;
        BOOL up = !(down & bits[i]);
        ran |= notify(snapshot, (Key){0xc3 + i, 1, 0, FALSE, FALSE, up, up});
    }
    input.previous = down;
    return ran;
}

int inputOwnerPush(HMODULE module, const char *name, uint32_t block)
{
    if (!vw_owns(module) || input.depth == OWNERS || !vw_text(name, 100, true) || !*name) return 0;
    int id = vw_next_id();
    if (!id) return 0;
    Owner *o = &input.owners[input.depth++];
    o->id = id;
    o->mask = block;
    strcpy(o->name, name);
    return id;
}

BOOL inputOwnerPop(int id)
{
    if (!vw_participant()) return FALSE;
    for (unsigned i = 0; i < input.depth; ++i) {
        Owner *o = &input.owners[i];
        if (o->id != id) continue;
        --input.depth;
        memmove(o, o + 1, (input.depth - i) * sizeof *o);
        return TRUE;
    }
    return FALSE;
}

int inputOwnerTop(char *name, int cap)
{
    Owner *o = vw_participant() && input.depth ? &input.owners[input.depth - 1] : NULL;
    vw_copy_text(name, cap, o ? o->name : "");
    return o ? o->id : 0;
}

BOOL inputOwnerIsTop(int id)
{
    return id > 0 && id == inputOwnerTop(NULL, 0);
}

void vw_input_commit(void)
{
    vw_capture_commit(input.connected ? &input.pad : NULL,
                      input.depth ? input.owners[input.depth - 1].mask : 0);
}

uint32_t vw_owner_block(void)
{
    return vw_idle_driver() && input.depth ? input.owners[input.depth - 1].mask : 0;
}
