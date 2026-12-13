#ifndef WEAPON_EFFECTS_H
#define WEAPON_EFFECTS_H
/* Game side of the Leonida v0.6 Weapon Menu (pages 90-95, see weapon_menu.h). Ammo uses fx.h;
 * parachutes use the same inventory adapter as Consumables. */
#include <stdint.h>

/* 1 = performed (the v0.6 consumer ran), 0 = unsupported row or no player ped. A supported row that finds no
 * player stays pending in g_weapon.request and weapon_effects_tick() runs it once the ped exists, as v0.6
 * keeps its pending word until the player lookup succeeds. */
int weapon_effects_action(int32_t page, uint8_t action, int32_t arg);
/* Once per script tick: runs a pending supported request and applies the Infinite ammo / No reload toggles
 * (on the edge, off the edge, and refreshed every 30 ticks while on). */
void weapon_effects_tick(void);

/* v0.6 weapon list entry: .rodata 0xef550, 0x6f entries of 0x1c bytes. Only the fields a v0.6 reader proves
 * are named; the rest keep their offset as name.
 *   hash  +0x00  weapon hash: compared with the held-weapon hash (FUN_0016e328 .text 0x6e33a) and passed as
 *                slot 2 of the has-weapon native (.text 0x389dc -> FUN_00160ce9)
 *   ammo  +0x0c  ammo item hash: slot 2 of the inventory count setter in "Remove all weapons" (.text 0x390fc)
 *   group +0x18  list group 0..13 (the group names follow the table in .rodata)
 *   flags +0x19  tested with 0x13 (.text 0x18ded), 0x11/0x02/0x06 (.text 0x19245..0x195a9) */
typedef struct WeaponListEntry {
	uint32_t hash, w04, w08, ammo, w10;
	uint16_t w14, w16;
	uint8_t group, flags;
	uint16_t w1a;
} WeaponListEntry;
_Static_assert(sizeof(WeaponListEntry) == 0x1c, "v0.6 weapon list stride");
#define WEAPON_LIST_COUNT 0x6f
extern const WeaponListEntry kWeaponList[WEAPON_LIST_COUNT];

#endif
