#ifndef CONSUMABLES_EFFECTS_H
#define CONSUMABLES_EFFECTS_H
/* Game side of Main > Consumables Menu (pages 79-83, v0.6 action 61).
 *
 * Reconstructed from the v0.6 per-frame function, .text 0xbc1d..0xc3e8 (use block at 0xbc1d, give block at
 * 0xc015) plus FUN_00168bca / FUN_00168c38 / FUN_00168cdb / FUN_00168dbf / FUN_00168e48 / FUN_00165f22.
 * consumables_effects.c holds the flow and calls natives through fx.h only; the four plain game functions and
 * the game globals the flow needs are behind the cons_game_* seam (consumables_game.c on the PS5, stubs in the
 * host test), the same split as maploc.c / maploc_game.c. */
#include <stdint.h>
#include "fx.h"

#define CONS_ITEM_COUNT 76      /* v0.6 validates arg+1 in 1..0x4c at .text 0xc026 */
#define CONS_REFILL_WEAPONS 111 /* FUN_00168cdb walks 0xc24 / 0x1c rows */

/* tables/consumable_items.c */
typedef struct ConsRefillWeapon { uint32_t hash; uint8_t flags; } ConsRefillWeapon;
extern const uint32_t kConsumableItems[CONS_ITEM_COUNT];
extern const ConsRefillWeapon kConsRefillWeapons[CONS_REFILL_WEAPONS];

/* v0.6 choice values (page 99 rows read from the ELF): Spawn to = {"Inventory", "Ground"},
 * Hand = {"Game picks", "Right", "Left"}. g_consSpawnTo / g_consHand are read with these meanings. */
#define CONS_SPAWN_INVENTORY 0
#define CONS_SPAWN_GROUND 1

/* FUN_00168bca: what the give block does after the inventory give. */
enum {
	CONS_KIND_USE = 0,     /* every other item: start the hand use */
	CONS_KIND_SIXPACK = 1, /* carried prop (needs the spooner object queue) */
	CONS_KIND_ARMOUR = 2,  /* refill the six armour slots */
	CONS_KIND_AMMO = 3,    /* refill ammo of owned weapons, flags & 0xe == 8 */
	CONS_KIND_EXPLOSIVES = 4, /* refill ammo of owned weapons, flags & 2 */
	CONS_KIND_INVENTORY_ONLY = 5 /* never held: inventory only */
};
int cons_item_kind(uint32_t item);

enum {
	CONS_FX_IDLE = 0,
	CONS_FX_QUEUED,          /* accepted by consumables_effects_action, waiting for the tick */
	CONS_FX_GIVEN,           /* inventory give returned a transaction id */
	CONS_FX_REFUSED,         /* give returned the game's invalid id (v0.6 " (refused)") */
	CONS_FX_NO_INVENTORY,    /* no player inventory object */
	CONS_FX_NOT_FOUND,       /* v0.6 "Item not found in the game" */
	CONS_FX_NOT_CONSUMABLE,  /* v0.6 "Not a consumable in this version" */
	CONS_FX_NO_PLAYER,       /* v0.6 "No player" */
	CONS_FX_GROUND,          /* Spawn to = Ground: not implemented, the request stays pending */
	CONS_FX_REFILLED,        /* ammo or armour refilled, count > 0 */
	CONS_FX_NOTHING_TO_REFILL, /* v0.6 "No weapon to refill" */
	CONS_FX_USE_BUSY,        /* ped busy, tasks cleared, retrying */
	CONS_FX_USE_GAVE_UP,     /* still busy after three clears */
	CONS_FX_USE_STARTED,     /* hand use started */
	CONS_FX_USE_NO_ANIM,     /* v0.6 "The game has no hand animation for this one" */
	CONS_FX_USE_NO_ANIM_HAVE /* same, "it is in your inventory" */
};
typedef struct ConsFxState {
	int32_t status;
	int32_t index;   /* action-61 arg of the last request */
	uint32_t item;   /* its item hash */
	int32_t amount;
	int32_t kind;
	uint32_t txn;    /* transaction id returned by the give */
	int32_t count;   /* weapons or armour slots refilled */
} ConsFxState;
extern ConsFxState g_consFx;

/* The block the two use natives get a pointer to (v0.6 menu BSS 0x14ed70, 0x60 bytes, built at .text 0xbdbd). */
typedef struct ConsUseRequest {
	uint32_t item;         /* +0x00 item hash */
	uint32_t info;         /* +0x04 result of game function 0x619c9d0 */
	int32_t minus1;        /* +0x08 -1 */
	uint32_t tree;         /* +0x0c value tagged 0xc76bc07d in the item's registry row */
	uint8_t zero_10[0x18];
	uint32_t f28[2];       /* +0x28 two floats -1.0 (0xbf800000) */
	uint32_t zero_30;
	int32_t hand;          /* +0x34 Hand choice: 0 game picks, 1 right, 2 left */
	uint8_t zero_38[0x28];
} ConsUseRequest;
_Static_assert(sizeof(ConsUseRequest) == 0x60, "v0.6 zeroes 0x14ed70..0x14edd0");
_Static_assert(__builtin_offsetof(ConsUseRequest, f28) == 0x28, "floats at 0x14ed98");
_Static_assert(__builtin_offsetof(ConsUseRequest, hand) == 0x34, "hand at 0x14eda4");

int consumables_effects_action(int32_t page, uint8_t action, int32_t arg); /* 1 = accepted, 0 = unsupported */
void consumables_effects_tick(void); /* once per script tick: gives the accepted request, drives the hand use */

/* ---- game seam: consumables_game.c (PS5) / host test stubs ---- */
uintptr_t cons_game_inventory(void);                 /* FUN_00165f22: the player's inventory object or 0 */
int cons_game_registry(uint32_t item);               /* FUN_00168c38: 0 unknown, 1 consumable, -1 other type */
/* Game function 0x3afc1e0 as called at .text 0xc29e. Returns the first dword of its out block (transaction id)
 * and stores the game's invalid id (dword 0xdb96260) in *invalid. */
uint32_t cons_game_give(uintptr_t inventory, uint32_t item, int32_t amount, uint32_t* invalid);
uint32_t cons_game_use_info(FxEntity ped, uint32_t item); /* game function 0x619c9d0, .text 0xbe0a */
uint32_t cons_game_use_tree(uint32_t item);          /* .text 0xbe27..0xbeb2 */
uint32_t cons_game_have(uintptr_t inventory, uint32_t item); /* game function 0x834a90, .text 0xbf48 */
#endif
