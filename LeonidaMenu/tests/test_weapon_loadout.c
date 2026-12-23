#include "weapon_loadout.h"
#include "weapon_menu.h"
#include "inventory_more.h"
#include <assert.h>
#include <string.h>

enum { PED = 0x10000, ARCH = 0x20000, INFO = 0x30000 };
static uint32_t slots[2] = {5, 64};
static unsigned calls, ok, fail, writes, drift, empty;
static unsigned scan, grants, refuse, missed, checks, equipped, pool_size = 4;
static uint8_t owned[WIM_N];
static uint64_t owner = 42, info = INFO;

void fx_sound_ok(void) { ++ok; }
void fx_sound_fail(void) { ++fail; }
int fx_player(FxEntity* e) { *e = (FxEntity){{1, 2}}; return 1; }
uintptr_t fx_entity_from_handle(const uint64_t* h) { assert(h[0] == 1 && h[1] == 2); return PED; }
uint64_t fx_read64(uintptr_t a)
{
    if (a == info + 0x3b8) return 0x40000;
    if (a >= 0x40000 && a < 0x40020) return 0x50000 + ((a-0x40000)/8)*0x100;
    if (a >= 0x50000 && a < 0x50400 && (a & 255) == 0x38) return a + 0x10000 - 0x38;
    if (a == PED + 0x20) return ARCH;
    if (a == ARCH + 0x60) return owner;
    if (a == 0xe0dbcb0) return PED;
    assert(a == PED + 0x18);
    return info;
}
uint32_t fx_read32(uintptr_t a)
{
    if (a == PED + 0x9c) return 7;
    if (a == info + 0x3b4) return pool_size;
    if (a == info + 8) return 123;
    if (a >= 0x50000 && a < 0x50400 && (a & 255) == 0x58) return a == 0x50158 ? 124 : 123;
    if (a == 0x60008) return kWiHash[0];
    if (a == 0x60208) return 0x12345678; /* not on list */
    if (a == 0x60308) return kWiHash[32];
    if (a == 0xdb96260) return 999;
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
    if (f == 0x3d14bf0) {
        assert(n == 4 && a[1] == info + 0x190);
        uint32_t *req = (void *)(uintptr_t)a[2];
        int idx = wim_index_of_hash(req[0x64/4]);
        assert((idx == 55 || idx == 56) && !owned[idx] && req[0x74/4] == 5);
        *(uint32_t *)(uintptr_t)a[0] = refuse ? 999 : 65;
        if (!refuse && !missed) owned[idx] = 1;
        ++grants;
        return 0;
    }
    assert(f == 0x1edff60 && n == 1 && a[0] == 7);
    return PED;
}
void fx_native(uintptr_t f, const uint64_t* a, int n, uint64_t out[4])
{
    if (f == 0x717d7e0) {
        assert(n == 5 && a[0] == 1 && a[1] == 2 && !a[3] && !a[4]);
        *(uint32_t *)(uintptr_t)a[2] = kWiHash[equipped ? 32 : 0];
        return;
    }
    if (f == 0x717ebc0) {
        assert(n == 8 && a[0] == 1 && a[1] == 2 && a[2] == kWiHash[equipped ? 0 : 32]);
        assert(a[3] == 1 && !a[4] && !a[5] && a[6] == 1 && !a[7]);
        ++equipped;
        return;
    }
    assert(f == 0x71791b0 && n == 5 && a[0] == 1 && a[1] == 2 && !a[3] && !a[4]);
    if (scan) {
        int idx = wim_index_of_hash(a[2]);
        assert(idx >= 0 && (scan != 1 || idx < 104));
        out[0] = 2 | owned[idx];
        ++checks;
        return;
    }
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
    /* Retired 41/3 (Give all weapons): the menu records nothing, and a stale request value is
     * drained with a refusal. Neither path may reach a single grant. */
    scan = 1;
    memset(owned, 0, sizeof owned);
    weapon_menu_action(41, 3);
    assert(!g_weapon.request);
    for (int j=0; j<180; ++j) weapon_loadout_tick();
    assert(!grants && !checks && ok == 1 && fail == 2);
    g_weapon.request = WEAPON_REQ_GIVE_ALL;
    for (int j=0; j<180; ++j) weapon_loadout_tick();
    assert(!g_weapon.request && !grants && !checks && ok == 1 && fail == 3);
    /* Restore stops on identity drift, even mid-queue. */
    scan = 2;
    memset(owned, 0, sizeof owned);
    owned[55] = owned[32] = 1;
    weapon_menu_action(58, 774);
    weapon_loadout_tick();
    assert(ok == 2);
    scan = 1;
    owned[55] = 0;
    weapon_menu_action(58, 775);
    weapon_loadout_tick();
    ++owner;
    for (int i=0; i<180; ++i) weapon_loadout_tick();
    assert(!owned[55] && !grants && fail == 4);
    --owner;
    scan = 2;
    memset(owned, 0, sizeof owned);
    owned[55] = owned[32] = 1;
    weapon_menu_action(58, 774);
    weapon_loadout_tick();
    assert(ok == 3);
    owned[55] = 0;
    ++owner;
    weapon_menu_action(58, 775);
    weapon_loadout_tick();
    assert(!g_weapon.request && fail == 5 && !grants);
    --owner;
    for (int j=0; j<3; ++j) {
        refuse = j == 0; missed = j == 1;
        weapon_menu_action(58, 775);
        for (int i=0; i<180; ++i) weapon_loadout_tick();
        assert(!g_weapon.request && grants == (unsigned)(1+j) && owned[55] == (j == 2));
    }
    assert(ok == 4 && fail == 7 && !writes);
    owned[0] = 1;
    for (unsigned j = 0; j < 3; ++j) {
        if (j == 2) pool_size = 0xffffffffu;
        weapon_menu_action(41, 6);
        weapon_loadout_tick();
        assert(!g_weapon.request && equipped == (j == 2 ? 2 : j+1));
    }
    assert(ok == 6 && fail == 8);
    weapon_menu_action(41, 5);
    weapon_loadout_tick();
    assert(g_weapon.request == WEAPON_REQ_PUT_BACK);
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
