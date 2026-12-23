#ifndef OL_BODYGUARD_MORE_H
#define OL_BODYGUARD_MORE_H
/* Bodyguard Menu, the eleven rows that bodyguard_extra.c / bodyguard_effects.c / bodyguard_attack2.c leave open:
 *   Vehicle convoy (v0.6 p159 -> page 69) : Add nearest empty car, Add my car, Remove convoy cars   74/1, 74/2, 74/3
 *   Other peds (p237 -> page 71)          : Pet, Chauffeur to waypoint, Dismiss chauffeur          58/2061..2063
 *   Animations (p63 -> page 67)           : Type animation, Type facial animation                  53/3, 53/4
 *   Player actions (p238 -> page 72)      : Become nearest animal, Tennis swing                    58/2065, 58/2067
 *   Bodyguard Menu (p66 -> page 66)       : Type weapon name for guards                            53/6
 *
 * Transcribed from leonida06-menu.elf (call sites cited in bodyguard_more.c). A row whose building block is missing
 * stays inert with a named blocker (bodyguard_more_blocker); nothing here guesses a native.
 * Script thread only; the pad thread uses bodyguard_more_post.
 *
 * Integration (nothing of it is done here, existing files are untouched):
 *   pad.c       bodyguard_more_post(page, action, arg) next to bodyguard_extra_post / bodyguard_effects_post
 *   teleport.c  bodyguard_more_tick() after bodyguard_effects_tick(); bodyguard_more_bind_guards(list) once
 *   "Stop animation" (53/5)     -> also call bodyguard_more_anim_stop()
 *   "Delete spawned peds" (58/2057) -> also call bodyguard_more_delete_spawned()
 *   tables/menu_bodyguard.c     the `effect: needs ...` comments of the eleven rows (listed in the delivery report) */
#include <stdint.h>
#include "fx.h"

/* v0.6 holds 3 (ELF 0x6b7b8: 0x90 bytes of 0x30 at 0x152600). v0.7.1 raises it to 8: its header reads "Convoy cars
 * (up to 8)" and its refusal "The convoy is full (8 cars)". Both are release texts, not a measured capacity. */
#define BM_CONVOY_SLOTS 8
#define BM_PET_MAX 8       /* v0.6 shares one 32-entry roster; this module keeps its own */
#define BM_GUARD_MAX 8     /* ELF 0x2dfa8: guard slots 0..7 of 0x60 bytes at 0x128a20 */

int bodyguard_more_supported(int32_t page, uint8_t action, int32_t arg);
/* Pad thread: queue the triple for the script thread (newest wins). 1 = queued. */
int bodyguard_more_post(int32_t page, uint8_t action, int32_t arg);
/* Script thread. 1 = performed/started, 0 = refused (fail sound already played), -1 = inert row (blocker named,
 * fail sound played). Pure toasts ("Return to your body ...") return 1 and set bodyguard_more_message(). */
int bodyguard_more_action(int32_t page, uint8_t action, int32_t arg);
/* Named blocker of an inert row (or the unported part of a built row), 0 for a complete row. */
const char* bodyguard_more_blocker(int32_t page, uint8_t action, int32_t arg);
/* Once per script tick: posted action, OSK polling, pet creation, facial/swing load, convoy upkeep, guard grant. */
void bodyguard_more_tick(void);
int bodyguard_more_keyboard_busy(void);
/* Last v0.6 toast text this module raised (ELF string), 0 when none. The port has no toast primitive. */
const char* bodyguard_more_message(void);

/* The guard handles the typed weapon is granted to (v0.6 roster 0x128a20, 8 slots). bodyguard_effects.c exports
 * only a count, so until this is bound the row "Type weapon name for guards" is inert. Returns how many it wrote. */
typedef int (*BmGuardList)(FxEntity* out, int max);
void bodyguard_more_bind_guards(BmGuardList list);

void bodyguard_more_anim_stop(void);     /* release typed facial / swing dictionary */
int bodyguard_more_delete_spawned(void); /* FUN_0019b039 mask 0x28: pets (kind 3) and chauffeur (kind 5) */

/* FUN_0016b7b8 (0x6b7b8): 1 added, 0 already listed, -1 convoy full. owned 1 is the p38 spawn lane (not a row here). */
int bodyguard_more_convoy_add(FxEntity handle, int owned);

/* ---- state read-outs ---- */
int bodyguard_more_convoy_slot(int index, FxEntity* handle, int* owned, int* release, uint32_t* stamp);
int bodyguard_more_convoy_count(void);
int bodyguard_more_pets(void);
int bodyguard_more_animal_body(void); /* v0.6 DAT_00284134 */
int bodyguard_more_busy(void);        /* pet job or typed prompt in flight */
void bodyguard_more_reset(void);

/* ---- pure transcriptions ---- */
/* FUN_001669bf: lower-case joaat from `seed` (0 = fresh). bm_joaat_final = the 9x>>11 *0x8001 finalizer. */
uint32_t bm_joaat_raw(uint32_t seed, const char* text);
uint32_t bm_joaat_final(uint32_t raw);
/* 0x1d644..0x1d729: first space splits dict and clip, more spaces are skipped, a missing clip (or no space) fails.
 * text is edited in place. 1 = *dict and *clip point into text. */
int bm_split_dict_clip(char* text, const char** dict, const char** clip);
/* 0x1d42d..0x1d5d4 over kWeaponList: index or -1. The display-name alternative (hash of the name at .rodata 0xf0180
 * + w16) needs that name blob, which this port does not carry. */
int bm_weapon_find(const char* text);
/* FUN_0015ee07 over kVeh (row +0xd): 3 aircraft, 4 boat, 2 / 1 ground, 0 other / not found. */
int bm_vehicle_class(uint64_t model);
/* FUN_0016b345 ammo value for kWeaponList index (table .rodata 0xf8c20, 0x6f words). */
uint32_t bm_grant_ammo(int index);
/* Tennis, case 0x13 of group 8: decision only. */
enum { BM_TENNIS_ASK = 0, BM_TENNIS_GIVE_PLAY = 1, BM_TENNIS_PLAY = 2, BM_TENNIS_PLAY_ON_MSG = 3 };
/* flag_set = v0.6 DAT_0024ea28 != 0 (window 0xb4 frames, else 0x5a); stamp = DAT_0028428c, now = frame counter. */
int bm_tennis_step(int has_racket, uint32_t now, uint32_t* stamp, int flag_set, int play_on);
/* FUN_0019bec5 (0x9bec5..0x9bfe0): fills args and returns the slot count; *handler is the native.
 * has_waypoint = 0 selects the 7-slot wander task. z is the ground z FUN_0019b396 would return. Used by no row
 * until vehicle creation exists. */
int bm_chauffeur_task(FxEntity ped, FxEntity vehicle, int speed_choice, int has_waypoint, float wx, float wy,
                      float z, uint64_t args[9], uintptr_t* handler);
/* Pet follow task (0x44d55..0x44db1): 14 slots for native 0x713c070. */
int bm_pet_task(FxEntity pet, FxEntity player, uint64_t args[14]);
#endif
