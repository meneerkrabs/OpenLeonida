/* flatdeck_chain250: offline ketentest van de echte Flatdeck-menuketen (geen console, geen deploy).
 *
 * Echt gelinkt: mcp_menu.c (menu_page/menu_set/menu_state), vehx_menu.c, tables/menu_vehx.c (rij 124/1),
 * ship_deck.c (flatdeck_tick, via #include zodat pool/handle-haken van de host kunnen), ship_vehicle/bridge/steer.
 * Hoststub: items.c-routering (get_item/page_items -> vehx_menu_*), de natives (fx_native) en de wereld.
 * Zie flatdeck_chain250.sh. Build -DCHAIN_PROVEN=1 zet DECK_FLATDECK_HEADING_PROVEN=1 (productie: 0).
 *
 * Uitkomst per controle: "PASS" of "FAIL"; FAIL op een bewuste koppelingsgat-controle (GAP) bewijst dat de
 * koppeling in productie ontbreekt. Exitcode = aantal FAIL. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fx.h"
#include "globals.h"
#include "tables.h"
#include "runtime.h"
#include "spooner_effects.h"
#include "mcp_menu.h"
#include "vehx_menu.h"
#include "vehx_effects.h"

/* ---- hoststub: menu-globals zoals mcp_menu.c ze leest --------------------------------------------- */
int32_t g_page, g_sel, g_depth, g_valRev, g_maxVisible = 18; bool g_lblQuiet;
_Alignas(8) uint8_t ol_scratch[0x400];
uint32_t g_padButtons; int32_t g_open;
uint64_t g_vsLast[2]; uintptr_t g_vsReq; TeleportState g_tp;
void tp_finish(float x, float y, float z, uint64_t *e, int v) { (void)x; (void)y; (void)z; (void)e; (void)v; }
int spooner_effects_entry(int i, FxEntity *o) { (void)i; (void)o; return 0; }
const VehicleRow kVeh[327];
int32_t g_vsIdx, g_vsDist;
uintptr_t spooner_spawn_resolve(uint32_t i) { (void)i; return 0; }
uint32_t spooner_spawn_object_id(void) { return 0; }

/* items.c/pad.c-routering voor pagina 123/124 zoals in productie (items.c:446, pad.c:102) */
int32_t page_items(int32_t page) { return vehx_menu_page(page) ? vehx_menu_count(page) : 0; }
int get_item(int page, int index, MenuItem *item, char *label) {
    if (!vehx_menu_page(page)) return 0;
    return vehx_menu_item(page, index, item, label);
}
const char *menu_page_title(int page) { return vehx_menu_page(page) ? vehx_menu_title(page) : 0; }
void go(int32_t page, int32_t sel) { g_page = page; g_sel = sel; }
void run_action(const MenuItem *item) { (void)item; }
int anim_effects_quick(int g, int r, int t) { (void)g; (void)r; (void)t; return 0; }
int32_t g_animTarget;
int vehx_effects_post(int32_t p, uint8_t a, int32_t arg) { (void)p; (void)a; (void)arg; return 0; }
void vehx_effects_tick(void) {}
int self_menu_page(int32_t p) { (void)p; return 0; }
int spooner_browser_page(int p) { (void)p; return 0; }
int spooner_browser_enter(int p, int a) { (void)p; (void)a; return 0; }
int objectbrowser_page(int p) { (void)p; return 0; }
const MenuPage kPages[84];

