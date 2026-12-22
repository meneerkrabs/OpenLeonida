/* Local position and named-asset providers. No streaming or game access. */
#include "host.h"
#include "internal.h"
#include "world.h"
#include <math.h>
#include <string.h>

enum { LIMIT = 64 };
typedef struct { Entity entity; Vector3 pos; } Track;
typedef struct { int id; VwMarker view; } Marker;
typedef struct {
    char dict[64], name[64];
    uint64_t value;
    enum { COLD, PENDING, LOADED } state;
} Asset;
typedef struct { uint64_t key, value; } Binding;
static struct {
    Track tracks[LIMIT];
    Marker markers[LIMIT];
    Asset assets[LIMIT];
    Binding sprites[LIMIT], pictures[LIMIT];
} map;

void vw_map_reset(void)
{
    memset(&map, 0, sizeof map);
}

static bool finite_pos(Vector3 pos)
{
    return isfinite(pos.x) && isfinite(pos.y) && isfinite(pos.z);
}

static Track *track(Entity e)
{
    for (unsigned i = 0; i < LIMIT; ++i) {
        Track *t = &map.tracks[i];
        if (e.a == t->entity.a && e.b == t->entity.b) return t;
    }
    return NULL;
}

bool vw_entity_position(Entity e, const Vector3 *pos)
{
    return vw_idle_driver() && vw_track(e, pos);
}

bool vw_track(Entity e, const Vector3 *pos)
{
    if ((!e.a && !e.b) || (pos && !finite_pos(*pos))) return false;
    Track *t = track(e);
    if (!t && pos) t = track((Entity){0});
    if (!t) return false;
    if (pos) *t = (Track){e, *pos};
    else {
        *t = (Track){0};
        for (unsigned i = 0; i < LIMIT; ++i) {
            Entity *f = &map.markers[i].view.follow;
            if (f->a == e.a && f->b == e.b) *f = (Entity){0};
        }
    }
    return true;
}

void vw_map_tick(void)
{
    for (unsigned i = 0; i < LIMIT; ++i) {
        Asset *a = &map.assets[i];
        if (a->state == PENDING) a->state = LOADED;
        Marker *m = &map.markers[i];
        Entity e = m->view.follow;
        if (!m->id || (!e.a && !e.b)) continue;
        Track *t = track(e);
        if (t) m->view.pos = t->pos;
    }
}

static Marker *lookup(int id)
{
    for (unsigned i = 0; i < LIMIT; ++i) if (map.markers[i].id == id) return &map.markers[i];
    return NULL;
}

static Marker *owned(int id)
{
    return vw_in_script() && id > 0 ? lookup(id) : NULL;
}

bool vw_read_marker(int id, VwMarker *out)
{
    Marker *m = vw_idle_driver() && id > 0 ? lookup(id) : NULL;
    if (!m || !out) return false;
    *out = m->view;
    return true;
}

static int create(Vector3 pos, Entity e, uint32_t style)
{
    Marker *m = lookup(0);
    if (!m) return 0;
    *m = (Marker){.id = vw_next_id(), .view = {
        .pos = pos, .follow = e, .info = {.style = style, .scale = 1}
    }};
    return m->id;
}

int mapMarkerAdd(Vector3 pos, uint32_t style)
{
    return vw_in_script() && finite_pos(pos) ? create(pos, (Entity){0}, style) : 0;
}

int mapMarkerAddForEntity(Entity e, uint32_t style)
{
    Track *t = vw_in_script() && (e.a || e.b) ? track(e) : NULL;
    return t ? create(t->pos, e, style) : 0;
}

BOOL mapMarkerMove(int id, Vector3 pos)
{
    Marker *m = owned(id);
    if (!m || !finite_pos(pos)) return FALSE;
    m->view.pos = pos;
    m->view.follow = (Entity){0};
    return TRUE;
}

BOOL mapMarkerRemove(int id)
{
    Marker *m = owned(id);
    if (!m) return FALSE;
    *m = (Marker){0};
    return TRUE;
}

