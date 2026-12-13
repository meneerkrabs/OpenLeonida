/* deck248: host test for the Flatdeck helm hook in ship_deck.c (no console). */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
#include "globals.h"
#include "tables.h"
#include "runtime.h"
#include "spooner_effects.h"

_Alignas(8) uint8_t ol_scratch[0x400];
uint32_t g_padButtons; int32_t g_flatdeckHelm; int32_t g_open;
uint64_t g_vsLast[2]; uintptr_t g_vsReq; TeleportState g_tp;
void tp_finish(float x, float y, float z, uint64_t* e, int v) { (void)x;(void)y;(void)z;(void)e;(void)v; }
int spooner_effects_entry(int i, FxEntity* o) { (void)i;(void)o; return 0; }
const VehicleRow kVeh[327];
int32_t g_vsIdx, g_vsDist;
uintptr_t spooner_spawn_resolve(uint32_t i) { (void)i; return 0; }
uint32_t spooner_spawn_object_id(void) { return 0; }

/* scripted world */
static int has_player = 1, has_veh = 1, driver_ok = 1, vtype = 2, pooled = 1;
static uint64_t pool_hash = UINT64_C(0xc5bd523449a93c6f);
static float game_heading = 30.0f;
static int n_head, n_vel, n_other; static uint64_t last_head_args[3], last_vel[4];
_Alignas(16) static uint8_t entries[2][160], infoblk[0x80]; _Alignas(16) static uint8_t pool_hdr[16];
static uint8_t* pool_ptr_cell;
uintptr_t GAME_POOL_PTR;
static const FxEntity PED = {{1, 77}}, VEH = {{2, 88}};

int fx_player(FxEntity* o) { if (!has_player) return 0; *o = PED; return 1; }
int fx_coords(FxEntity e, FxVec3* o) { if (!fx_valid(e)) return 0; *o = (FxVec3){100, 200, 5}; return 1; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
uint64_t fx_float(float v) { uint32_t b; memcpy(&b, &v, 4); return b; }
uint64_t fx_xy(float x, float y) { float f[2] = {x, y}; uint64_t v; memcpy(&v, f, 8); return v; }
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4]) {
    (void)n;
    if (h == 0x6eeeb50u) { assert(a[2] == 0); out[0] = has_veh ? VEH.slot[0] : 0; out[1] = has_veh ? VEH.slot[1] : 0; }
    else if (h == 0x6f5ba70u) out[0] = vtype;
    else if (h == 0x71a74c0u) { assert((int32_t)a[2] == -1 && a[0] == VEH.slot[0]); out[0] = driver_ok ? PED.slot[0] : 0; out[1] = driver_ok ? PED.slot[1] : 0; }
    else if (h == 0x6f5eaf0u) { memset(out, 0, 32); memcpy(&out[0], &game_heading, 4); }
    else if (h == 0x6f5fa60u) { assert(a[0] == VEH.slot[0] && a[1] == VEH.slot[1]); memcpy(last_head_args, a, 24); ++n_head; }
    else if (h == 0x6f61490u) { assert(a[0] == VEH.slot[0]); memcpy(last_vel, a, 32); ++n_vel; }
    else ++n_other;
}
void fx_sound_ok(void) {} void fx_sound_fail(void) {}
/* game pool as the code reads it: GAME_VEHICLE_POOL -> pool* ; DECK_HANDLE writes the handle */
static void handle_from_entry(uintptr_t e, uint64_t* h, int n) { (void)n; (void)e; h[0] = VEH.slot[0]; h[1] = VEH.slot[1]; }
#define DECK_POOL() ((uint8_t*)pool_hdr_p())
static uint8_t* pool_hdr_p(void) { return pooled ? pool_hdr : 0; }
#define DECK_HANDLE(entry, h) handle_from_entry((uintptr_t)(entry), (h), 2)
#define DECK_FLATDECK_HEADING_PROVEN 1
#include "../src/ship_deck.c"

static void setup(void) {
    memset(entries, 0, sizeof entries); memset(infoblk, 0, sizeof infoblk);
    *(uint64_t*)(infoblk + 0x60) = pool_hash;
    *(uint64_t*)(entries[0] + 0x20) = (uint64_t)(uintptr_t)infoblk;
    *(uint8_t**)pool_hdr = &entries[0][0];
    *(uint32_t*)(pool_hdr + 8) = 160; *(uint32_t*)(pool_hdr + 12) = 1;
}
static void reset(void) {
    has_player = has_veh = driver_ok = pooled = 1; vtype = 2; game_heading = 30.0f;
    pool_hash = UINT64_C(0xc5bd523449a93c6f); setup();
    n_head = n_vel = n_other = 0; g_padButtons = 0; g_open = 0; g_flatdeckHelm = 0;
    s_fd.on = 0; s_fd.status = 0; s_boat.active = 0; s_boatTicks = 0; s_deck.active = 0; s_follow = 0;
}
static void tick(void) { ship_deck_tick(); }

