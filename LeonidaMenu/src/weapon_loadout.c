/* Inventory save is a local snapshot, not an inventory write. Restore (58/775)
 * remains separate: no grants or destructive inventory reset on partial evidence. */
#include "weapon_loadout.h"
#include "inventory_more.h"
#include "weapon_menu.h"

_Static_assert(WI_N_WEAPONS == WIM_N, "bitset and weapon table must agree");
static volatile WiOwned loadout; /* retained under LTO before restore is integrated */
static uintptr_t carry_owner;
static uint32_t limits[2];

WiOwned weapon_loadout_saved(void) { return loadout; }

/* v0.6 .text 0x5cdff: resolve the two-slot handle before reading its model key. */
static uint64_t identity(FxEntity ped)
{
    uintptr_t obj = fx_entity_from_handle(ped.slot);
    if (obj < 0x10000 || obj >= 0x800000000000ull || (obj & 7)) return 0;
    uintptr_t arch = fx_read64(obj + 0x20);
    if (arch < 0x10000 || arch >= 0x800000000000ull || (arch & 7)) return 0;
    return fx_read64(arch + 0x60);
}

static int save(void)
{
    FxEntity ped, after;
    if (!fx_player(&ped)) return 0;
    uint64_t model = identity(ped);
    if (!model) return 0;
    /* .text 0x3eefe..0x3ef3b uses the first hash lane, stride 0x1c. */
    uint8_t has[WIM_N];
    for (unsigned i = 0; i < WIM_N; ++i) has[i] = wim_has_weapon(ped, kWiHash[i]);
    WiOwned candidate;
    if (!wi_owned_save(&candidate, has, model) || !fx_player(&after) ||
        after.slot[0] != ped.slot[0] || after.slot[1] != ped.slot[1] || identity(after) != model) return 0;
    loadout = candidate;
    return 1;
}

void weapon_loadout_tick(void)
{
    if (__atomic_load_n(&g_weapon.request, __ATOMIC_ACQUIRE) == WEAPON_REQ_SAVE_LOADOUT) {
        int32_t expect = WEAPON_REQ_SAVE_LOADOUT;
        if (__atomic_compare_exchange_n(&g_weapon.request, &expect, WEAPON_REQ_NONE, 0,
                                        __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
            if (save()) fx_sound_ok();
            else fx_sound_fail();
        }
    }
    int on = g_weapon.carryEveryGun != 0;
    if (!on && !carry_owner) return;
    uintptr_t info = wim_ped_info();
    if (!info) return; /* transient loss: retry without dereferencing a stale pointer */
    if (info != carry_owner) {
        carry_owner = 0;
        if (!on) return;
        /* wim_carry_apply skips slots already at 64; preserve those too. */
        limits[0] = fx_read32(info + 0x3c4);
        limits[1] = fx_read32(info + 0x3c8);
        carry_owner = info;
    }
    if (on) wim_carry_apply(info, limits);
    else {
        (void)wim_carry_restore(info, limits); /* only while both words are still ours */
        carry_owner = 0;
    }
}
