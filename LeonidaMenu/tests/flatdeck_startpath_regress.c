/* flatdeck_startpath_regress: offline host regressietest voor het opstartpad van de Flatdeck-helm.
 * Geen console, geen loader/hook. Bouwen: zie tests/flatdeck_startpath_regress.sh.
 *   -DCASE=1  pool met stride 16: fd_model_is_flatdeck leest info op +0x20 buiten het slot (ASan)
 *   -DCASE=2  helm stopt zelf (fd_stop) maar g_valRev blijft gelijk: menu-rij toont ouder 1/status
 *   -DCASE=3  (bewezen-stand) andere dpad-bediening start NA de helm: helm blijft schrijven
 * Verwachting nu: elke case FAILt (reproduceert de fout). Na de voorgestelde fix: PASS. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fx.h"
#include "globals.h"
#include "tables.h"
#include "runtime.h"
#include "spooner_effects.h"
#ifndef CASE
#define CASE 1
#endif
#if CASE == 3
#define DECK_FLATDECK_HEADING_PROVEN 1
#endif
_Alignas(8) uint8_t ol_scratch[0x400];
uint32_t g_padButtons; int32_t g_flatdeckHelm; int32_t g_open; int32_t g_valRev;
uint64_t g_vsLast[2]; uintptr_t g_vsReq; TeleportState g_tp;
void tp_finish(float x, float y, float z, uint64_t* e, int v) { (void)x;(void)y;(void)z;(void)e;(void)v; }
int spooner_effects_entry(int i, FxEntity* o) { (void)i;(void)o; return 0; }
const VehicleRow kVeh[327];
int32_t g_vsIdx, g_vsDist;
uintptr_t spooner_spawn_resolve(uint32_t i) { (void)i; return 0; }
uint32_t spooner_spawn_object_id(void) { return 0; }
static int writes;
_Alignas(16) static uint8_t pool_hdr[16], info[0x80];
int fx_player(FxEntity* o) { *o = (FxEntity){{1, 77}}; return 1; }
int fx_coords(FxEntity e, FxVec3* o) { (void)e; *o = (FxVec3){1, 2, 3}; return 1; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
uint64_t fx_float(float v) { (void)v; return 0; } uint64_t fx_xy(float x, float y) { (void)x;(void)y; return 0; }
static int in_veh = 1;
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4]) {
    (void)a;(void)n;
    if (h == 0x6eeeb50u) { out[0] = in_veh ? 2 : 0; out[1] = in_veh ? 88 : 0; } else if (h == 0x6f5ba70u) out[0] = 2;
    else if (h == 0x71a74c0u) { out[0] = 1; out[1] = 77; }
    else if (h == 0x6f5eaf0u) { float f = 30.0f; memset(out, 0, 32); memcpy(out, &f, 4); }
    else if (h == 0x6f5fa60u || h == 0x6f61490u) ++writes;
}
void fx_sound_ok(void) {} void fx_sound_fail(void) {}
#define DECK_POOL() (pool_hdr)
#define DECK_HANDLE(e, h) do { (void)(e); (h)[0] = 2; (h)[1] = 88; } while (0)
#include "../src/ship_deck.c"

int main(void) {
    *(uint64_t*)(info + 0x60) = UINT64_C(0xc5bd523449a93c6f);
#if CASE == 1
    /* slot van 16 bytes: info op +0x20 ligt buiten het slot. Exact gealloceerd, dus ASan ziet de overrun. */
    uint8_t* e = calloc(1, 16);
    *(uint8_t**)pool_hdr = e; *(uint32_t*)(pool_hdr + 8) = 16; *(uint32_t*)(pool_hdr + 12) = 1;
    g_flatdeckHelm = 1; ship_deck_tick();
    free(e);
    puts("CASE1 PASS: geen leesactie buiten het poolslot");
#else
    static uint8_t entry[160];
    *(uint64_t*)(entry + 0x20) = (uint64_t)(uintptr_t)info;
    *(uint8_t**)pool_hdr = entry; *(uint32_t*)(pool_hdr + 8) = 160; *(uint32_t*)(pool_hdr + 12) = 1;
#if CASE == 2
    g_flatdeckHelm = 1; g_valRev = 5; in_veh = 0;      /* aanvraag zonder voertuig -> fd_stop zet helm terug op 0 */
    ship_deck_tick();
    assert(g_flatdeckHelm == 0 && ship_deck_flatdeck_status() == FLATDECK_EXITED);
    if (g_valRev == 5) { puts("CASE2 FAIL: helm=0 en status gewijzigd, g_valRev ongewijzigd -> menu tekent niet opnieuw"); return 1; }
    puts("CASE2 PASS");
#else
    g_flatdeckHelm = 1; g_padButtons = 0x10;
    ship_deck_tick(); ship_deck_tick();
    assert(ship_deck_flatdeck_status() == FLATDECK_ON);
    s_boat.active = 1; writes = 0;                       /* andere dpad-bediening start nu */
    ship_deck_tick();
    if (writes && g_flatdeckHelm == 1) { puts("CASE3 FAIL: helm blijft heading/velocity schrijven naast andere dpad-bediening"); return 1; }
    puts("CASE3 PASS");
#endif
#endif
    return 0;
}
