#ifndef BODYGUARD_EFFECTS_H
#define BODYGUARD_EFFECTS_H
/* Bodyguard Menu effects (pages 66..72): spawns guards and attackers through the open menu's own ped
 * creation state machine and keeps their handles in a bounded roster.
 *
 * The module touches the game only through fx.h plus the five hooks below, which live in teleport.c
 * (see INTEGRATION.md of the bodyguard delivery). Host tests stub the hooks. */
#include <stdint.h>
#include "fx.h"

#define BODYGUARD_ROSTER_MAX 16  /* tracked bodyguards */
#define BODYGUARD_SPAWNED_MAX 16 /* tracked attackers and attack dogs */

/* kModels[] index used by "Spawn bodyguard(s)". Default 768 = hash 0x4c526f3bba2d8444, the v0.6 default
 * (DAT_002192cc = 1 -> DAT_001fbae0[1], named 's_m_x_privatesecuritybodyguard_00' in PTR_s_Clone_of_me_001d3450).
 * A later "Pick model" row may write another kModels index here. */
extern int32_t g_bodyguardModel;

int bodyguard_effects_action(int32_t page, uint8_t action, int32_t arg); /* script only: 1 = performed/accepted */
int bodyguard_effects_post(int32_t page, uint8_t action, int32_t arg); /* 1 = queued atomically; no game calls */
void bodyguard_effects_tick(void); /* once per script tick: request queue, spawn job, toggles, roster upkeep */

/* 1 when this module implements the v0.6 action/arg pair; everything else stays a request. */
int bodyguard_effects_supported(uint8_t action, int32_t arg);
int bodyguard_effects_guards(void);  /* live roster entries */
/* Handles of the live guards, in roster order (for bodyguard_more_bind_guards). 1 or more = written. */
int bodyguard_effects_guard_list(FxEntity* out, int max);
int bodyguard_effects_spawned(void); /* live attackers + attack dogs */
int bodyguard_effects_busy(void);    /* a spawn job is still creating peds */
void bodyguard_effects_reset(void);  /* host/test reset only, when no adapter request is in flight */

/* Hooks into the existing model state machine (teleport_model.inc, model_tick). Defined in teleport.c.
 * request: 1 = accepted (kModels[model_index] will be spawned 3 m ahead of the player), 0 = busy, try again,
 *          -1 = refused (invalid kModels index). The loader performs the remaining validation.
 * take:    1 = *out is the new ped, 0 = still working, -1 = nothing was spawned. */
int ol_model_spawn_request(int model_index);
int ol_model_spawn_take(FxEntity* out);
/* v0.6 gate in front of the group natives: (*(code*)0x2cd14d0)() != 0 (call sites 0x2fd22 and 0x6a72d). */
int ol_bodyguard_group_ready(void);
/* v0.6 FUN_00161d96 (vaddr 0x61d96): room left in the pool at 0xdc27100 before a task native is issued. */
int ol_bodyguard_task_room(void);
/* v0.6 FUN_0016a2e7 + FUN_0015e85c (vaddr 0x5e85c): remove a ped that is not the player through the game's
 * own entity removal. 1 = the removal was issued, 0 = not a removable ped. Last resort of the delete rows. */
int ol_bodyguard_ped_remove(FxEntity ped);

#endif
