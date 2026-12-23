/* Local snapshots, additive grants and carry limits. Never remove inventory. */
#include "weapon_loadout.h"
#include "inventory_more.h"
#include "weapon_menu.h"
#include "weapon_effects.h"

#define WL_HELD 0x717d7e0u /* v0.6 0x5c1c2, 5 slots */
#define WL_EQUIP 0x717ebc0u /* v0.6 0x18ed6, 8 slots */

_Static_assert(WI_N_WEAPONS == WIM_N, "bitset and weapon table must agree");
static WiOwned loadout;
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

/* .text 0x18a3b..0x18a60 and 0x18dac..0x18ee4. This is the
 * info+0x3b8 list, NOT the unrelated 0x120-byte array at 0x18d5c.
 * Do not change the separate allow-drop flag to select an owned gun. */
static int next_carried(void)
{
    FxEntity ped, after;
    if (!fx_player(&ped)) return 0;
    uintptr_t info = wim_ped_info();
    if (!info) return 0;
    uint32_t count = fx_read32(info + 0x3b4), owner = fx_read32(info + 8);
    uintptr_t list = fx_read64(info + 0x3b8);
    if (!owner || !count || count > WIM_N || list < 0x10000 || list >= 0x800000000000ull || (list & 7)) return 0;
    uint32_t held = 0, first = 0, next = 0;
    uint64_t args[8] = {ped.slot[0], ped.slot[1], (uintptr_t)&held};
    fx_native(WL_HELD, args, 5, 0);
    int seen = 0;
    for (unsigned i = 0; i < count; ++i) {
        uintptr_t obj = fx_read64(list + 8*i);
        if (obj < 0x10000 || obj >= 0x800000000000ull || (obj & 7) || fx_read32(obj + 0x58) != owner) continue;
        uint32_t hash = wim_owner_id(obj);
        int idx = wim_index_of_hash(hash);
        if (idx < 0 || (kWeaponList[idx].flags & 0x13)) continue;
        if (hash == held) { seen = 1; continue; }
        if (!first) first = hash;
        if (seen) { next = hash; break; }
    }
    if (!next) next = first;
    if (!next || !wim_has_weapon(ped, next) || !fx_player(&after) || after.slot[0] != ped.slot[0] ||
        after.slot[1] != ped.slot[1] || wim_ped_info() != info || fx_read32(info + 8) != owner) return 0;
    wi_give_args(args, ped.slot, next);
    fx_native(WL_EQUIP, args, 8, 0);
    return 1;
}

/* 0x3896f..0x38c10: at most eight entries per pass, at most one
 * transaction, four ticks between passes. 0x40..0x67 except 0x49
 * are not ordinary grants. 0x68..0x6e are excluded entirely.
 * Only Restore uses this bounded path, not the script proxy: add only
 * missing saved weapons, never drop extras. The v0.6 Give all weapons
 * row (41/3) that shared it is retired with its menu row; the tick
 * below refuses a stale request for it. A receipt without ownership
 * is not a success, and a delayed receipt is never retried as a grant. */
static struct {
    FxEntity ped;
    uint64_t model;
    uintptr_t info;
    unsigned next, wait, pending, polls;
} queue;

static int owner_matches(void)
{
    FxEntity now;
    return fx_player(&now) && now.slot[0] == queue.ped.slot[0] && now.slot[1] == queue.ped.slot[1] &&
           identity(now) == queue.model && wim_ped_info() == queue.info;
}

static int start_grants(void)
{
    if (!fx_player(&queue.ped)) return 0;
    uint64_t model = identity(queue.ped);
    if (!model || !wi_owned_can_restore(&loadout, model)) return 0;
    queue.info = wim_ped_info();
    if (!queue.info) return 0;
    queue.model = model;
    queue.next = queue.pending = queue.wait = 0;
    return 1;
}

/* -1 aborted, 0 still running, 1 complete. */
static int grant_step(void)
{
    if (!owner_matches()) return -1;
    if (queue.wait) { --queue.wait; return 0; }
    queue.wait = 3;
    if (queue.pending) {
        if (!wim_has_weapon(queue.ped, kWiHash[queue.pending - 1])) return --queue.polls ? 0 : -1;
        queue.pending = 0;
    }
    for (unsigned budget = 8; budget && queue.next < WIM_N; --budget) {
        unsigned i = queue.next++;
        if (!wi_owned_test(&loadout, i) || wim_has_weapon(queue.ped, kWiHash[i])) continue;
        if (i >= 0x40 && i != 0x49) return -1; /* saved, missing and not an ordinary grant */
        unsigned amount = wim_grant_amount(i);
        if (!amount || !owner_matches() || !wim_give(i, amount)) return -1;
        queue.pending = i + 1;
        queue.polls = 15;
        return 0;
    }
    return queue.next == WIM_N;
}

void weapon_loadout_tick(void)
{
    int32_t req = __atomic_load_n(&g_weapon.request, __ATOMIC_ACQUIRE);
    /* Retired with its row: a stale 41/3 request is drained with a refusal and never granted. */
    int retired = req == WEAPON_REQ_GIVE_ALL;
    if ((retired || req == WEAPON_REQ_SAVE_LOADOUT || req == WEAPON_REQ_RESTORE_LOADOUT ||
         req == WEAPON_REQ_NEXT_CARRIED) &&
        __atomic_compare_exchange_n(&g_weapon.request, &req, WEAPON_REQ_NONE, 0,
                                    __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
        if (retired || queue.model) fx_sound_fail();
        else if (req == WEAPON_REQ_SAVE_LOADOUT || req == WEAPON_REQ_NEXT_CARRIED) {
            if (req == WEAPON_REQ_SAVE_LOADOUT ? save() : next_carried()) fx_sound_ok();
            else fx_sound_fail();
        } else if (!start_grants()) fx_sound_fail();
    }
    if (queue.model) {
        int result = grant_step();
        if (result) {
            queue.model = 0;
            if (result > 0) fx_sound_ok();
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