int main(void) {
    /* default off: nothing is called */
    reset(); tick(); tick();
    assert(n_head == 0 && n_vel == 0 && n_other == 0 && ship_deck_flatdeck_status() == FLATDECK_OFF);

    /* request on valid Flatdeck as driver: drives, pad up accelerates */
    reset(); g_flatdeckHelm = 1; g_padButtons = 0x10;
    for (int i = 0; i < 200; i++) tick();
    assert(g_flatdeckHelm == 1 && ship_deck_flatdeck_status() == FLATDECK_ON && n_head == 200 && n_vel == 200);
    float vx, vy; memcpy(&vx, (char*)&last_vel[2], 4); memcpy(&vy, (char*)&last_vel[2] + 4, 4);
    assert(vx*vx + vy*vy > 0.5f);
    /* bearing = 360-30 = 330 -> velocity points towards (sin330, cos330) = (-.5,+.87) */
    assert(vx < 0 && vy > 0);

    /* dpad ignored while menu open: speed stays 0 */
    reset(); g_flatdeckHelm = 1; g_padButtons = 0x10; g_open = 1;
    for (int i = 0; i < 50; i++) tick();
    memcpy(&vx, (char*)&last_vel[2], 4); memcpy(&vy, (char*)&last_vel[2] + 4, 4);
    assert(vx == 0 && vy == 0);

    /* exit stops and resets toggle, no further writes */
    reset(); g_flatdeckHelm = 1; tick(); assert(n_head == 1);
    has_veh = 0; tick();
    assert(g_flatdeckHelm == 0 && ship_deck_flatdeck_status() == FLATDECK_EXITED);
    int h = n_head; has_veh = 1; tick(); tick(); assert(n_head == h);

    /* refusals: reset toggle, never write */
    reset(); g_flatdeckHelm = 1; has_veh = 0; tick();
    assert(g_flatdeckHelm == 0 && n_head == 0 && n_vel == 0);
    reset(); g_flatdeckHelm = 1; driver_ok = 0; tick();
    assert(g_flatdeckHelm == 0 && ship_deck_flatdeck_status() == FLATDECK_NOT_DRIVER && n_head == 0);
    reset(); g_flatdeckHelm = 1; pool_hash = 0x1234; setup(); tick();
    assert(g_flatdeckHelm == 0 && ship_deck_flatdeck_status() == FLATDECK_WRONG_MODEL && n_head == 0 && n_vel == 0);
    reset(); g_flatdeckHelm = 1; pooled = 0; tick();
    assert(g_flatdeckHelm == 0 && ship_deck_flatdeck_status() == FLATDECK_WRONG_MODEL && n_head == 0);
    reset(); g_flatdeckHelm = 1; vtype = 1; tick();
    assert(g_flatdeckHelm == 0 && ship_deck_flatdeck_status() == FLATDECK_NOT_VEHICLE);
    reset(); g_flatdeckHelm = 1; game_heading = 400.0f; tick();
    assert(g_flatdeckHelm == 0 && ship_deck_flatdeck_status() == FLATDECK_INVALID && n_head == 0);
    reset(); g_flatdeckHelm = 7; tick(); assert(g_flatdeckHelm == 0 && n_head == 0);
    reset(); g_flatdeckHelm = 1; s_boat.active = 1; tick();
    assert(g_flatdeckHelm == 0 && ship_deck_flatdeck_status() == FLATDECK_CONFLICT); /* n_head telt hier de bestaande boot-besturing mee */

    /* driver swapped mid-drive stops */
    reset(); g_flatdeckHelm = 1; tick(); driver_ok = 0; tick();
    assert(g_flatdeckHelm == 0 && n_head == 1);

    /* user switches off: stops without error */
    reset(); g_flatdeckHelm = 1; tick(); g_flatdeckHelm = 0; tick(); tick();
    assert(n_head == 1 && ship_deck_flatdeck_status() == FLATDECK_OFF);
    puts("deck248 flatdeck: 14 checks OK");
    return 0;
}
