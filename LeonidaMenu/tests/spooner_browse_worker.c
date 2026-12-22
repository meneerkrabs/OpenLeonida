#include "spooner_browser.h"
#include "objectbrowser.h"
#include "spooner_effects.h"
#include "spooner_menu.h"
#include "spooner_spawn.h"
#include "spooner_trailer.h"
#include "offsets.h"
#include <assert.h>
#include <string.h>

#define TYPE 0x6f5ba70u
#define VEHICLE 0x6eeeb50u
#define HAS_TRAILER 0x71b2200u
#define DETACH 0x71aaca0u
#define FORWARD 0x6f67370u
#define ATTACH 0x71a4530u
#define IS_ATTACHED 0x719d6f0u
#define SEAT 0x6eecd00u
static struct { uintptr_t h; int n; uint64_t args[5]; } calls[64];
static int n, attached, removed, fail, ok, busy, passenger;
static uint64_t live, spawned;
int32_t g_spoonerFreeze;

void fx_native(uintptr_t h, const uint64_t* a, int slots, uint64_t out[4])
{
    assert(n < 64 && slots <= 5);
    calls[n].h = h; calls[n].n = slots;
    for (int i = 0; i < slots; ++i) calls[n].args[i] = a[i];
    ++n;
    if (out) for (int i = 0; i < 4; ++i) out[i] = 0;
    switch (h) {
    case TYPE: out[0] = a[0] == 3 ? 2 : (a[0] == live ? 3 : 0); break;
    case VEHICLE: out[0] = 3; out[1] = 4; break;
    case HAS_TRAILER: out[0] = attached; break;
    case SEAT: out[0] = passenger ? 0 : UINT32_MAX; break;
    case IS_ATTACHED: out[0] = a[0] == 5; break;
    case ATTACH: attached = 1; break;
    case DETACH: attached = 0; break;
    case SPOONER_SPAWN_NAT_MODEL_VALID: out[0] = a[0] == UINT64_C(0x4772bd8da1212647); break;
    case FORWARD: break;
    default: assert(0);
    }
}
int fx_player(FxEntity* e) { *e = (FxEntity){{1, 2}}; return 1; }
int fx_valid(FxEntity e) { return e.slot[0] || e.slot[1]; }
int fx_coords(FxEntity e, FxVec3* p) { *p = (FxVec3){10 + (float)e.slot[0], 20, 30}; return 1; }
FxVec3 fx_vec3(const uint64_t a[4]) { (void)a; return (FxVec3){0.6f, 0.8f, 0}; }
int fx_nearby_vehicles(float radius, FxEntity* out, int max)
{
    const FxEntity candidates[] = {{{3, 4}}, {{7, 77}}, {{5, 55}}, {{4, 44}}, {{6, 66}}};
    assert(radius == 60.0f && max >= 5);
    memcpy(out, candidates, sizeof candidates);
    return 5;
}
uint64_t fx_call(uintptr_t h, const uint64_t* a, int count)
{
    assert(count == 1);
    if (h == GAME_ENTITY_FROM_HANDLE) {
        const FxEntity* e = (const FxEntity*)(uintptr_t)a[0];
        if (e->slot[0] <= 7) return e->slot[0] * 0x1000;
        assert(e->slot[0] == live && e->slot[1] == 77);
        return 0x10000;
    }
    if (h == GAME_VEHICLE_LAYOUT) return a[0] * 0x10000;
    assert(h == 0x20748c0 && a[0] == 0x10000);
    ++removed; live = 0;
    return 0;
}
uint32_t fx_read32(uintptr_t a)
{
    if (a == 0x10030) return 4;
    if ((a & 0xfff) == 0x30) return 2;
    if ((a & 0xfff) == 0x9c) return (uint32_t)(a >> 12);
    assert(a == 0x9083c);
    return 2u << 8;
}
uint64_t fx_read64(uintptr_t a)
{
    if (a == 0xe0dbcb0) return 0;
    assert((a & 0xffff) == 0x670 || (a & 0xffff) == 0x668);
    return a == 0x30670 || a == 0x40670 ? 0x90000 : 0;
}
void fx_sound_ok(void) { ++ok; }
void fx_sound_fail(void) { ++fail; }
int spooner_spawn_request(uint64_t model) { if (busy) return 0; spawned = model; return 1; }
int spooner_spawn_request_loose_at(uint64_t model, const float pos[3])
{
    assert(pos[0] == 12.5f && pos[1] == 22.0f && pos[2] == 30.0f);
    return spooner_spawn_request(model);
}
static void call(int i, uintptr_t h, int slots, uint64_t a, uint64_t b)
{
    assert(i < n && calls[i].h == h && calls[i].n == slots);
    assert(calls[i].args[0] == a && calls[i].args[1] == b);
}

