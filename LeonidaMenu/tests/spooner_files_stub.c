/* Host stand-in for the game side of spooner_files.c: scripted entity reads, the Spooner roster, the object
 * creator, the keyboard and the frame counter. Linked with the module, map_loader.c, spooner_spawn.c and
 * fs_client_stub.c into one shared library by test_spooner_files.py; that test drives it through the sf_*
 * functions. Test only. */
#include <stdio.h>
#include <string.h>
#include "fx.h"
#include "offsets.h"
#include "tables.h"
#include "spooner_effects.h"
#include "spooner_spawn.h"
#include "map_loader.h"
#include "osk.h"
#include "fs_client.h"
#include "spooner_files.h"

void sf_frame(void);

int32_t g_frame, g_page, g_rev, g_spoonerFreeze;
int g_creates, g_ok, g_fail, g_wrong, g_player = 1;
static FxEntity g_ped = {{0x1111, 0x2222}};
static FxVec3 g_player_pos = {10.0f, 20.0f, 30.0f};
/* memory words: entity + 0x20 -> info, info + 0x60 -> model */
static struct { uintptr_t addr; uint64_t value; } g_word[512];
static int g_word_n;
static struct { uint64_t handle[2]; uintptr_t entity; } g_resolve[512];
static int g_resolve_n;
/* scripted natives: every call of a scripted handler takes the next row */
static struct { uintptr_t handler; uint64_t out[4]; } g_script[512];
static int g_script_n, g_script_at;
static struct { uintptr_t handler; int slots; uint64_t args[12]; } g_calls[2048];
static int g_call_n;
/* the object creator: the request of the last call and the result block the game fills on a later frame */
static SpoonerSpawnResult* g_pending_result;
static uint64_t g_pending_model;
static int g_spawn_n;
static uint64_t g_created_model[600];
static float g_created_pos[600][3];
static int g_created_n;
/* the Spooner roster: handles in adoption order */
static struct { FxEntity e; int kind; } g_roster[600];
static int g_roster_n;
static uintptr_t g_handle_entity[600];
static int g_handle_n;

