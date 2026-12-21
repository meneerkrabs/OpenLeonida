/* Inert phone and pad snapshots. No renderer, system events or VISE slots. */
#include "host.h"
#include "internal.h"
#include <limits.h>
#include <string.h>

enum { TILE_LIMIT = 14 };
typedef struct {
    uint32_t id;
    uint64_t icon, visible_icon;
    int shown;
} Tile;

static struct {
    Tile tiles[TILE_LIMIT];
    bool open, connected;
    uint32_t focus;
    VhPad pad;
    int kind;
} input;

void vw_input_reset(void)
{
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
    if (!vw_in_script() || !id) return FALSE;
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
    if (id == input.focus) input.focus = 0;
    return TRUE;
}

int phoneAppShown(uint32_t id)
{
    Tile *tile = vw_participant() && id ? find_tile(id) : NULL;
    return tile ? tile->shown : -1;
}

uint32_t phoneFocusedApp(void)
{
    return vw_participant() ? input.focus : 0;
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
    if (!vw_idle_driver() || !input.open || !icon || phoneAppShown(id) < 1) return false;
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
            tile->visible_icon = tile->icon;
        }
    }
    input.open = open;
    input.focus = open && phoneAppShown(focus) > 0 ? focus : 0;
    input.connected = pad != NULL;
    if (pad) {
        input.pad = *pad;
        input.kind = kind;
    }
    return true;
}
