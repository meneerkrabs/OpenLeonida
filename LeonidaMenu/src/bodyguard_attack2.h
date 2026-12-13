#ifndef BODYGUARD_ATTACK2_H
#define BODYGUARD_ATTACK2_H
/* Bodyguard > Spawn and attackers (v0.6 p181), group-8 rows of FUN_0013e60e (.text 0x3e60e..0x41554, creation tick
 * 0x43f70..0x4473c). Transcription of the weapon, passenger and sentry rows plus the pure parts of the vehicle and
 * clone rows; those two stay inert with a named blocker (bodyguard_attack2_blocker). See bodyguard_attack2.c.
 * Creation of the ped goes through the existing ol_model_spawn_request/take hooks (bodyguard_effects.h). */
#include <stdint.h>
#include "bodyguard_effects.h"

#define BA2_OWN_MAX 32 /* v0.6 roster 0x283e30: 0x20 entries of 0x18 bytes */

/* v0.6 spawn kinds (roster byte +0x10, DAT_00282ddc). */
enum { BA2_KIND_ATTACKER = 1, BA2_KIND_SENTRY = 2, BA2_KIND_PASSENGER = 4, BA2_KIND_CREW = 6 };

/* Action result: 1 = performed/started, 0 = refused (preconditions; fail sound already played), -1 = inert row. */
int bodyguard_attack2_action(int32_t arg); /* BODYGUARD_PED_PASSENGERS / SENTRY run; VEHICLE_ATTACKERS / CLONE return -1 */
const char* bodyguard_attack2_blocker(int32_t arg); /* named blockade of an inert row, 0 for a built row */
void bodyguard_attack2_tick(void);                  /* once per script tick */

/* Row "Spawn attackers" weapon: v0.6 0x4469a..0x446e6 after every creation except kinds 3 and 5. Call right after an
 * attacker was created (bodyguard_effects.c job_tick, before setup_attacker). 1 = request issued, 0 = Weapon None /
 * not a human ped / no script context. */
int bodyguard_attack2_equip(FxEntity ped, int kind);
int bodyguard_attack2_delete(uint32_t kind_mask); /* v0.6 FUN_0019b039: case 2 mask 0x42, case 9 mask 0x7e */
uint32_t ba2_weapon_hash(int index);   /* v0.6 DAT_001fbae0.. table 0xfb9b0, index 0..6; 0 outside */
int ba2_attacker_model_index(int menu_model); /* v0.6 DAT_001fbae0[5/3/1] mapped to the kModels index */

/* Rows 4 and 5 helpers. ba2_free_seat: FUN_0019b35f + FUN_0019bdf6, seat >= 0 or -2 (no vehicle / no free seat). */
int ba2_free_seat(FxEntity ped, FxEntity* vehicle);
int ba2_owned(int kind);               /* live peds this module made (0 = all kinds) */
int ba2_busy(void);

/* Row 2 (vehicle attackers), the buildable part: model data, slot, spawn anchor, crew seat and post-creation. */
typedef struct Ba2VehiclePlan {
	uint64_t vehicle_hash; /* v0.6 FUN_0013e60e case 10 */
	float z_offset;        /* FUN_0019bc68 param_2 */
	int slot;              /* 1..3 */
	int model;             /* kModels index of the crew */
	int crew;              /* peds per vehicle */
	int kind;              /* BA2_KIND_CREW */
} Ba2VehiclePlan;
void ba2_vehicle_plan(int heli, uint32_t press_counter, int menu_model, Ba2VehiclePlan* out);
void ba2_vehicle_anchor(const Ba2VehiclePlan* plan, float fwd_x, float fwd_y, const float pos[3], int ground_found,
                        float ground_z, float out[3]);
int ba2_crew_seat(int made); /* seat of crew ped number `made` (0 = driver -1) */
void ba2_crew_place(FxEntity ped, FxEntity vehicle, int made, FxEntity player); /* FUN_0019effe + FUN_0019eeaa */
void ba2_attacker_setup(FxEntity ped, FxEntity player, int combat);               /* FUN_0019eeaa */

/* Row 3 (clone of me), the buildable part: the Enemy slot adoption around FUN_0016a033. */
unsigned ba2_clone_begin(int clone_as, const uint8_t filled_before[8], int job_started);
int ba2_clone_adopt(unsigned token, int job_done, const uint8_t filled_now[8], int out_slots[8]);

void bodyguard_attack2_reset(void); /* host/test reset */

#endif
