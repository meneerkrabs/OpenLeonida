#ifndef OL_WEAPON_AIMBOT2_H
#define OL_WEAPON_AIMBOT2_H

#include <stdint.h>

/* Weapon > Aimbot (v0.6 page p221), game side: the L2 gate with the camera/aim write, the
 * silent-aim shot override with its knockdown mode, the aim-point choice, the three target
 * filters and the recoil/sway registration/undo map. One tick, transcribed line by line from
 * the v0.6 menu-ELF block .text 0xae50..0xb804 (plus the target search FUN_00167e07, the
 * knockdown tick FUN_00167b97, the aim point FUN_00168371 and the recoil registry
 * FUN_00168473/FUN_001685b5). See weapon_aimbot2.c for the call list and the blockages. */

/* Registry + field map only. This entry never runs the target or shot code. */
void weapon_handling_tick(void);

/* Once per script tick. frame: the script frame counter (v0.6 reads 0x11a348).
 * held_key: the pad key the shared per-frame scan holds down this tick (v0.6 reads it from
 * menu word 0x14ea98, written by the Movement pad scan at .text 0xae49; 0 = nothing held).
 * ui_flags: the v0.6 overlay word 0x128734 (0 = gameplay unobstructed).
 * ui_bits: the v0.6 overlay bit word 0x128974 (bit 0x100 arms the aim latch). */
void weapon_aimbot2_tick(uint32_t frame, int32_t held_key, int ui_flags, int ui_bits);

#ifdef WEAPON_AIMBOT2_TEST
/* Test access to the v0.6 persistent state (.data words 0x14eaa4..0x14ec10). */
void weapon_aimbot2_reset(void);
int weapon_aimbot2_registry_count(void);              /* v0.6 0x14eab4 */
int weapon_aimbot2_registry_entry(int i, uint32_t* hash, uint16_t* saved, uint16_t* flag);
int weapon_aimbot2_field_count(void);                 /* v0.6 0x14eab0 */
int weapon_aimbot2_field_writes(void);                /* recorded registry and field stores */
#endif

#endif
