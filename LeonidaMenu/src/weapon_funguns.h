#ifndef LEONIDA_WEAPON_FUNGUNS_H
#define LEONIDA_WEAPON_FUNGUNS_H

/* Weapon > Fun guns (kWeaponFunGuns, 13 rows of docs/v06-worklist.csv). Faithful
 * transcription of the v0.6 menu-ELF main fun-gun body, .text 0x39432..0x3b54d plus
 * the hit branch at 0x1974e. Handler addresses = v0.6 dispatcher address + 0x400000.
 *
 * Built (pure + real native calls, host-tested, NOT yet wired into a tick):
 *   force wrapper 0x6c56f, hold/release/melee scaling, distance step and clamps,
 *   choice-to-model table, model validation + REQUEST_MODEL, kill/damage native
 *   argument packs.
 * Inert, with a named blocker (funguns_blocker): the per-tick state machine, ray aim
 * origin, entity lookup helpers and the direct (non-dispatcher) spawn calls. */
#include <stdint.h>
#include "fx.h"

typedef struct { float x, y, z; } FunGunsVec;

/* 0x6c56f: [ACTIVATE_PHYSICS(ent) when activate] then SET_ENTITY_VELOCITY(ent, v). */
void funguns_force_apply(FxEntity ent, int activate, float x, float y, float z);

/* Slider conversions (menu words 0x119400 release=4, 0x119404 hold=5, 0x119408 melee=3). */
float funguns_hold_scale(int slider);                 /* .text 0x39c89..0x39cb6 */
float funguns_melee_factor(int slider);               /* .text 0x3a4a6 / 0x3b54d */
void  funguns_release_impulse(FunGunsVec dir, int slider, FunGunsVec* out); /* 0x39b40 */
void  funguns_melee_impulse_a(FunGunsVec dir2, int slider, FunGunsVec* out, int* activate); /* 0x3a4a6 */
void  funguns_melee_impulse_b(FunGunsVec dir2, int slider, FunGunsVec* out, int* activate); /* 0x3b54d */
int   funguns_release_activate(int entityType);       /* 0x39b4f: esi = (type != 3) */

/* Hold distance (.text 0x394fc..0x39578): buttons = word 0x128974, entityType = byte
 * +0x30 of the target record (2 = ped). Returns the new hold distance. */
float funguns_hold_distance(float dist, uint32_t buttons, int entityType);
float funguns_acquire_cap(void);                      /* 0x3952c: 120.0 */

/* Models (.text 0x39fc6, 0x3a00f..0x3a152). choice 1..9 -> model qword. */
int funguns_model_for_choice(int choice, uint64_t* model);
int funguns_model_stream(int choice);                 /* 1 = REQUEST_MODEL issued */
int funguns_model_loaded(uint64_t model);             /* 0x3a016 */
void funguns_model_release(uint64_t model);           /* 0x3a0c9 */
int funguns_spawn_done(FxEntity created);             /* 0x3a54f */

/* Kill/damage packs (.text 0x3b498 / 0x3b24b / 0x3b33e / 0x3b1cb). */
void funguns_kill_call(FxEntity target, FxEntity owner);     /* 7 slots */
int  funguns_damaged_by(FxEntity target, FxEntity owner);    /* 6 slots, out & 1 */
FxEntity funguns_last_attacker(FxEntity ped);                /* 2 slots */
void funguns_target_mark(FxEntity target);                   /* 2 slots */

/* Query the named blocker of a row ("" when nothing blocks the transcribed part). */
const char* funguns_blocker(int row);
int funguns_row_count(void);

#endif