static const char* answer;
static int kb_result, kb_opens;
static int kb_open(const char* title, const char* initial)
{
    assert(!strcmp(title, "Object model name") && !initial);
    ++kb_opens;
    return 1;
}
static int kb_poll(char* out, unsigned cap)
{
    if (kb_result == 1) {
        assert(strlen(answer) < cap);
        strcpy(out, answer);
    }
    return kb_result;
}
static void test_type_object(void)
{
    const uint8_t action = SPOONER_MENU_ACTION_TYPE_NAME;
    const int page = SPOONER_MENU_PAGE_SPAWN;
    assert(!spooner_browser_action(page, action, 33));
    assert(spooner_browser_action(page, action, 32));
    assert(!spooner_browser_action(page, action, 32));
    assert(!kb_opens);
    spooner_browser_keyboard_tick(1, kb_open, kb_poll);
    assert(kb_opens == 1 && spooner_browser_keyboard_busy());
    assert(!spooner_browser_action(page, action, 32));
    answer = "  CLIPBOARD_STASH_HOUSE_01A  ";
    kb_result = 1;
    n = 0;
    spooner_browser_keyboard_tick(1, kb_open, kb_poll);
    assert(n == 2 && calls[1].h == SPOONER_SPAWN_NAT_MODEL_VALID && calls[1].n == 1);
    assert(calls[1].args[0] == UINT64_C(0x4772bd8da1212647)); /* menu_objectdb.c:10245 */
    assert(spawned == UINT64_C(0x4772bd8da1212647) && !spooner_browser_keyboard_busy());
    assert(spooner_browser_action(page, action, 32));
    spooner_browser_keyboard_tick(1, kb_open, kb_poll);
    answer = "0X54fb846b4b7d7821";
    n = 0;
    spooner_browser_keyboard_tick(1, kb_open, kb_poll);
    assert(!n && spawned == UINT64_C(0x54fb846b4b7d7821));
    assert(spooner_browser_action(page, action, 32));
    spooner_browser_keyboard_tick(1, kb_open, kb_poll);
    kb_result = -1;
    spooner_browser_keyboard_tick(1, kb_open, kb_poll);
    assert(!n && !fail && !spooner_browser_keyboard_busy());
    assert(spooner_browser_action(page, action, 32));
    spooner_browser_keyboard_tick(1, kb_open, kb_poll);
    kb_result = 1;
    answer = "0xG1";
    spooner_browser_keyboard_tick(1, kb_open, kb_poll);
    assert(!n && fail == 1 && spawned == UINT64_C(0x54fb846b4b7d7821));
    fail = 0;
    spawned = 0;
}

static void ped_catalog(void)
{
    char scratch[191];
    MenuItem item;
    int count = 0;
    assert(spooner_browser_page(178) && spooner_browser_page(179));
    assert(!spooner_browser_enter(179, -1) && !spooner_browser_enter(179, 17));
    assert(spooner_browser_count(178) == 17);
    for (int i = 0; i < 17; ++i) {
        assert(spooner_browser_item(178, i, &item, scratch));
        assert(item.type == 1 && item.page == 179 && item.arg == i && item.label[0]);
        assert(spooner_browser_enter(179, i));
        assert(!strcmp(spooner_browser_title(179), item.label));
        int n = spooner_browser_count(179);
        assert(n > 0 && !spooner_browser_item(179, n, &item, scratch));
        for (int j = 0; j < n; ++j) {
            assert(spooner_browser_item(179, j, &item, scratch));
            assert(item.type == MENU_ITEM_BROWSE && !item.action && item.label[0]);
            assert(!spooner_browser_action(179, SPOONER_MENU_ACTION_TYPE_NAME, j));
            ++count;
        }
    }
    assert(count == 1664);
}