uint64_t fx_read64(uintptr_t a)
{
    if (a == SPOONER_SPAWN_MANAGER_GLOBAL) return 0x20000;
    if (a == 0x20018) return UINT64_C(0x700000003);
    if (a == SPOONER_SPAWN_POOL_TABLE + 4 * 8) return 0x30000;
    if (a == 0x30000) return 0x40000;                 /* pool entries base */
    if (a == 0x30020) return 0x50000;                 /* pool flags array */
    if (a == 0xe0dbcb0) return 0;
    for (int i = 0; i < g_word_n; ++i) if (g_word[i].addr == a) return g_word[i].value;
    return 0;
}
uint32_t fx_read32(uintptr_t a)
{
    if (a == 0x30008) return 0x50;                    /* pool stride */
    if (a == 0x3000c) return 0x100;                   /* pool count */
    if (a == 0x30028) return 0x3f;                    /* pool live mask */
    if (a >= 0x50000 && a < 0x50400) return (1u << 17) | 0x3fu; /* live entry of generation 1 */
    return 0;
}
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n)
{
    (void)n;
    if (f == GAME_ENTITY_FROM_HANDLE) {
        const uint64_t* h = (const uint64_t*)(uintptr_t)a[0];
        if (!(h[0] | h[1])) return 0;
        for (int i = 0; i < g_resolve_n; ++i)
            if (g_resolve[i].handle[0] == h[0] && g_resolve[i].handle[1] == h[1]) return g_resolve[i].entity;
        return 0;
    }
    if (f == GAME_HANDLE_FROM_ENTITY) {
        FxEntity* out = (FxEntity*)(uintptr_t)a[1];
        out->slot[0] = out->slot[1] = 0;
        for (int i = 0; i < g_handle_n; ++i)
            if (g_handle_entity[i] == (uintptr_t)a[0]) { out->slot[0] = 0xaaaa; out->slot[1] = 0xbbbbu + (uint64_t)i; break; }
        return 0;
    }
    if (f == SPOONER_SPAWN_FN_OWNER_ID) { *(uint32_t*)(uintptr_t)a[0] = 0x1234; return 0; }
    if (f == SPOONER_SPAWN_FN_CREATE) {
        const unsigned char* req = (const unsigned char*)(uintptr_t)a[1];
        memcpy(&g_pending_model, req + 0x60, 8); /* spooner_spawn_build_request: +0x60 model, +0x40 position */
        g_pending_result = (SpoonerSpawnResult*)(uintptr_t)a[4];
        *g_pending_result = (SpoonerSpawnResult){0, 0xffffffffu, 0, {0, 0, 0, 0, 0, 0, 0}};
        if (g_creates < 600) {
            g_created_model[g_creates] = g_pending_model;
            memcpy(g_created_pos[g_creates], req + 0x40, 12);
            g_created_n = g_creates + 1;
        }
        ++g_creates;
        return 17;
    }
    return 0;
}
uint64_t sf_created_model(int k) { return k >= 0 && k < g_created_n ? g_created_model[k] : 0; }
float sf_created_pos(int k, int i) { return k >= 0 && k < g_created_n && i < 3 ? g_created_pos[k][i] : 0.0f; }
uint64_t fx_float(float v) { uint32_t b; memcpy(&b, &v, 4); return b; }
uint64_t fx_xy(float x, float y) { float f[2] = {x, y}; uint64_t v; memcpy(&v, f, 8); return v; }
FxVec3 fx_vec3(const uint64_t out[4]) { float f[4]; memcpy(f, out, 16); return (FxVec3){f[0], f[1], f[2]}; }
int fx_valid(FxEntity e) { return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* out) { *out = g_ped; return g_player; }
int fx_coords(FxEntity e, FxVec3* out) { if (!fx_valid(e) || !g_player) return 0; *out = g_player_pos; return 1; }
void fx_sound_ok(void) { ++g_ok; }
void fx_sound_fail(void) { ++g_fail; }
void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    if (g_call_n < (int)(sizeof g_calls / sizeof g_calls[0])) {
        g_calls[g_call_n].handler = handler;
        g_calls[g_call_n].slots = slots;
        for (int i = 0; i < slots && i < 12; ++i) g_calls[g_call_n].args[i] = args ? args[i] : 0;
        ++g_call_n;
    }
    if (!out) return;
    if (g_script_at < g_script_n && g_script[g_script_at].handler == handler) { memcpy(out, g_script[g_script_at++].out, 32); return; }
    if (handler == SPOONER_SPAWN_NAT_MODEL_VALID || handler == SPOONER_SPAWN_NAT_MODEL_LOADED) { out[0] = 1; return; }
    if (handler == SPOONER_SPAWN_NAT_REQUEST_MODEL || handler == SPOONER_SPAWN_NAT_RELEASE_MODEL) return;
    ++g_wrong; /* anything else was not scripted: the test fails on it */
    memset(out, 0, 32);
}
int spooner_effects_count(int kind)
{
    int n = 0;
    for (int i = 0; i < g_roster_n; ++i) if (kind == SPOONER_KIND_ANY || g_roster[i].kind == kind) ++n;
    return n;
}
int spooner_effects_entry(int index, FxEntity* out)
{
    if (index < 0 || index >= g_roster_n) return 0;
    *out = g_roster[index].e;
    return g_roster[index].kind;
}
static uintptr_t entity_of(FxEntity e)
{
    for (int i = 0; i < g_resolve_n; ++i)
        if (g_resolve[i].handle[0] == e.slot[0] && g_resolve[i].handle[1] == e.slot[1]) return g_resolve[i].entity;
    return 0;
}
int spooner_effects_adopt(FxEntity e, int kind)
{
    if (g_roster_n >= (int)(sizeof g_roster / sizeof g_roster[0])) return 0;
    g_roster[g_roster_n].e = e;
    g_roster[g_roster_n].kind = kind;
    ++g_roster_n;
    return 1;
}
int spooner_effects_adopt_manual(FxEntity e, int frozen) { (void)frozen; return spooner_effects_adopt(e, SPOONER_KIND_OBJECT); }
static void word(uintptr_t addr, uint64_t value)
{
    for (int i = 0; i < g_word_n; ++i) if (g_word[i].addr == addr) { g_word[i].value = value; return; }
    g_word[g_word_n].addr = addr; g_word[g_word_n].value = value; ++g_word_n;
}
static void resolve(uint64_t h0, uint64_t h1, uintptr_t entity)
{
    g_resolve[g_resolve_n].handle[0] = h0; g_resolve[g_resolve_n].handle[1] = h1; g_resolve[g_resolve_n].entity = entity; ++g_resolve_n;
}

