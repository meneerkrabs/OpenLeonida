#ifndef LEONIDA_INVENTORY_MORE_H
#define LEONIDA_INVENTORY_MORE_H
/* kWeaponInventory, the game-side helpers that weapon_inventory2.c names as missing (docs/v06-worklist.csv
 * lines 13..20). Transcribed from the v0.6 menu-ELF: FUN_0016e234 (.text 0x6e234), FUN_0016e25d (0x6e25d),
 * FUN_0016e328 (0x6e328), FUN_0016e34a (0x6e34a), FUN_0016e37a (0x6e37a), FUN_0016e3e6 (0x6e3e6),
 * FUN_00165f22 (0x65f22), FUN_00160ce9 (0x60ce9), FUN_00160d3b/d4f (0x60d3b/0x60d4f).
 * NOT WIRED. FUN_0016e52f (0x6e52f, put-back) and FUN_00160e3a (0x60e3a, proxy dispatch) are NOT ported:
 * see wim_missing(). Own file set; nothing here edits or links an existing module. */
#include <stdint.h>
#include "fx.h"

#define WIM_N 0x6fu
extern const uint32_t kWiHash[WIM_N];    /* .rodata 0xef550, stride 0x1c: weapon hash of table entry i */
extern const uint32_t kWiHasHash[WIM_N]; /* .rodata 0xf8c20, stride 4: second hash lane of FUN_00160d3b */

int wim_index_of_hash(uint32_t hash);              /* FUN_0016e328: -1 when absent */
uintptr_t wim_ped_info(void);                      /* FUN_00165f22: ped-info pointer or 0 */
int wim_has_weapon(FxEntity ped, uint32_t hash);   /* FUN_00160ce9: native, 5 slots {ped, hash, 0, 0}, bit 0 */
uint32_t wim_ammo_room(uint32_t hash, uint32_t want); /* FUN_0016e3e6: amount that still fits, 0 = none */
uint32_t wim_grant_amount(int idx);                /* FUN_0016e234: 5 for idx 0x37..0x3a, else wim_ammo_room(hash, 0xfa) */
int wim_give(int idx, uint32_t amount);            /* FUN_0016e25d: 1 = the game accepted the grant */
uint32_t wim_owner_id(uintptr_t ped_obj);          /* FUN_0016e34a: *(*(obj+0x38)+8) or 0 */
void wim_note(FxEntity ped, const uint64_t args[8]); /* FUN_0016e37a: native 4 slots {ped, &words, 0x3b8f078a} */
/* carry slots (0x38512): both ped-info words +0x3c4/+0x3c8 forced to 0x40, the old pair parked */
int wim_carry_forced(uintptr_t info);              /* 0x3858a: both words already 0x40 */
void wim_carry_apply(uintptr_t info, uint32_t saved[2]);   /* 0x385cf loop */
int wim_carry_restore(uintptr_t info, const uint32_t saved[2]); /* 0x38591..0x385aa */
/* proxy context (FUN_00160d4f): finds the script context with id 0x8171d92 / kind 1 and stages 5 words */
uintptr_t wim_proxy_find(void);
int wim_proxy_stage(uintptr_t ctx, int idx, uint32_t a, uint32_t b, uint32_t saved[5]);
void wim_proxy_restore(uintptr_t ctx, const uint32_t saved[5]);
const char *wim_missing(int row);                  /* what still blocks a row; "" when the helpers are all here */
#endif
