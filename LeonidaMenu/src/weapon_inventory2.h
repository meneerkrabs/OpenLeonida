#ifndef LEONIDA_WEAPON_INVENTORY2_H
#define LEONIDA_WEAPON_INVENTORY2_H
/* Weapon > Inventory (v0.6 kWeaponInventory, 8 rows of docs/v06-worklist.csv lines 13..20).
 * Faithful transcription of the v0.6 menu-ELF (.text 0x18940..0x19000, 0x20c4d,
 * 0x38512; consumers FUN_0013831f, FUN_0013e60e, FUN_00160d4f). Pure data + state
 * transactions, no game calls: rows whose game-side building block is missing stay
 * inert and name their blocker (wi_blocker()). See weapon_inventory2.c. */
#include <stdint.h>

#define WI_N_WEAPONS 0x6fu /* weapon table entries (0x1ef550, stride 0x1c) */

/* menu action ids that stage a request in the menu word 0x1582dc */
enum { WI_ACT_QUEUE_PROBE = 2, WI_ACT_GRANT = 3, WI_ACT_REMOVE_ALL = 4,
       WI_ACT_MOVE = 5, WI_ACT_RESTORE = 7 };

typedef struct WiHud { /* .text 0x20c4d: v0.6 words 0x184a08.. */
	uint32_t *widget;       /* 0x184a08 owned widget (0 = none) */
	uint32_t id;            /* 0x184a10 */
	uint32_t value;         /* 0x184a14 */
	uint32_t saved254, saved258; /* 0x184a18 / 0x184a1c */
} WiHud;
/* claim: remember widget fields +0x254/+0x258 and overwrite both with value.
 * Returns 1 if claimed. */
int wi_hud_claim(WiHud *h, uint32_t *widget, uint32_t id, uint32_t value);
/* restore: only if lookup(id) still is the owned widget and +0x254 == value. Always
 * drops ownership. Returns 1 if the saved fields were written back. */
int wi_hud_restore(WiHud *h, uint32_t *current_widget);

/* owned bitset: 0x10 bytes at 0x2825d0 (111 bits), identity word 0x2825e8 */
typedef struct WiOwned { uint32_t bits[4]; uint64_t identity; } WiOwned;
void wi_owned_set(WiOwned *o, unsigned idx);
int wi_owned_test(const WiOwned *o, unsigned idx);
unsigned wi_owned_count(const WiOwned *o);
/* save (cat 3 / sub 6): has[i] != 0 for owned weapons; empty save leaves *o untouched
 * (returns 0), otherwise returns the count. */
unsigned wi_owned_save(WiOwned *o, const uint8_t has[WI_N_WEAPONS], uint64_t identity);
/* restore gate (sub 7): bits non-empty and identity equal; else 0. */
int wi_owned_can_restore(const WiOwned *o, uint64_t identity);

/* carry slots: ped-info +0x3c4 / +0x3c8, forced to 0x40 each, prior pair kept */
typedef struct WiCarry { uint32_t *info; uint32_t saved[2]; } WiCarry;
int wi_carry_apply(WiCarry *c, uint32_t *info);   /* info points at +0x3c4 pair base-0x3c4 */
int wi_carry_restore(WiCarry *c, uint32_t *info);

/* remove-all (action 4) double-press: 1 when armed within 0x5a ticks of the first */
int wi_remove_all_confirm(uint32_t now, uint32_t *first_press, int *pending);
int wi_removable(unsigned idx); /* 0 for the skipped table ranges */

/* argument lanes. equip scan: 3 slots; give/equip: 8 slots (ped0,ped1,hash,1,0,0,1,0) */
void wi_equip_scan_args(uint64_t out[3], const uint64_t ped[2]);
void wi_give_args(uint64_t out[8], const uint64_t ped[2], uint32_t hash);

/* inert rows: returns the named blocker, or 0 when the row is built */
const char *wi_blocker(int row);
#endif