/* keyboard: the test writes the answer before the tick polls */
static int g_state, g_osk_refuse, g_osk_opens; /* the keyboard state dword and the UTF-8 text the game reports */
static char g_text[160], g_osk_titles[8][40];
static int fake_open(const OlOskParam* param)
{
    if (g_osk_opens < 8) {
        unsigned n = 0;
        for (; param->title && param->title[n] && n + 1 < sizeof g_osk_titles[0]; ++n) g_osk_titles[g_osk_opens][n] = (char)param->title[n];
        g_osk_titles[g_osk_opens][n] = 0;
    }
    ++g_osk_opens;
    if (g_osk_refuse) return 1;
    g_state = 0;
    return 0;
}
static uint16_t g_text16[4] = {0, 0, 0, 0};
static uint8_t g_ready = 0;

void sf_reset(void)
{
    g_frame = g_page = g_rev = g_spoonerFreeze = 0;
    g_ok = g_fail = g_wrong = g_creates = g_player = 0;
    g_player = 1;
    g_ped = (FxEntity){{0x1111, 0x2222}};
    g_player_pos = (FxVec3){10.0f, 20.0f, 30.0f};
    g_word_n = g_resolve_n = g_script_n = g_script_at = g_call_n = g_roster_n = g_handle_n = 0;
    g_pending_result = 0; g_pending_model = 0; g_spawn_n = g_created_n = 0;
    g_state = 2; g_osk_refuse = g_osk_opens = 0; /* closed: a dialog left open by the previous test no longer counts */
    g_text[0] = 0; g_text16[0] = 0;
    g_osk_open_fn = fake_open; g_osk_state = &g_state; g_osk_text = g_text; g_osk_text16 = g_text16; g_osk_ready = &g_ready;
    spooner_files_reset();
    for (int i = 0; i < 400000; ++i) {
        MapState s = map_load_status()->state;
        if (s == MAP_IDLE || s == MAP_DONE || s == MAP_ERROR || s == MAP_CANCELLED) break;
        sf_frame();
    }
}
void sf_player(int yes) { g_player = yes; }
void sf_pos(float x, float y, float z) { g_player_pos = (FxVec3){x, y, z}; }
void sf_freeze(int on) { g_spoonerFreeze = on; }
/* a roster object: handle (h0, h1) resolves to entity, entity + 0x20 leads to info, info + 0x60 holds the model */
void sf_object(uint64_t h0, uint64_t h1, uintptr_t entity, uintptr_t info, uint64_t model)
{
    FxEntity e = {{h0, h1}};
    spooner_effects_adopt(e, SPOONER_KIND_OBJECT);
    resolve(h0, h1, entity);
    word(entity + 0x20, info);
    word(info + 0x60, model);
}
/* a roster object whose entity has no info pointer: FUN_001a884f finds no model */
void sf_object_broken(uint64_t h0, uint64_t h1, uintptr_t entity)
{
    FxEntity e = {{h0, h1}};
    spooner_effects_adopt(e, SPOONER_KIND_OBJECT);
    resolve(h0, h1, entity);
    word(entity + 0x20, 0);
}
void sf_animal(void) { spooner_effects_adopt((FxEntity){{0x7777, 0}}, SPOONER_KIND_ANIMAL); }
/* the car the player sits in: GET_VEHICLE_PED_IS_IN will answer this handle */
void sf_car(uint64_t h0, uint64_t h1, uintptr_t entity, uintptr_t info, uint64_t model)
{
    resolve(h0, h1, entity);
    word(entity + 0x20, info);
    word(info + 0x60, model);
}
/* scripted answers, in call order: a Vector3 result is (x, y) in slot 0 and z in the low half of slot 1 */
static void script(uintptr_t handler, const float* v)
{
    g_script[g_script_n].handler = handler;
    memcpy(g_script[g_script_n].out, v, 12);
    g_script[g_script_n].out[2] = g_script[g_script_n].out[3] = 0;
    ++g_script_n;
}
extern int32_t g_spoonerCross;
void sf_script_rot(float pitch, float roll, float yaw) { float f[3] = {pitch, roll, yaw}; script(0x6f60530u, f); }
void sf_script_pos(float x, float y, float z) { float f[3] = {x, y, z}; script(0x6f5d2e0u, f); }
void sf_script_car(uint64_t h0, uint64_t h1) { g_script[g_script_n].handler = 0x6eeeb50u; g_script[g_script_n].out[0] = h0; g_script[g_script_n].out[1] = h1; g_script[g_script_n].out[2] = g_script[g_script_n].out[3] = 0; ++g_script_n; }
void sf_osk_answer(int state, const char* text) { g_state = state; snprintf(g_text, sizeof g_text, "%s", text ? text : ""); }
void sf_osk_refuse(int yes) { g_osk_refuse = yes; }
void sf_page(int page) { g_page = page; }
void sf_cross(int v) { g_spoonerCross = v; }
void sf_frame(void)
{
    ++g_frame;
    if (g_pending_result) {
        /* the game finishes the create: object id k of the pool, its info block and its model */
        int k = g_spawn_n++;
        uint32_t id = 0x480021u + (uint32_t)k;
        uintptr_t entity = 0x40000u + 0x50u * (uintptr_t)(id & 0x1ffffu);
        g_pending_result->object_id = id;
        g_pending_result->built = 1;
        g_pending_result = 0;
        word(entity + 0x20, 0x900000u + (uintptr_t)k * 0x1000u);
        word(0x900000u + (uintptr_t)k * 0x1000u + 0x60, g_pending_model);
        g_handle_entity[g_handle_n] = entity;
        resolve(0xaaaa, 0xbbbbu + (uint64_t)g_handle_n, entity);
        ++g_handle_n;
    }
    ol_fs_tick();
    spooner_spawn_tick();
    map_loader_tick();
    spooner_files_tick();
}
void sf_run(int frames) { for (int i = 0; i < frames; ++i) sf_frame(); }
const char* sf_status(void) { return spooner_files_status(); }
int sf_osk_opens(void) { return g_osk_opens; }
const char* sf_title(int i) { return i >= 0 && i < g_osk_opens && i < 8 ? g_osk_titles[i] : ""; }
int sf_ok(void) { return g_ok; }
int sf_fail(void) { return g_fail; }
int sf_creates(void) { return g_creates; }
int sf_wrong(void) { return g_wrong; }
int sf_calls(void) { return g_call_n; }
int sf_roster(void) { return g_roster_n; }
/* the native call c: handler, slot count and slot i; the calls of the creator tick included */
unsigned long long sf_call_handler(int c) { return c >= 0 && c < g_call_n ? g_calls[c].handler : 0; }
int sf_call_slots(int c) { return c >= 0 && c < g_call_n ? g_calls[c].slots : 0; }
unsigned long long sf_call_arg(int c, int i) { return c >= 0 && c < g_call_n && i < 12 ? g_calls[c].args[i] : 0; }
int sf_map_state(void) { return (int)map_load_status()->state; }
