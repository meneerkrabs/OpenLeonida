/* deck248: with the production default (heading convention unproven) the helm validates but never writes. */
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
static int writes;
_Alignas(16) static uint8_t pool_hdr[16], entry[160], info[0x80];
int fx_player(FxEntity* o) { *o = (FxEntity){{1, 77}}; return 1; }
int fx_coords(FxEntity e, FxVec3* o) { (void)e; *o = (FxVec3){1, 2, 3}; return 1; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
uint64_t fx_float(float v) { (void)v; return 0; } uint64_t fx_xy(float x, float y) { (void)x;(void)y; return 0; }
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4]) {
    (void)a;(void)n;
    if (h == 0x6eeeb50u) { out[0] = 2; out[1] = 88; } else if (h == 0x6f5ba70u) out[0] = 2;
    else if (h == 0x71a74c0u) { out[0] = 1; out[1] = 77; }
    else if (h == 0x6f5fa60u || h == 0x6f61490u) ++writes;
}
void fx_sound_ok(void) {} void fx_sound_fail(void) {}
#define DECK_POOL() (pool_hdr)
#define DECK_HANDLE(e, h) do { (void)(e); (h)[0] = 2; (h)[1] = 88; } while (0)
#include "../src/ship_deck.c"
int main(void) {
    *(uint64_t*)(info + 0x60) = UINT64_C(0xc5bd523449a93c6f);
    *(uint64_t*)(entry + 0x20) = (uint64_t)(uintptr_t)info;
    *(uint8_t**)pool_hdr = entry; *(uint32_t*)(pool_hdr + 8) = 160; *(uint32_t*)(pool_hdr + 12) = 1;
    g_flatdeckHelm = 1; g_padButtons = 0x10;
    for (int i = 0; i < 20; i++) ship_deck_tick();
    printf("st=%d h=%d w=%d\n", ship_deck_flatdeck_status(), g_flatdeckHelm, writes);
    assert(writes == 0 && g_flatdeckHelm == 0 && ship_deck_flatdeck_status() == FLATDECK_BLOCKED_HEADING);
    puts("deck248 blocked: default production build applies nothing, toggle reset OK");
    return 0;
}
