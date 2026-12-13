#include "ship_link.h"
#include "fx.h"
#include "spooner_effects.h"
#include <stdint.h>

extern uint8_t ol_scratch[0x400];

#define LINK_OFF 0x380u
#define LINK_MAGIC 0x53484c4bu
/* ATTACH_ENTITY_TO_ENTITY: tools/game/native_handlers.tsv 2199, handler 0x6f63bb0. De vorm is
 * [child0, child1, parent0, parent1, bone, XY(ox,oy), F(oz), XY(rx,ry), F(rz), p5, p6, p7, p8];
 * shapes.json telt 13 slots, de disassembly van de handler leest er 14, dus we geven er 14 mee
 * (de extra slot is nul). Geen van beide is op de console bewezen: dit is de meethaak. */
#define NATIVE_ATTACH ((uintptr_t)0x6f63bb0u)

typedef struct { volatile uint32_t magic, op; volatile int32_t result; uint32_t pad;
                 uint64_t child[2], parent[2]; } LinkReq;

static uint64_t ship_entity_type(const uint64_t handle[2])
{
    uint64_t result[4] = {0, 0, 0, 0};
    if (!(handle[0] | handle[1])) return 0;
    fx_native(0x6f5ba70u, handle, 2, result); /* GET_ENTITY_TYPE */
    return result[0] & UINT64_C(0xffffffff);
}

static void attach_object(const uint64_t child[2], const uint64_t parent[2], float height)
{
    {
        uint64_t a[14];
        a[0] = child[0]; a[1] = child[1];
        a[2] = parent[0]; a[3] = parent[1];
        a[4] = 0;                       /* bone */
        a[5] = fx_xy(0.0f, 0.0f);       /* offset x, y */
        a[6] = fx_float(height);        /* offset z */
        a[7] = fx_xy(0.0f, 0.0f);       /* rotation x, y */
        a[8] = fx_float(0.0f);          /* rotation z */
        a[9] = 0;
        a[10] = 1;                      /* soft pinning */
        a[11] = 1;                      /* keep collision */
        a[12] = 0;                      /* not a ped */
        a[13] = 0;                      /* no vertex, not fixed */
        fx_native(NATIVE_ATTACH, a, 14, 0);
    }
}

static unsigned s_queue_current;

void ship_link_queue_current(void)
{
    __atomic_store_n(&s_queue_current, 1, __ATOMIC_RELEASE);
}

static int attach_current(void)
{
    FxEntity ped, candidate, nearest;
    FxVec3 center, pos;
    uint64_t result[4] = {0, 0, 0, 0};
    float best = 64.0f;
    int found = 0;
    if (!fx_player(&ped)) return 0;
    const uint64_t args[3] = {ped.slot[0], ped.slot[1], 0}; /* solely current vehicle */
    fx_native(0x6eeeb50u, args, 3, result);
    FxEntity vehicle = {{result[0], result[1]}};
    if (ship_entity_type(vehicle.slot) != 2 || !fx_coords(vehicle, &center)) return 0;
    for (int i = 0; i < SPOONER_ROSTER_MAX; ++i) {
        int kind = spooner_effects_entry(i, &candidate);
        if (!kind) break;
        if (kind != SPOONER_KIND_OBJECT || ship_entity_type(candidate.slot) != 3 ||
            !fx_coords(candidate, &pos)) continue;
        float x = pos.x - center.x, y = pos.y - center.y, z = pos.z - center.z;
        float d = x*x + y*y + z*z;
        if (d < best) { best = d; nearest = candidate; found = 1; }
    }
    if (!found) return 0;
    /* For the visual test, keep the marker above the carrier, not in its hull. */
    attach_object(nearest.slot, vehicle.slot, 3.0f);
    return 1;
}

void ship_link_tick(void)
{
    if (__atomic_exchange_n(&s_queue_current, 0, __ATOMIC_ACQ_REL)) {
        if (attach_current()) fx_sound_ok(); /* dispatched, not visually confirmed */
        else fx_sound_fail();
    }
    LinkReq *r = (LinkReq *)(void *)(ol_scratch + LINK_OFF);
    uint32_t magic = r->magic;
    if (magic != LINK_MAGIC) return;
    if (r->op != 1) { r->result = -2; r->magic = 0; return; }
    if ((r->child[0] == r->parent[0] && r->child[1] == r->parent[1]) ||
        ship_entity_type(r->child) != 3 || ship_entity_type(r->parent) != 2) {
        r->result = -1;
        r->magic = 0;
        return;
    }
    attach_object(r->child, r->parent, 0.0f);
    r->result = 1;
    r->magic = 0;
}
