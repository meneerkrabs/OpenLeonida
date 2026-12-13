#ifndef WEAPON_GIVE_H
#define WEAPON_GIVE_H
/* Give weapon: the OSK text of the "Type weapon name" row (action 53, arg 2) resolved into a weapon
 * hash through the v0.6 weapon list (kWeaponList) and given to the player through the v0.6 give pair.
 * The row posts WEAPON_REQ_TYPE_NAME (weapon_menu_action); weapon_give_tick() runs from
 * weapon_effects_tick() in script context and uses the keyboard through osk.h, one dialog at a time. */
#include <stdint.h>

/* FUN_001669bf (lower-case joaat, *0x401) plus the finalizer the v0.6 per-frame code applies
 * (.text 0x11d65c: ((h * 9) >> 11 ^ h * 9) * 0x8001) - the hash every v0.6 name lookup compares.
 * Empty text hashes to 0. */
uint32_t weapon_give_name_hash(const char* text);

/* kWeaponList index for the typed text: bare or 0x-prefixed hex digits are taken as the hash itself,
 * anything else is hashed with weapon_give_name_hash; -1 when nothing in the list matches. The list
 * is the validation: a text that resolves to no entry is refused. */
int weapon_give_by_name(const char* text);

/* Opens the keyboard ("Weapon name", the v0.6 prompt id 2 of dispatcher .text 0x1cc27).
 * Returns 1 when the game accepted the dialog, 0 when it refused, one is already up (ours or
 * another module's) or the give of a previous text is still in flight. */
int weapon_give_begin(void);

/* Once per script tick: opens the dialog for a pending WEAPON_REQ_TYPE_NAME, polls it, resolves the
 * text and hands the weapon to the player: readiness poll every 15 ticks, one give, bounded wait. */
void weapon_give_tick(void);

/* The keyboard is ours while the dialog is open; for the shared-keyboard gating, same shape as
 * bodyguard_extra_keyboard_busy(). */
int weapon_give_keyboard_busy(void);

#ifdef WEAPON_GIVE_TEST
void weapon_give_reset(void);
#endif

#endif