/* ---- hoststub: wereld --------------------------------------------------------------------------- */
static int has_player = 1, has_veh = 1, driver_ok = 1, vtype = 2, pooled = 1;
static uint64_t pool_hash = UINT64_C(0xc5bd523449a93c6f);
static float game_heading = 30.0f;
static int n_head, n_vel, n_other; static uint64_t last_vel[4];
_Alignas(16) static uint8_t entries[2][160], infoblk[0x80]; _Alignas(16) static uint8_t pool_hdr[16];
static const FxEntity PED = {{1, 77}}, VEH = {{2, 88}};
int fx_player(FxEntity *o) { if (!has_player) return 0; *o = PED; return 1; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_coords(FxEntity e, FxVec3 *o) { if (!fx_valid(e)) return 0; *o = (FxVec3){100, 200, 5}; return 1; }
uint64_t fx_float(float v) { uint32_t b; memcpy(&b, &v, 4); return b; }
uint64_t fx_xy(float x, float y) { float f[2] = {x, y}; uint64_t v; memcpy(&v, f, 8); return v; }
void fx_native(uintptr_t h, const uint64_t *a, int n, uint64_t out[4]) {
    (void)n; (void)a;
    if (h == 0x6eeeb50u) { out[0] = has_veh ? VEH.slot[0] : 0; out[1] = has_veh ? VEH.slot[1] : 0; }
    else if (h == 0x6f5ba70u) out[0] = vtype;
    else if (h == 0x71a74c0u) { out[0] = driver_ok ? PED.slot[0] : 0; out[1] = driver_ok ? PED.slot[1] : 0; }
    else if (h == 0x6f5eaf0u) { memset(out, 0, 32); memcpy(&out[0], &game_heading, 4); }
    else if (h == 0x6f5fa60u) ++n_head;
    else if (h == 0x6f61490u) { memcpy(last_vel, a, 32); ++n_vel; }
    else ++n_other;
}
void fx_sound_ok(void) {} void fx_sound_fail(void) {}
static void handle_from_entry(uintptr_t e, uint64_t *h, int n) { (void)n; (void)e; h[0] = VEH.slot[0]; h[1] = VEH.slot[1]; }
static uint8_t *pool_hdr_p(void) { return pooled ? pool_hdr : 0; }
#define DECK_POOL() ((uint8_t *)pool_hdr_p())
#define DECK_HANDLE(entry, h) handle_from_entry((uintptr_t)(entry), (h), 2)
#ifdef CHAIN_PROVEN
#define DECK_FLATDECK_HEADING_PROVEN 1
#endif
#include "../src/ship_deck.c"      /* de echte flatdeck_tick + ship_deck_tick, ongewijzigd */

/* ---- hulpfuncties ------------------------------------------------------------------------------- */
static int fails, checks;
#define CHECK(name, cond) do { ++checks; if (cond) printf("PASS %s\n", name); else { ++fails; printf("FAIL %s\n", name); } } while (0)

static void setup_pool(void) {
    memset(entries, 0, sizeof entries); memset(infoblk, 0, sizeof infoblk);
    *(uint64_t *)(infoblk + 0x60) = pool_hash;
    *(uint64_t *)(entries[0] + 0x20) = (uint64_t)(uintptr_t)infoblk;
    *(uint8_t **)pool_hdr = &entries[0][0];
    *(uint32_t *)(pool_hdr + 8) = 160; *(uint32_t *)(pool_hdr + 12) = 1;
}
static void reset(void) {
    has_player = has_veh = driver_ok = pooled = 1; vtype = 2; game_heading = 30.0f;
    pool_hash = UINT64_C(0xc5bd523449a93c6f); setup_pool();
    n_head = n_vel = n_other = 0; g_padButtons = 0; g_open = 0; g_flatdeckHelm = 0; g_page = 0; g_sel = 0;
    s_fd.on = 0; s_fd.status = 0; s_boat.active = 0; s_boatTicks = 0; s_deck.active = 0; s_follow = 0;
}
static void tick(int n) { while (n-- > 0) ship_deck_tick(); }

/* de MCP-rpc zoals de menubrug hem aanroept */
static char reply[4096];
static int rpc(const char *tool, const char *args) {
    char name[64]; char *p = reply, *end = reply + sizeof reply - 1;
    snprintf(name, sizeof name, "\"%s\"", tool);
    int ok = ol_mcp_menu(name, name + strlen(name), args, args ? args + strlen(args) : 0, &p, end);
    *p = 0; return ok;
}
static int is_err(void) { return strstr(reply, "\"isError\":true") != 0; }
static int menu_set_helm(int v) { char a[64]; snprintf(a, sizeof a, "{\"page\":124,\"row\":1,\"value\":%d}", v); return rpc("menu_set", a); }
static int menu_helm_value(void) { /* via menu_page, zoals flatdeck_helm.py _read doet */
    if (!rpc("menu_page", "{\"page\":124}")) return -99;
    const char *r = strstr(reply, "\\n1|2|0|0|"); if (!r) return -98;
    return atoi(r + 10);
}

int main(void) {
    /* A. keten bestaat: menu-rij 124/1 is de echte g_flatdeckHelm */
    reset();
    CHECK("A1 menu_page 124 toont rij 1 = type 2 'Flatdeck helm' waarde 0",
          rpc("menu_page", "{\"page\":124}") && !is_err() && strstr(reply, "\\n1|2|0|0|0|Flatdeck helm") != 0);
    CHECK("A2 menu_set 124/1=1 schrijft in g_flatdeckHelm", menu_set_helm(1) && !is_err() && g_flatdeckHelm == 1);
    CHECK("A3 menu_page leest 1 terug", menu_helm_value() == 1);
    CHECK("A4 menu_set clampt 7 naar 1 en -3 naar 0 (nooit een ongeldige waarde via menu)",
          (menu_set_helm(7), g_flatdeckHelm == 1) && (menu_set_helm(-3), g_flatdeckHelm == 0));
    CHECK("A5 rij 2 en pagina 125 bestaan niet (fail-closed)",
          rpc("menu_set", "{\"page\":124,\"row\":2,\"value\":1}") && is_err() && g_flatdeckHelm == 0 &&
          rpc("menu_page", "{\"page\":125}") && is_err());
    CHECK("A6 menu_set op de verkeerde rij (124/0 = tekstrij) raakt de helm niet",
          rpc("menu_set", "{\"page\":124,\"row\":0,\"value\":1}") && is_err() && g_flatdeckHelm == 0);
    CHECK("A7 menu_set met extra veld of zonder value wordt geweigerd",
          rpc("menu_set", "{\"page\":124,\"row\":1}") && is_err() && g_flatdeckHelm == 0 &&
          rpc("menu_set", "{\"page\":124,\"row\":1,\"value\":1,\"x\":1}") && is_err() && g_flatdeckHelm == 0);

    /* B. tick-aanroep in productie: teleport_tick roept ship_deck_tick (statische bronscheck door .sh) */

    /* C. status na aanvraag via het menu, zonder tick: verzoek ligt er, status nog OFF */
    reset(); menu_set_helm(1);
    CHECK("C1 vóór de tick: status OFF, geen enkele native", ship_deck_flatdeck_status() == FLATDECK_OFF && n_head + n_vel + n_other == 0);

#ifndef CHAIN_PROVEN
    /* D. productiestand: richtingsconventie onbewezen -> valideert, past NIETS toe, zet helm terug */
    reset(); menu_set_helm(1); g_padButtons = 0x10; tick(50);
    CHECK("D1 productie: status BLOCKED_HEADING", ship_deck_flatdeck_status() == FLATDECK_BLOCKED_HEADING);
    CHECK("D2 productie: nul schrijfnatives (heading/velocity) ondanks dpad", n_head == 0 && n_vel == 0);
    CHECK("D3 productie: menu toont de helm weer als 0", menu_helm_value() == 0);
#else
    /* E. bewezen-stand: echte besturing */
    reset(); menu_set_helm(1); g_padButtons = 0x10; tick(200);
    CHECK("E1 menu-aanvraag -> status ON, 200 heading+velocity-schrijfacties",
          ship_deck_flatdeck_status() == FLATDECK_ON && n_head == 200 && n_vel == 200 && menu_helm_value() == 1);
    { float vx, vy; memcpy(&vx, (char *)&last_vel[2], 4); memcpy(&vy, (char *)&last_vel[2] + 4, 4);
      CHECK("E2 dpad omhoog geeft snelheid in reisrichting (bearing 330)", vx < 0 && vy > 0 && vx * vx + vy * vy > 0.5f); }
    reset(); menu_set_helm(1); g_padButtons = 0x10; g_open = 1; tick(50);
    { float vx, vy; memcpy(&vx, (char *)&last_vel[2], 4); memcpy(&vy, (char *)&last_vel[2] + 4, 4);
      CHECK("E3 menu open (via menu_state open=1): dpad is navigatie, snelheid 0", vx == 0 && vy == 0); }
    reset(); rpc("menu_state", "{\"open\":1}"); menu_set_helm(1); g_padButtons = 0x10; tick(50);
    { float vx, vy; memcpy(&vx, (char *)&last_vel[2], 4); memcpy(&vy, (char *)&last_vel[2] + 4, 4);
      CHECK("E3b menu_state open=1 echt via keten: snelheid 0", g_open == 1 && vx == 0 && vy == 0); }
    /* verlies van stoel */
    reset(); menu_set_helm(1); tick(1); has_veh = 0; tick(1);
    { int h = n_head, v = n_vel; has_veh = 1; tick(3);
      CHECK("F1 uitgestapt: status EXITED, helm 0, menu 0, daarna geen schrijfacties",
            ship_deck_flatdeck_status() == FLATDECK_EXITED && g_flatdeckHelm == 0 && menu_helm_value() == 0 && n_head == h && n_vel == v); }
    reset(); menu_set_helm(1); tick(1); driver_ok = 0; tick(1);
    CHECK("F2 bestuurder gewisseld: stopt, helm 0, geen extra schrijfacties", g_flatdeckHelm == 0 && n_head == 1 &&
          ship_deck_flatdeck_status() == FLATDECK_EXITED);
    reset(); menu_set_helm(1); tick(1); has_player = 0; tick(1);
    CHECK("F3 speler weg (fx_player faalt): stopt", g_flatdeckHelm == 0 && n_head == 1 && ship_deck_flatdeck_status() == FLATDECK_EXITED);
    reset(); menu_set_helm(1); tick(1); menu_set_helm(0); tick(2);
    CHECK("F4 gebruiker zet uit via menu: OFF, geen verdere schrijfacties", n_head == 1 && ship_deck_flatdeck_status() == FLATDECK_OFF);
    /* foutpaden bij start */
    reset(); menu_set_helm(1); driver_ok = 0; tick(1);
    CHECK("G1 niet bestuurder: NOT_DRIVER, helm 0, nul writes", ship_deck_flatdeck_status() == FLATDECK_NOT_DRIVER && g_flatdeckHelm == 0 && n_head == 0 && n_vel == 0);
    reset(); menu_set_helm(1); pool_hash = 0x1234; setup_pool(); tick(1);
    CHECK("G2 verkeerd model: WRONG_MODEL, nul writes", ship_deck_flatdeck_status() == FLATDECK_WRONG_MODEL && g_flatdeckHelm == 0 && n_head == 0 && n_vel == 0);
    reset(); menu_set_helm(1); pooled = 0; tick(1);
    CHECK("G3 geen voertuigpool: WRONG_MODEL, nul writes", ship_deck_flatdeck_status() == FLATDECK_WRONG_MODEL && g_flatdeckHelm == 0 && n_head == 0);
    reset(); menu_set_helm(1); vtype = 1; tick(1);
    CHECK("G4 geen voertuig-entiteit: NOT_VEHICLE", ship_deck_flatdeck_status() == FLATDECK_NOT_VEHICLE && g_flatdeckHelm == 0 && n_head == 0);
    reset(); menu_set_helm(1); game_heading = 400.0f; tick(1);
    CHECK("G5 heading buiten 0..360: INVALID, nul writes", ship_deck_flatdeck_status() == FLATDECK_INVALID && g_flatdeckHelm == 0 && n_head == 0);
    reset(); menu_set_helm(1); s_boat.active = 1; tick(1);
    CHECK("G6 andere dpad-bediening actief: CONFLICT, helm 0", ship_deck_flatdeck_status() == FLATDECK_CONFLICT && g_flatdeckHelm == 0);
    reset(); g_flatdeckHelm = 7; tick(1);
    CHECK("G7 waarde 7 (buiten menu om): INVALID, helm 0, nul writes", ship_deck_flatdeck_status() == FLATDECK_INVALID && g_flatdeckHelm == 0 && n_head == 0 && n_vel == 0);
    reset(); menu_set_helm(1); has_veh = 0; tick(1);
    CHECK("G8 niet in voertuig bij aanvraag: EXITED, helm 0, menu 0", ship_deck_flatdeck_status() == FLATDECK_EXITED && menu_helm_value() == 0 && n_head == 0);
#endif

    /* H. KOPPELINGSGAT: de status van de stoel is via het menu niet te lezen. flatdeck_helm.py kan na een
     *    geblokkeerde/uitgestapte aanvraag alleen 'active: false' zien, niet waarom. Vereist: een menu-rij
     *    (op pagina 124) die ship_deck_flatdeck_status() toont. In productie ontbreekt die. */
    reset(); menu_set_helm(1); tick(1);   /* productie: BLOCKED_HEADING; bewezen: ON/aanvraag actief */
    {
        int exposed = 0;
        int n = vehx_menu_count(VEHX_HANDLING_PAGE);
        for (int i = 0; i < n; ++i) {
            MenuItem it; char lb[64];
            if (vehx_menu_item(VEHX_HANDLING_PAGE, i, &it, lb) && it.label &&
                it.type == 5 && !strcmp(it.label, DECK_FLATDECK_HEADING_PROVEN ? "Helm status: ON" : "Helm status: BLOCKED_HEADING")) exposed = 1;
        }
        CHECK("H1 GAP: menu (pagina 124) toont de Flatdeck-status (ship_deck_flatdeck_status) als rij", exposed);
    }
    printf("flatdeck_chain250: %d controles, %d FAIL\n", checks, fails);
    return fails;
}
