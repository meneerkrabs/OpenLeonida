/* No engine objects: handles live only in these pools and the map fixture. */
#include "world.h"

Unit vw_units[3][VW_POOL];
static double snow;
static const int limits[] = {12, 12, 0};

void vw_world_reset(void)
{
    vw_stock_reset();
    snow = 0;
    vw_garage_reset();
    vw_looks_reset();
    memset(vw_units, 0, sizeof vw_units);
}

int vw_list(void *out, int cap, const void *src, int count, size_t width)
{
    if (cap < 0 || (cap && !out)) return -1;
    if (cap && count) memcpy(out, src, (size_t)(cap < count ? cap : count) * width);
    return count;
}

static bool live(Entity e)
{
    return e.a || e.b;
}

int vw_index(Entity e, int kind)
{
    if (!vw_participant() || !live(e) || kind < 0 || kind > 2) return -1;
    for (int i = 0; i < VW_POOL; ++i) {
        Entity id = vw_units[kind][i].id;
        if (e.a == id.a && e.b == id.b) return i;
    }
    return -1;
}

static Unit *find(Entity e)
{
    for (int k = 0; k < 3; ++k) {
        int i = vw_index(e, k);
        if (i >= 0) return &vw_units[k][i];
    }
    return NULL;
}

bool vw_world_start(Ped p)
{
    Unit *player = &vw_units[0][0];
    if (!vw_idle_driver() || live(player->id) || !vw_track(p, &(Vector3){0})) return false;
    vw_stock_reset();
    vw_dress(0);
    player->id = p;
    return true;
}

bool vw_retire(Entity e)
{
    if (!vw_idle_driver()) return false;
    Unit *u = find(e);
    if (!u || !u->thread) return false;
    int kind = (int)e.b - 1; /* generated handles encode the pool in lane two */
    int slot = vw_index(e, kind);
    if (slot < 0) return false;
    vw_stock_retire(kind, slot);
    vw_garage_retire(kind, slot);
    vw_looks_retire(kind, slot);
    vw_track(e, NULL);
    *u = (Unit){0};
    return true;
}

int worldGetAll(int kind, Entity *out, int cap)
{
    if (!vw_in_script() || kind < 0 || kind > 3 || cap < 0 || (cap && !out)) return -1;
    if (kind == VH_WORLD_PICKUPS) return 0;
    int n = 0;
    for (int i = 0; i < VW_POOL; ++i) {
        Entity e = vw_units[kind][i].id;
        if (!live(e)) continue;
        if (n < cap) out[n] = e;
        ++n;
    }
    return n;
}

BOOL poolCapacity(int kind, int *used, int *max)
{
    if (!vw_participant() || kind < 0 || kind > 2 || !used || !max) return FALSE;
    int n = 0;
    for (int i = 0; i < VW_POOL; ++i) n += live(vw_units[kind][i].id);
    *used = n;
    *max = VW_POOL;
    return TRUE;
}

BOOL scriptSpawnCount(int kind, int *count, int *limit)
{
    uint32_t id = vw_fiber();
    if (!id || kind < 0 || kind > 2 || !count || !limit) return FALSE;
    int n = 0;
    for (int i = 0; i < VW_POOL; ++i) n += vw_units[kind][i].thread == id;
    *limit = limits[kind];
    *count = n;
    return TRUE;
}

int scriptSpawnCounts(VhScriptSpawns *out, int cap)
{
    if (!vw_in_script()) return -1;
    VhScriptSpawns rows[3 * VW_POOL] = {0};
    int n = 0;
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < VW_POOL; ++i) {
            uint32_t id = vw_units[k][i].thread;
            if (!id) continue;
            int j = 0;
            while (j < n && rows[j].thread != id) ++j;
            if (j == n) rows[n++].thread = id;
            if (k == VH_WORLD_PEDS)
                ++rows[j].peds;
            else if (k == VH_WORLD_VEHICLES)
                ++rows[j].vehicles;
            else
                ++rows[j].objects;
        }
    return vw_list(out, cap, rows, n, sizeof *rows);
}

