#include "weapon_loadout.h"
#include "weapon_menu.h"
#include "inventory_more.h"
#include <assert.h>
#include <string.h>

enum { PED = 0x10000, ARCH = 0x20000, INFO = 0x30000 };
static uint32_t slots[2] = {5, 64};
static unsigned calls, ok, fail, writes, drift, empty;
static uint64_t owner = 42, info = INFO;

void fx_sound_ok(void) { ++ok; }
void fx_sound_fail(void) { ++fail; }
int fx_player(FxEntity* e) { *e = (FxEntity){{1, 2}}; return 1; }
uintptr_t fx_entity_from_handle(const uint64_t* h) { assert(h[0] == 1 && h[1] == 2); return PED; }
uint64_t fx_read64(uintptr_t a)
{
    if (a == PED + 0x20) return ARCH;
    if (a == ARCH + 0x60) return owner;
    if (a == 0xe0dbcb0) return PED;
    assert(a == PED + 0x18);
    return info;
}
uint32_t fx_read32(uintptr_t a)
{
    if (a == PED + 0x9c) return 7;
    assert(a == info + 0x3c4 || a == info + 0x3c8);
    return slots[a == info + 0x3c8];
}
void fx_write32(uintptr_t a, uint32_t v)
{
    assert(a == info + 0x3c4 || a == info + 0x3c8);
    slots[a == info + 0x3c8] = v;
    ++writes;
}
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n)
{
    assert(f == 0x1edff60 && n == 1 && a[0] == 7);
    return PED;
}
void fx_native(uintptr_t f, const uint64_t* a, int n, uint64_t out[4])
{
    assert(f == 0x71791b0 && n == 5 && a[0] == 1 && a[1] == 2 && !a[3] && !a[4]);
    unsigned i = calls++ % WIM_N;
    assert(a[2] == kWiHash[i]);
    if (drift && i == 55) ++owner;
    out[0] = 2 | ((empty == 2 && i == 1) || (!empty && (i == 0 || i == 32 || i == 110)));
}
int main(void)
{
    MenuItem save = {0}, carry = {0};
    for (int i = 0; i < weapon_menu_count(91); ++i) {
        MenuItem item;
        assert(weapon_menu_item(91, i, &item, 0));
        if (!strcmp(item.label, "Save loadout")) save = item;
        if (!strcmp(item.label, "Carry every gun")) carry = item;
    }
    assert(save.action == 58 && save.arg == 774 && carry.value == &g_weapon.carryEveryGun);
    weapon_menu_action(save.action, save.arg);
    weapon_loadout_tick();
    WiOwned saved = weapon_loadout_saved();
    assert(!g_weapon.request && calls == WIM_N && ok == 1 && !fail && !writes);
    assert(saved.identity == 42 && wi_owned_count(&saved) == 3 && wi_owned_test(&saved, 0));
    assert(wi_owned_test(&saved, 32) && wi_owned_test(&saved, 110));
    for (empty = 1; empty <= 2; ++empty) {
        drift = empty == 2;
        weapon_menu_action(58, 774);
        weapon_loadout_tick();
        WiOwned after = weapon_loadout_saved();
        assert(!memcmp(&saved, &after, sizeof saved) && fail == empty && !g_weapon.request);
    }
    weapon_menu_action(58, 775); /* must not simulate restore or steal an unrelated action */
    weapon_loadout_tick();
    assert(g_weapon.request == WEAPON_REQ_RESTORE_LOADOUT && ok == 1 && !writes);
    *carry.value = 1;
    weapon_loadout_tick();
    assert(slots[0] == 64 && slots[1] == 64 && writes == 1);
    weapon_loadout_tick();
    assert(writes == 1);
    *carry.value = 0;
    weapon_loadout_tick();
    assert(slots[0] == 5 && slots[1] == 64);
    *carry.value = 1;
    weapon_loadout_tick();
    slots[1] = 8; /* another owner changed a limit */
    unsigned before = writes;
    *carry.value = 0;
    weapon_loadout_tick();
    assert(writes == before && slots[1] == 8);
    *carry.value = 1;
    weapon_loadout_tick();
    before = writes;
    info += 0x1000;
    *carry.value = 0;
    weapon_loadout_tick();
    assert(writes == before);
    return 0;
}
