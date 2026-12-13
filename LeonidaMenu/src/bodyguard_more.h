#ifndef OL_BODYGUARD_MORE_H
#define OL_BODYGUARD_MORE_H
/* Bodyguard Menu, the eleven rows that bodyguard_extra.c / bodyguard_effects.c / bodyguard_attack2.c leave open:
 *   Vehicle convoy (p159 -> page 69) : Add nearest empty car, Add my car, Remove convoy cars      74/1, 74/2, 74/3
 *   Other peds (p237 -> page 71)     : Pet, Chauffeur to waypoint, Dismiss chauffeur             58/2061..2063
 *   Animations (p63 -> page 67)      : Type animation, Type facial animation                     53/3, 53/4
 *   Player actions (p238 -> page 72) : Become nearest animal, Tennis swing                       58/2065, 58/2067
 *   Bodyguard Menu (p66 -> page 66)  : Type weapon name for guards                               53/6
 *
 * Transcribed from leonida06-menu.elf (call sites cited in bodyguard_more.c). Rows whose building block is missing
 * stay inert with a named blocker (bodyguard_more_blocker); nothing here guesses a native.
 * Script thread only; the pad thread uses bodyguard_more_post. Wiring is listed in docs/bodyguard_more.md-style notes
 * in the delivery report: pad.c dispatch, one tick call after bodyguard_effects_tick, Stop animation + Delete
 * spawned peds hooks. */
#include <stdint.h>
#include "fx.h"

#define BM_CONVOY_SLOTS 3  /* ELF 0x6b7b8 slot loop: 0x90 bytes of 0x30 */
#define BM_PET_MAX 8

/* 1 when this module owns the page/action/arg triple. */
int bodyguard_more_supported(int32_t page, uint8_t action, int32_t arg);
/* Pad thread: queue the triple for the script thread (newest wins). 1 = queued. */
int bodyguard_more_post(int32_t page, uint8_t action, int32_t arg);
/* Script thread. 1 = performed/started, 0 = refused (fail sound already played), -1 = inert row (blocker named). */
int bodyguard_more_action(int32_t page, uint8_t action, int32_t arg);
/* Named blocker of an inert row (or of the unported part of a built row), 0 for a complete row. */
const char* bodyguard_more_blocker(int32_t page, uint8_t action, int32_t arg);
/* Once per script tick: posted action, OSK polling, pet creation, facial load, convoy upkeep. */
void bodyguard_more_tick(void);
/* The keyboard is ours while a typed-name dialog is open. */
int bodyguard_more_keyboard_busy(void);
/* Last v0.6 toast text this module raised (ELF string), 0 when none. The port has no toast primitive yet. */
const char* bodyguard_more_message(void);

/* Integration hooks the existing rows need. */
void bodyguard_more_anim_stop(void);    /* release the typed facial dictionary: call from "Stop animation" (53/5) */
int bodyguard_more_delete_spawned(void); /* v0.6 FUN_0019b039 mask 0x7e share of kinds 3 and 5: pets (and chauffeur) */

/* ---- state read-outs (tests, status rows) ---- */
int bodyguard_more_convoy_count(void);
int bodyguard_more_convoy_slot(int index, FxEntity* handle, int* owned, int* release, uint32_t* stamp);
int bodyguard_more_pets(void);
int bodyguard_more_animal_body(void); /* v0.6 DAT_00284134: set by Become nearest animal, cleared by Return to my body */

/* ---- pure transcriptions ---- */
/* FUN_001669bf + finalizer: lower-case joaat, `seed` = 0 or the raw (un-finalized) hash of a prefix. */
uint32_t bm_joaat_raw(uint32_t seed, const char* text);
uint32_t bm_joaat_final(uint32_t raw);
/* 0x1d644..0x1d729 / 0x21970: first space splits dict and clip, further spaces are skipped, a missing clip fails.
 * text is edited in place. 1 = *dict and *clip point into text. */
int bm_split_dict_clip(char* text, const char** dict, const char** clip);
/* 0x1d42d..0x1d5d4: kWeaponList index the typed text selects, -1 for none. The display-name alternative
 * (hash of the name at .rodata 0xf0180 + w16) needs the name blob, which this port does not carry. */
int bm_weapon_find(const char* text);
/* FUN_0015ee07 over kVeh: 3 aircraft, 4 boat, 2 / 1 car family, 0 other; model = *(u64*)(info + 0x60). */
int bm_vehicle_class(uint64_t model);

/* Tennis swing, case 0x13 of group 8 (0x3e60e): decision only. */
enum { BM_TENNIS_ASK = 0, BM_TENNIS_GIVE_PLAY = 1, BM_TENNIS_PLAY = 2, BM_TENNIS_PLAY_ON_MSG = 3 };
int bm_tennis_step(int has_racket, uint32_t now, uint32_t* stamp, int slow_game, int play_on);

/* Chauffeur drive task, FUN_0019bec5 (0x9bec5..0x9bfe0): fills args and returns the slot count, *handler is the
 * native. waypoint = 0 selects the 7-slot wander task. Used by no row until vehicle creation exists. */
int bm_chauffeur_task(FxEntity ped, FxEntity vehicle, int speed_choice, const float* waypoint /* x,y,z or 0 */,
                      uint64_t args[9], uintptr_t* handler);
#endif