int main(void)
{
    ped_catalog();
    test_type_object();
    MenuItem item = {.type = 1, .page = OL_SPOONER_CATEGORIES, .label = "All objects"};
    char label[191];
    spooner_browser_route(SPOONER_MENU_PAGE_SPAWN, &item);
    assert(item.type == 1 && item.arg == 0 && !item.action);
#ifdef SPOONER_CATALOG_INCLUDE
    assert(item.page == OL_SPOONER_CATEGORIES);
    assert(spooner_browser_enter(item.page, item.arg));
#else
    assert(item.page == OBJECTBROWSER_CATEGORIES);
#endif
    assert(spooner_browser_item(OL_SPOONER_CATEGORIES, 0, &item, label));
#ifdef SPOONER_CATALOG_INCLUDE
    assert(item.type == 1 && item.page == OL_SPOONER_CATALOG && !strcmp(item.label, "Fixture"));
    assert(!spooner_browser_enter(item.page, -1) && spooner_browser_enter(item.page, item.arg));
    assert(spooner_browser_item(OL_SPOONER_CATALOG, 0, &item, label));
    assert(!strcmp(item.label, "Fixture prop"));
    assert(spooner_browser_action(OL_SPOONER_CATALOG, item.action, item.arg));
    spooner_browser_tick();
    assert(spawned == 0xfedcba9876543210ULL);
    spawned = 0;
#else
    assert(item.type == MENU_ITEM_BROWSE && !strcmp(item.label, "spawn.bin not installed"));
    assert(!spooner_browser_action(OL_SPOONER_CATEGORIES, item.action, item.arg));
#endif
    assert(spooner_browser_count(OL_SPOONER_FAVOURITES) == 49);
    assert(!spooner_browser_item(OL_SPOONER_FAVOURITES, 49, &item, label));
    assert(spooner_browser_item(OL_SPOONER_FAVOURITES, 0, &item, label) && !strcmp(item.label, "Bike ramp"));
    assert(spooner_browser_action(OL_SPOONER_FAVOURITES, item.action, item.arg) && !spawned);
    assert(!spooner_browser_action(OL_SPOONER_FAVOURITES, item.action, item.arg));
    spooner_browser_tick();
    assert(spawned == 0x54fb846b4b7d7821ULL && n == 0);

    live = 10;
    assert(spooner_effects_adopt((FxEntity){{live, 77}}, SPOONER_KIND_OBJECT));
    assert(spooner_browser_enter(OL_SPOONER_DATABASE, 0));
    assert(spooner_browser_item(OL_SPOONER_DATABASE, 0, &item, label));
    assert(!strcmp(label, "Delete object #1"));
    int stale = item.arg;
    assert(spooner_browser_action(OL_SPOONER_DATABASE, item.action, item.arg) && !removed);
    n = 0;
    spooner_effects_tick();
    assert(removed == 1 && n == 2 && ok == 1);
    call(0, TYPE, 2, 10, 77); call(1, TYPE, 2, 10, 77);
    live = 11;
    assert(spooner_effects_adopt((FxEntity){{live, 77}}, SPOONER_KIND_OBJECT));
    assert(spooner_browser_action(OL_SPOONER_DATABASE, item.action, stale));
    spooner_effects_tick();
    assert(removed == 1 && live == 11 && fail == 1);
    assert(spooner_browser_enter(OL_SPOONER_DATABASE, 0));
    assert(spooner_browser_item(OL_SPOONER_DATABASE, 0, &item, label) && item.arg != stale);
    assert(!spooner_browser_action(OL_SPOONER_DATABASE, item.action, stale));

    n = 0; attached = 1;
    assert(spooner_trailer_action(SPOONER_MENU_PAGE_TOWING, SPOONER_MENU_ACTION_DETACH_TRAILER, 5));
    assert(n == 0 && attached);
    spooner_trailer_tick();
    assert(n == 5 && !attached && ok == 2);
    call(0, VEHICLE, 3, 1, 2); assert(calls[0].args[2] == 0);
    call(1, TYPE, 2, 3, 4); call(2, HAS_TRAILER, 2, 3, 4);
    call(3, DETACH, 2, 3, 4); call(4, HAS_TRAILER, 2, 3, 4);
    n = 0;
    assert(spooner_trailer_action(SPOONER_MENU_PAGE_TOWING, SPOONER_MENU_ACTION_DETACH_TRAILER, 5));
    spooner_trailer_tick();
    assert(n == 3 && fail == 2);
    n = 0;
    assert(!spooner_trailer_action(SPOONER_MENU_PAGE_SPAWN, SPOONER_MENU_ACTION_ATTACH_TRAILER, 4));
    assert(spooner_trailer_action(SPOONER_MENU_PAGE_TOWING, SPOONER_MENU_ACTION_ATTACH_TRAILER, 4));
    assert(!n && !attached);
    spooner_trailer_tick();
    assert(n == 7 && attached && ok == 2);
    call(3, IS_ATTACHED, 2, 7, 77);
    call(4, IS_ATTACHED, 2, 5, 55);
    call(5, IS_ATTACHED, 2, 6, 66);
    call(6, ATTACH, 5, 3, 4);
    assert(calls[6].args[2] == 6 && calls[6].args[3] == 66 && calls[6].args[4] == 0);
    for (int i = 0; i < 14; ++i) spooner_trailer_tick();
    assert(n == 7 && ok == 2);
    spooner_trailer_tick();
    call(7, HAS_TRAILER, 2, 3, 4);
    assert(ok == 3);
    passenger = 1; attached = 0; n = 0;
    assert(spooner_trailer_action(SPOONER_MENU_PAGE_TOWING, SPOONER_MENU_ACTION_ATTACH_TRAILER, 4));
    spooner_trailer_tick();
    assert(n == 3 && !attached && fail == 3);
    assert(SPOONER_TOW_TEST_MARKER == 22);
    assert(!spooner_trailer_action(SPOONER_MENU_PAGE_TOWING, SPOONER_MENU_ACTION_TOW_PART, SPOONER_TOW_TEST_MARKER));
    static const uint64_t expected[6] = {
        0xc1d577a256c0db87ULL, 0xb6410b08dd393fe1ULL, 0x874ee829afa7ec25ULL,
        0xb28d094657de7e73ULL, 0x0d814d61636381d2ULL, 0xcbd60d5438751751ULL,
    };
    for (int i = 0; i < 6; ++i) {
        n = 0;
        assert(spooner_trailer_action(SPOONER_MENU_PAGE_TOWING, SPOONER_MENU_ACTION_TOW_PART, 16 + i));
        assert(!n);
        spooner_trailer_tick();
        assert(n == 1 && spawned == expected[i]);
        call(0, FORWARD, 2, 1, 2);
    }
    return 0;
}
