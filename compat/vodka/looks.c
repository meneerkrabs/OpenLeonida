#include "world.h"
#include <stdio.h>

typedef struct {
    int n;
    VhWornPiece pieces[2];
} Look;
typedef struct {
    uint32_t id;
    Look look;
} Snapshot;
typedef struct {
    Look look;
    VhBodyControl body[2];
    VwPose bones[4];
    bool dressed;
} Actor;
static struct {
    Actor actors[VW_POOL];
    Snapshot saved[16];
    bool watching;
    Ped dressed[VW_POOL];
    int count, view;
    uint32_t modifier;
    float strength, vars[2];
    bool held[2];
} scene;

void vw_looks_reset(void)
{
    memset(&scene, 0, sizeof scene);
}
void vw_looks_retire(int kind, int i)
{
    if (kind == 0) scene.actors[i] = (Actor){0};
}
void vw_dress(int slot)
{
    scene.actors[slot] =
        (Actor){.look = {2, {{1, 1}, {5, 2}}}, .body = {{1, 0}, {2, 0}}, .dressed = scene.watching};
}
void vw_looks_tick(void)
{
    scene.count = 0;
    for (int i = 0; i < VW_POOL; i++)
        if (scene.actors[i].dressed) {
            scene.dressed[scene.count++] = vw_units[0][i].id;
            scene.actors[i].dressed = false;
        }
    if (scene.count) {
        char msg[40];
        snprintf(msg, sizeof msg, "{\"count\":%d}", scene.count);
        eventEmit("ped_dressed", msg);
    }
}
int pedsDressed(Ped *out, int cap)
{
    if (!vw_in_script()) return -1;
    scene.watching = true;
    return vw_list(out, cap, scene.dressed, scene.count, sizeof *out);
}
static Actor *actor(Ped p)
{
    int i = vw_in_script() ? vw_index(p, 0) : -1;
    return i < 0 ? NULL : &scene.actors[i];
}
static Snapshot *snapshot(uint32_t id)
{
    for (int i = 0; i < 16; ++i)
        if (scene.saved[i].id == id) return &scene.saved[i];
    return NULL;
}
uint32_t outfitSave(Ped p)
{
    Actor *a = actor(p);
    if (!a) return 0;
    Snapshot *s = snapshot(0);
    if (!s) return 0;
    s->look = a->look;
    return s->id = vw_next_id();
}
BOOL outfitApply(Ped p, uint32_t id)
{
    if (!vw_fiber() || !actor(p) || !id || !snapshot(id)) return FALSE;
    scriptWait(0);
    Snapshot *s = snapshot(id);
    Actor *a = actor(p);
    if (!a || !s) return FALSE;
    a->look = s->look;
    a->dressed = false;
    return TRUE;
}
void outfitRelease(uint32_t id)
{
    if (vw_in_script() && id && snapshot(id)) snapshot(id)->id = 0;
}
BOOL spawnPedOutfit(uint64_t model, Vector3 pos, float heading, uint32_t outfit, Ped *out)
{
    return spawnPed(model, pos, heading, out) && outfitApply(*out, outfit);
}
int pedWorn(Ped p, VhWornPiece *out, int cap)
{
    Actor *a = actor(p);
    return a ? vw_list(out, cap, a->look.pieces, a->look.n, sizeof *out) : -1;
}
static VhWornKey key_for(VhWornPiece piece)
{
    VhWornKey key = {.item = piece.item, .category = piece.category, .hasKey = 1};
    key.key[0] = (uint8_t)piece.item;
    key.key[11] = 255;
    return key;
}
int pedWornKeys(Ped p, VhWornKey *out, int cap)
{
    Actor *a = actor(p);
    if (!a || cap < 0 || (cap && !out)) return -1;
    for (int i = 0; i < a->look.n && i < cap; i++) out[i] = key_for(a->look.pieces[i]);
    return a->look.n;
}
BOOL pedWornEquip(Ped p, const uint8_t *key)
{
    if (!vw_fiber() || !actor(p) || !key || (key[0] != 1 && key[0] != 5)) return FALSE;
    VhWornPiece piece = {key[0], key[0] == 1 ? 1u : 2u};
    if (memcmp(key_for(piece).key, key, 12)) return FALSE;
    scriptWait(0);
    Actor *a = actor(p);
    if (!a) return FALSE;
    for (int i = 0; i < a->look.n; i++)
        if (a->look.pieces[i].item == piece.item) return TRUE;
    if (a->look.n == 2) return FALSE;
    a->look.pieces[a->look.n++] = piece;
    return TRUE;
}
BOOL pedWornRemoveCategories(Ped p, const uint32_t *cats, int count)
{
    Actor *a = actor(p);
    if (!a || !cats || count < 1 || count > 64) return FALSE;
    Look before = a->look;
    a->look.n = 0;
    for (int i = 0; i < before.n; i++) {
        int j = 0;
        while (j < count && cats[j] != before.pieces[i].category) j++;
        if (j == count) a->look.pieces[a->look.n++] = before.pieces[i];
    }
    return before.n != a->look.n;
}
BOOL pedWornRemove(Ped p, uint32_t id)
{
    Actor *a = actor(p);
    if (a)
        for (int i = 0; i < a->look.n; i++)
            if (a->look.pieces[i].item == id) {
                uint32_t cat = a->look.pieces[i].category;
                return pedWornRemoveCategories(p, &cat, 1);
            }
    return FALSE;
}
int pedBody(Ped p, VhBodyControl *out, int cap)
{
    Actor *a = actor(p);
    return a ? vw_list(out, cap, a->body, 2, sizeof *out) : -1;
}
BOOL pedBodySet(Ped p, uint32_t id, float value)
{
    Actor *a = actor(p);
    if (!a || !id || id > 2 || !(value >= -10 && value <= 10)) return FALSE;
    a->body[id - 1].value = value;
    return TRUE;
}
static VwPose *bone(Ped p, int tag)
{
    Actor *a = actor(p);
    return a && tag >= 1 && tag <= 4 ? &a->bones[tag - 1] : NULL;
}
bool vw_pose(Ped p, int tag, VwPose *out)
{
    int i = vw_idle_driver() ? vw_index(p, 0) : -1;
    if (i < 0 || tag < 1 || tag > 4 || !out) return false;
    *out = scene.actors[i].bones[tag - 1];
    return true;
}
BOOL pedBoneRotationSet(Ped p, int tag, float x, float y, float z)
{
    VwPose *b = bone(p, tag);
    if (!b || !isfinite(x) || !isfinite(y) || !isfinite(z)) return FALSE;
    b->rotation = (Vector3){x, y, z, 0};
    b->rotated = true;
    return TRUE;
}
BOOL pedBoneTransformSet(Ped p, int tag, float x, float y, float z, float sx, float sy, float sz)
{
    VwPose *b = bone(p, tag);
    if (!b || !(fabsf(x) <= 1 && fabsf(y) <= 1 && fabsf(z) <= 1 && sx >= .1f && sx <= 4 && sy >= .1f &&
                sy <= 4 && sz >= .1f && sz <= 4))
        return FALSE;
    b->offset = (Vector3){x, y, z, 0};
    b->scale = (Vector3){sx, sy, sz, 0};
    b->transformed = true;
    return TRUE;
}
void pedBoneRotationClear(Ped p, int tag)
{
    Actor *a = actor(p);
    if (a)
        for (int i = 0; i < 4; i++)
            if (!tag || tag == i + 1) a->bones[i].rotated = false;
}
void pedBoneTransformClear(Ped p, int tag)
{
    Actor *a = actor(p);
    if (a)
        for (int i = 0; i < 4; i++)
            if (!tag || tag == i + 1) a->bones[i].transformed = false;
}
int cameraViewMode(void)
{
    return vw_in_script() ? scene.view : -2;
}
BOOL cameraViewModeSet(int mode)
{
    if (!vw_in_script() || (mode != -1 && mode != 0 && mode != 2)) return FALSE;
    scene.view = mode < 0 ? 0 : mode;
    return TRUE;
}
BOOL timecycleSet(uint32_t key, float strength)
{
    if (!vw_participant() || key != 1 || !isfinite(strength)) return FALSE;
    scene.modifier = key;
    scene.strength = strength;
    return TRUE;
}
void timecycleClear(void)
{
    if (vw_participant()) scene.modifier = 0;
}
bool vw_modifier(uint32_t *key, float *strength)
{
    if (!vw_idle_driver() || !key || !strength || !scene.modifier) return false;
    *key = scene.modifier;
    *strength = scene.strength;
    return true;
}
BOOL timecycleVarGet(uint32_t key, float *out)
{
    if (!vw_in_script() || key < 1 || key > 2 || !out) return FALSE;
    *out = scene.held[key - 1] ? scene.vars[key - 1] : 1;
    return TRUE;
}
BOOL timecycleVarSet(uint32_t key, float value)
{
    if (!vw_in_script() || key < 1 || key > 2 || !isfinite(value)) return FALSE;
    scene.vars[key - 1] = value;
    scene.held[key - 1] = true;
    return TRUE;
}
void timecycleVarClear(uint32_t key)
{
    if (vw_in_script())
        for (unsigned i = 0; i < 2; ++i)
            if (!key || key == i + 1) scene.held[i] = false;
}