BOOL mapMarkerName(int id, uint32_t label)
{
    Marker *m = owned(id);
    if (m) m->view.label = label;
    return m != NULL;
}

BOOL mapMarkerColour(int id, uint32_t colour)
{
    Marker *m = owned(id);
    if (m) m->view.colour = colour;
    return m != NULL;
}

BOOL mapMarkerSprite(int id, uint32_t sprite)
{
    Marker *m = owned(id);
    if (m) m->view.info.sprite = sprite;
    return m != NULL;
}

BOOL mapMarkerScale(int id, float scale)
{
    Marker *m = owned(id);
    if (!m || !(scale > 0 && scale <= 10)) return FALSE;
    m->view.info.scale = scale;
    return TRUE;
}

BOOL mapMarkerInfo(int id, VhMarkerInfo *out)
{
    Marker *m = owned(id);
    if (!m || !out) return FALSE;
    *out = m->view.info;
    return TRUE;
}

static bool valid(const char *s)
{
    return vw_text(s, 63, true) && *s;
}

bool vw_texture(const char *dict, const char *name, uint64_t value)
{
    if (!vw_idle_driver() || !value || !valid(dict) || !valid(name)) return false;
    Asset *slot = NULL;
    for (unsigned i = 0; i < LIMIT; ++i) {
        Asset *a = &map.assets[i];
        if (!a->value) slot = a;
        if (!strcmp(a->dict, dict) && (a->state != COLD || !strcmp(a->name, name))) return false;
    }
    if (!slot) return false;
    strcpy(slot->dict, dict);
    strcpy(slot->name, name);
    slot->value = value;
    return true;
}

int pictureDictionaryLoad(const char *dict)
{
    if (!vw_in_script() || !valid(dict)) return -1;
    int result = -1;
    for (unsigned i = 0; i < LIMIT; ++i) {
        Asset *a = &map.assets[i];
        if (strcmp(a->dict, dict)) continue;
        if (a->state == COLD) a->state = PENDING;
        result = a->state == LOADED;
    }
    return result;
}

static Binding *binding(Binding *list, uint64_t key)
{
    for (unsigned i = 0; i < LIMIT; ++i) if (list[i].key == key) return &list[i];
    return NULL;
}

static bool bind_asset(Binding *list, uint64_t key, const char *dict, const char *name)
{
    if (!vw_in_script() || !key || !valid(dict) || !valid(name)) return false;
    Binding *b = binding(list, key);
    if (!b) b = binding(list, 0);
    if (!b) return false;
    for (unsigned i = 0; i < LIMIT; ++i) {
        Asset *a = &map.assets[i];
        if (a->state == LOADED && !strcmp(a->dict, dict) && !strcmp(a->name, name)) {
            *b = (Binding){key, a->value};
            return true;
        }
    }
    return false;
}

uint32_t mapSpriteAdd(const char *dict, const char *name)
{
    if (!vw_in_script()) return 0;
    uint32_t key;
    do { key = (uint32_t)vw_next_id(); } while (key && binding(map.sprites, key));
    return bind_asset(map.sprites, key, dict, name) ? key : 0;
}

BOOL mapSpriteSwap(uint32_t key, const char *dict, const char *name)
{
    return bind_asset(map.sprites, key, dict, name);
}

BOOL uiPictureSwap(uint64_t key, const char *dict, const char *name)
{
    return bind_asset(map.pictures, key, dict, name);
}

static void restore(Binding *list, uint64_t key)
{
    if (!vw_in_script()) return;
    for (unsigned i = 0; i < LIMIT; ++i)
        if (!key || list[i].key == key) list[i] = (Binding){0};
}

void mapSpriteRestore(uint32_t key)
{
    restore(map.sprites, key);
}

void uiPictureRestore(uint64_t key)
{
    restore(map.pictures, key);
}

uint64_t vw_sprite_value(uint32_t key)
{
    Binding *b = vw_idle_driver() && key ? binding(map.sprites, key) : NULL;
    return b ? b->value : 0;
}

uint64_t vw_ui_picture(uint64_t key)
{
    Binding *b = binding(map.pictures, key);
    return b ? b->value : key;
}