static BOOL spawn(int k, uint64_t key, Vector3 pos, float heading, Entity *out)
{
    int n, limit;
    if (!key || !out || !isfinite(heading) || !isfinite(pos.x) || !isfinite(pos.y) || !isfinite(pos.z) ||
        !scriptSpawnCount(k, &n, &limit) || (limit && n >= limit) || !live(vw_units[0][0].id))
        return FALSE;
    scriptWait(0); /* no slot reserved across a cooperative yield */
    for (int i = 0; i < VW_POOL; ++i) {
        Unit *u = &vw_units[k][i];
        if (live(u->id)) continue;
        int id = vw_next_id();
        Entity e = {(uint64_t)id, (uint64_t)k + 1};
        if (!id || find(e) || !vw_track(e, &pos)) return FALSE;
        *u = (Unit){.id = e, .thread = vw_fiber(), .model = key, .born = vw_now(), .heading = heading};
        if (k == VH_WORLD_PEDS) vw_dress(i);
        *out = e;
        return TRUE;
    }
    return FALSE;
}

BOOL spawnObject(uint64_t key, Vector3 pos, Object *out)
{
    return spawn(VH_WORLD_OBJECTS, key, pos, 0, out);
}

BOOL spawnVehicle(uint64_t key, Vector3 pos, float heading, Vehicle *out)
{
    return spawn(VH_WORLD_VEHICLES, key, pos, heading, out);
}

BOOL spawnPed(uint64_t key, Vector3 pos, float heading, Ped *out)
{
    return spawn(VH_WORLD_PEDS, key, pos, heading, out);
}

BOOL entityOwnerSet(Entity e, const char *owner)
{
    Unit *u = vw_in_script() ? find(e) : NULL;
    if (!u || (owner && !vw_text(owner, 64, true))) return FALSE;
    if ((!owner || !*owner) && !*u->tag) return FALSE;
    strcpy(u->tag, owner ? owner : "");
    return TRUE;
}

int entityOwnerGet(Entity e, char *out, int cap)
{
    Unit *u = vw_in_script() ? find(e) : NULL;
    vw_copy_text(out, cap, u ? u->tag : "");
    return u ? (int)strlen(u->tag) : 0;
}

int entitiesOwnedBy(const char *owner, Entity *out, int cap)
{
    if (!vw_in_script() || cap < 0 || (cap && !out)) return 0;
    int n = 0;
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < VW_POOL; ++i) {
            Unit *u = &vw_units[k][i];
            if (!*u->tag || (owner && *owner && strcmp(owner, u->tag))) continue;
            if (n < cap) out[n] = u->id;
            ++n;
        }
    return n;
}
/* Only fixture-owned scalar fields. Never derive a pointer from a mod string. */
int gameFieldInfo(const char *name, char *out, int cap)
{
    const char *description;
    if (name && !strcmp(name, "weather.snow_level"))
        description = "world: snow level";
    else if (name && !strcmp(name, "vehicle.top_speed_modifier"))
        description = "vehicle: speed modifier";
    else
        return -1;
    bool active = vw_participant() && live(vw_units[0][0].id);
    vw_copy_text(out, cap, active ? description : "unavailable: no world");
    return active;
}
static double *scalar(Entity e, const char *name)
{
    if (!vw_in_script() || gameFieldInfo(name, NULL, 0) != 1) return NULL;
    if (!strcmp(name, "weather.snow_level")) return &snow;
    int i = vw_index(e, VH_WORLD_VEHICLES);
    return i < 0 ? NULL : &vw_units[1][i].speed_modifier;
}
BOOL gameFieldSet(Entity e, const char *name, double value)
{
    double *field = scalar(e, name);
    if (!field || !isfinite(value)) return FALSE;
    *field = value;
    return TRUE;
}
BOOL gameFieldGet(Entity e, const char *name, double *out)
{
    double *field = scalar(e, name);
    if (!field || !out) return FALSE;
    *out = *field;
    return TRUE;
}
