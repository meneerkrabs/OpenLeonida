#ifndef LEONIDA_SPOONER_EFFECTS_H
#define LEONIDA_SPOONER_EFFECTS_H

#include <stdint.h>
#include "fx.h"

/* Object Spooner effects: the bookkeeping half.
 *
 * A bounded roster of the entities the Spooner pages spawned, plus the rows that only need that roster:
 * Remove Entities > Delete last object / Delete all objects / Delete spawned animals / Delete everything
 * spawned, and Settings > Freeze spawned objects. Nothing here spawns: the spawn path calls
 * spooner_effects_adopt() with the entity it created. An entity that was never adopted is never touched.
 *
 * Threads: spooner_effects_action() and spooner_effects_count() make no game call and may run in the pad
 * hook (pad.c run_action) or a row builder. spooner_effects_adopt() and spooner_effects_tick() call natives
 * and belong on the script thread (teleport_tick). */

#define SPOONER_ROSTER_MAX 256 /* 64 cut a 95-object map short; the map loader shares this roster */

enum {
	SPOONER_KIND_ANY = 0, /* spooner_effects_count() only */
	SPOONER_KIND_OBJECT = 1,
	SPOONER_KIND_ANIMAL = 2,
};

/* Take a freshly spawned entity into the roster. 1 = in the roster (also when it already was), 0 = refused:
 * zero handle, unknown kind, the game does not know the entity, or SPOONER_ROSTER_MAX live entries already. Script thread. */
int spooner_effects_adopt(FxEntity e, int kind);
/* Manual spawn only: record whether its finish pass already froze the object. Script thread. */
int spooner_effects_adopt_manual(FxEntity e, int frozen);

/* Entries of that kind (SPOONER_KIND_ANY = all). Bookkeeping only; dead entries leave within SPOONER_ROSTER_MAX ticks. */
int spooner_effects_count(int kind);
/* Existing ship helpers: read an owned roster entry by index. */
int spooner_effects_entry(int index, FxEntity *out);
/* Object IDs only, oldest first; -1 if a concurrent publication prevents a coherent read. */
int spooner_effects_snapshot(int32_t ids[SPOONER_ROSTER_MAX]);
int spooner_effects_remove_id(int32_t id); /* queues by ID, never by row number */
/* Attempt the v0.6 object removal on an exact entity; caller confirms liveness. */
int spooner_effects_remove_object(FxEntity e);

/* 1 = a delete over the roster was queued for the next tick. 0 = not a row of this module, or the roster
 * has nothing of that kind: the caller keeps its request path (spooner_menu_action). No game call. */
int spooner_effects_action(int32_t page, uint8_t action, int32_t arg);

/* Once per script tick: runs queued deletes, applies/undoes the freeze toggle, drops dead entries. */
void spooner_effects_tick(void);

/* Forget the roster without touching the game (host tests; a new game session). */
void spooner_effects_reset(void);

#endif
