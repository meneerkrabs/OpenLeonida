/* Consumables Menu effects: v0.6 action 61 (see consumables_effects.h for the evidence map).
 *
 * v0.6 flow for "who = you" (menu BSS 0x14ed18 == 0, the only target this port has):
 *   .text 0xc015  pending word 0x14ed14 (arg+1) -> item = registry[arg] (.rodata 0xfb790)
 *   .text 0xc047  inventory = FUN_00165f22(); none -> "Item not found in the game"
 *   .text 0xc162  FUN_00168c38(item): 0 -> "Item not found in the game", != 1 -> "Not a consumable in this version"
 *   .text 0xc1a6  FUN_0015c598: PLAYER_PED_ID; none -> "No player"
 *   .text 0xc1b3  Spawn to (0x14ed24) != 0 -> Ground: world prop through the spooner queue (not in this port)
 *   .text 0xc29e  game function 0x3afc1e0(&out, inventory, item, (int64)Amount, 0xbc9403c8, 0); txn = out[0]
 *   .text 0xc2df  kind = FUN_00168bca(item), jump table .rodata 0xd4f5c:
 *                 0 -> 0x14cfc start the hand use 11 frames later, 1 -> 0x14cc2 carried six-pack prop,
 *                 2 -> 0x14cdf armour refill, 3/4 -> 0xc32d ammo refill, 5 -> 0x14c94 inventory only
 * The _INVENTORY_TRANSACTION_* natives are NOT part of this flow (v0.6 uses them only for weapon locations,
 * FUN_0016e52f and .text 0x21796 / 0x6fac9). */
#include "consumables_effects.h"
#include "consumables_menu.h"

/* Natives, runtime handler = v0.6 constant + 0x400000; slot counts are the ones v0.6 passes at the call site. */
#define CONS_NATIVE_PED_BUSY UINT64_C(0x7145d20)    /* 0x6d45d20 @ .text 0xbccc: (ped, 1), 3 slots, result byte */
#define CONS_NATIVE_PED_CLEAR UINT64_C(0x71293e0)   /* 0x6d293e0 @ .text 0xbd6d: (ped, 0, 0, 1, 1, 0), 7 slots */
#define CONS_NATIVE_CAN_USE UINT64_C(0x7134610)     /* 0x6d34610 @ .text 0xbec4: (ped, &ConsUseRequest), 3 slots */
#define CONS_NATIVE_START_USE UINT64_C(0x7140c40)   /* 0x6d40c40 @ .text 0xbf0d: (ped, &ConsUseRequest), 3 slots */
#define CONS_NATIVE_ARMOUR_GET UINT64_C(0x704b4a0)  /* 0x6c4b4a0 @ .text 0xabe2: (ped, slot), 3 slots, float */
#define CONS_NATIVE_ARMOUR_SET UINT64_C(0x7043ac0)  /* 0x6c43ac0 @ .text 0xac13: (ped, float, slot), 4 slots */
#define CONS_NATIVE_HAS_WEAPON UINT64_C(0x71791b0)  /* 0x6d791b0 @ FUN_00160ce9 0x60d1c: (ped, weapon, 0, 0), 5 slots */
#define CONS_NATIVE_AMMO_ITEM UINT64_C(0x7186020)   /* 0x6d86020 @ FUN_00168e48 0x68e8d: (ped, weapon), 3 slots */
#define CONS_NATIVE_AMMO_MAX UINT64_C(0x7177200)    /* 0x6d77200 @ FUN_00168e48 0x68eae: (ped, int*, weapon), 4 slots */
/* tsv 0x717a720 _SET_INVENTORY_ITEM_COUNT(Entity ped, Any item, int count); v0.6 passes a fifth slot 0 */
#define CONS_NATIVE_SET_ITEM_COUNT UINT64_C(0x717a720) /* 0x6d7a720 @ FUN_00168e48 0x68eea: 5 slots */

#define CONS_USE_DELAY 11 /* .text 0xbc36: frame - stamp must reach 0xb */
#define CONS_USE_RETRY 10 /* .text 0xbff3: stamp = frame + 10 after a clear */
#define CONS_USE_CLEARS 2 /* .text 0xbd5f: clear while the attempt counter is <= 2 */

ConsFxState g_consFx;

static uint32_t s_frame;
/* Pad and MDSL publish to one script-tick slot. Keep it until delayed use is finished. */
enum { SLOT_FREE, SLOT_WRITING, SLOT_READY, SLOT_USING };
static int32_t s_slot;
static int32_t s_hand;
static FxEntity s_usePed;
static uintptr_t s_useInventory;
static uint32_t s_useItem;   /* v0.6 0x14ed00: item waiting for its hand use, 0 = none */
static uint32_t s_useStamp;  /* v0.6 0x14ed04 */
static int32_t s_useTries;   /* v0.6 0x14ed08 */
static ConsUseRequest s_use; /* v0.6 0x14ed70 */
static int32_t s_ammoMax;    /* out cell of CONS_NATIVE_AMMO_MAX */

/* FUN_00168bca, constants as listed there. */
int cons_item_kind(uint32_t item)
{
	switch (item) {
	case 0x98c9086d: /* Pet Snacks x10 */
	case 0xa73aaf14: /* Belial Hot Sauce */
		return CONS_KIND_INVENTORY_ONLY;
	case 0x5377ebc6:
	case 0xa97b9828:
	case 0xaef4a2d2:
	case 0xe7db948f:
	case 0x0c6e5db4:
	case 0x1b91fbfb:
		return CONS_KIND_SIXPACK;
	case 0xbfd0c5c4:
		return CONS_KIND_AMMO;
	case 0x083e46a4:
		return CONS_KIND_EXPLOSIVES;
	case 0xa4d3299c:
		return CONS_KIND_ARMOUR;
	}
	return CONS_KIND_USE;
}

static void cons_zero4(uint64_t out[4])
{
	out[0] = out[1] = out[2] = out[3] = 0;
}

/* .text 0xabbd..0xac51: six armour slots; a slot whose float is > 0 is written back with that value. */
static int cons_refill_armour(FxEntity ped)
{
	int count = 0;
	for (uint64_t slot = 0; slot < 6; ++slot) {
		uint64_t out[4];
		uint64_t get[3] = {ped.slot[0], ped.slot[1], slot};
		cons_zero4(out);
		fx_native(CONS_NATIVE_ARMOUR_GET, get, 3, out);
		uint32_t bits = (uint32_t)out[0];
		/* vucomiss against 0.0 / jbe: positive and not NaN */
		if (bits == 0 || bits > 0x7f800000u) continue;
		uint64_t set[4] = {ped.slot[0], ped.slot[1], bits, slot};
		fx_native(CONS_NATIVE_ARMOUR_SET, set, 4, 0);
		++count;
	}
	return count;
}

/* FUN_00168e48: set the ammo item of one weapon to its maximum. */
static int cons_refill_weapon(FxEntity ped, uint32_t weapon)
{
	uint64_t out[4];
	uint64_t args[5] = {ped.slot[0], ped.slot[1], weapon, 0, 0};
	cons_zero4(out);
	fx_native(CONS_NATIVE_AMMO_ITEM, args, 3, out);
	uint32_t ammo_item = (uint32_t)out[0];
	s_ammoMax = 0;
	args[2] = (uint64_t)(uintptr_t)&s_ammoMax;
	args[3] = weapon;
	fx_native(CONS_NATIVE_AMMO_MAX, args, 4, out);
	if (!ammo_item || s_ammoMax <= 0) return 0;
	args[2] = ammo_item;
	args[3] = (uint32_t)s_ammoMax;
	args[4] = 0;
	fx_native(CONS_NATIVE_SET_ITEM_COUNT, args, 5, out);
	return 1;
}

/* FUN_00168cdb: every owned weapon of the pack's class. */
static int cons_refill_ammo(FxEntity ped, int explosives)
{
	int count = 0;
	for (int i = 0; i < CONS_REFILL_WEAPONS; ++i) {
		uint8_t flags = kConsRefillWeapons[i].flags;
		if (explosives ? !(flags & 2) : (flags & 0xe) != 8) continue;
		uint32_t weapon = kConsRefillWeapons[i].hash;
		uint64_t out[4];
		uint64_t has[5] = {ped.slot[0], ped.slot[1], weapon, 0, 0};
		cons_zero4(out);
		fx_native(CONS_NATIVE_HAS_WEAPON, has, 5, out);
		if (!(out[0] & 1)) continue;
		count += cons_refill_weapon(ped, weapon);
	}
	return count;
}

static void cons_fail(int32_t status)
{
	g_consFx.status = status;
	fx_sound_fail();
}

static void cons_done(int32_t status)
{
	g_consFx.status = status;
	fx_sound_ok();
}

/* The give block, .text 0xc047..0xc35d and its out-of-line cases. */
static void cons_give(int32_t index, int32_t amount)
{
	uint32_t item = kConsumableItems[index];
	g_consFx.index = index;
	g_consFx.item = item;
	g_consFx.amount = amount;
	g_consFx.kind = cons_item_kind(item);
	g_consFx.txn = 0;
	g_consFx.count = 0;

	uintptr_t inventory = cons_game_inventory();
	if (!inventory) { cons_fail(CONS_FX_NO_INVENTORY); return; }
	int registry = cons_game_registry(item);
	if (registry == 0) { cons_fail(CONS_FX_NOT_FOUND); return; }
	if (registry != 1) { cons_fail(CONS_FX_NOT_CONSUMABLE); return; }
	FxEntity ped;
	if (!fx_player(&ped)) { cons_fail(CONS_FX_NO_PLAYER); return; }

	uint32_t invalid = 0;
	uint32_t txn = cons_game_give(inventory, item, amount, &invalid);
	g_consFx.txn = txn;
	/* Fail closed even for rows where the original continued after refusal. */
	if (txn == invalid) { cons_fail(CONS_FX_REFUSED); return; }

	switch (g_consFx.kind) {
	case CONS_KIND_ARMOUR: /* 0x14cdf sets 0x14ea04 = 5, consumed at 0xabae */
		g_consFx.count = cons_refill_armour(ped);
		if (g_consFx.count) cons_done(CONS_FX_REFILLED); else cons_fail(CONS_FX_NOTHING_TO_REFILL);
		return;
	case CONS_KIND_AMMO:
	case CONS_KIND_EXPLOSIVES: /* 0xc32d */
		g_consFx.count = cons_refill_ammo(ped, g_consFx.kind == CONS_KIND_EXPLOSIVES);
		if (g_consFx.count) cons_done(CONS_FX_REFILLED); else cons_fail(CONS_FX_NOTHING_TO_REFILL);
		return;
	case CONS_KIND_SIXPACK:
		/* v0.6 0x14cc2 also puts a carried six-pack prop in the hand through the spooner object queue
		 * (FUN_001649b1 -> 0x1fd8210). Carrying is not wired here: only the inventory give happens. */
	case CONS_KIND_INVENTORY_ONLY: /* 0x14c94: "The game refused it" when txn is the invalid id */
		cons_done(CONS_FX_GIVEN);
		return;
	}
	/* 0x14cfc: remember the item, stamp the frame, success sound; the use block picks it up 11 frames later. */
	s_usePed = ped;
	s_useInventory = inventory;
	s_useItem = item;
	s_useStamp = s_frame;
	s_useTries = 0;
	cons_done(CONS_FX_GIVEN);
}

/* The use block, .text 0xbc1d..0xc00f, for slot 0 of "who = you". */
static void cons_use_tick(void)
{
	if (!s_useItem) return;
	/* v0.6 compares unsigned (jb), which lets a retry stamped frame+10 run on the very next frame; the signed
	 * compare here honours the stamp, so a cleared ped gets its 21 frames. */
	if ((int32_t)(s_frame - s_useStamp) < CONS_USE_DELAY) return;

	uint32_t item = s_useItem;
	FxEntity ped;
	uintptr_t inventory = cons_game_inventory();
	/* Never clear tasks or start use on a replacement character, including on retries. */
	if (inventory != s_useInventory || !fx_player(&ped) ||
	    ped.slot[0] != s_usePed.slot[0] || ped.slot[1] != s_usePed.slot[1]) {
		g_consFx.status = CONS_FX_USE_GAVE_UP;
		s_useItem = 0;
		s_useTries = 0;
		return;
	}

	uint64_t out[4];
	uint64_t busy[3] = {ped.slot[0], ped.slot[1], 1};
	cons_zero4(out);
	fx_native(CONS_NATIVE_PED_BUSY, busy, 3, out);
	if (out[0] & 0xff) {
		if (s_useTries <= CONS_USE_CLEARS) {
			uint64_t clear[7] = {ped.slot[0], ped.slot[1], 0, 0, 1, 1, 0}; /* ymm at .rodata 0xd3b40 */
			fx_native(CONS_NATIVE_PED_CLEAR, clear, 7, out);
			++s_useTries;
			s_useStamp = s_frame + CONS_USE_RETRY;
			g_consFx.status = CONS_FX_USE_BUSY;
			return;
		}
		s_useItem = 0;
		s_useTries = 0;
		g_consFx.status = CONS_FX_USE_GAVE_UP;
		return;
	}

	uint8_t* raw = (uint8_t*)&s_use;
	for (unsigned i = 0; i < sizeof s_use; ++i) raw[i] = 0;
	s_use.item = item;
	s_use.minus1 = -1;
	s_use.f28[0] = s_use.f28[1] = 0xbf800000u; /* vbroadcastss .rodata 0xd36fc = -1.0f */
	s_use.hand = s_hand;
	s_use.info = cons_game_use_info(ped, item);
	if (!s_use.info) s_use.tree = cons_game_use_tree(item);

	uint64_t use[3] = {ped.slot[0], ped.slot[1], (uint64_t)(uintptr_t)&s_use};
	cons_zero4(out);
	fx_native(CONS_NATIVE_CAN_USE, use, 3, out);
	int can = (int)(out[0] & 0xff);
	int start = 0;
	if (can && (s_use.tree | s_use.info)) {
		cons_zero4(out);
		fx_native(CONS_NATIVE_START_USE, use, 3, out);
		start = (int)(out[0] & 0xff);
	}
	uint32_t have = cons_game_have(inventory, item);
	s_useItem = 0;
	s_useTries = 0;
	if (start) {
		g_consFx.status = CONS_FX_USE_STARTED;
		return;
	}
	cons_fail(have ? CONS_FX_USE_NO_ANIM_HAVE : CONS_FX_USE_NO_ANIM);
}

int consumables_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	if (action != CONSUMABLES_MENU_SPAWN || (unsigned)arg >= CONS_ITEM_COUNT ||
	    page != consumables_item_page(arg)) return 0;
	int32_t hand = g_consHand, target = g_consSpawnTo;
	if ((unsigned)hand > 2 || (unsigned)target > CONS_SPAWN_GROUND ||
	    g_consAmount < 1 || g_consAmount > 10) return 0;
	int32_t empty = SLOT_FREE;
	if (!__atomic_compare_exchange_n(&s_slot, &empty, SLOT_WRITING, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 0;
	consumables_menu_action(action, arg);
	if (target == CONS_SPAWN_GROUND) {
		/* Legacy ground request only: never pass it to the inventory tick. */
		g_consFx.status = CONS_FX_GROUND;
		__atomic_store_n(&s_slot, SLOT_FREE, __ATOMIC_RELEASE);
		return 0;
	}
	s_hand = hand;
	g_consFx.status = CONS_FX_QUEUED;
	__atomic_store_n(&s_slot, SLOT_READY, __ATOMIC_RELEASE);
	return 1;
}

void consumables_effects_tick(void)
{
	++s_frame;
	int32_t slot = __atomic_load_n(&s_slot, __ATOMIC_ACQUIRE);
	if (slot == SLOT_USING) {
		cons_use_tick();
	} else if (slot == SLOT_READY) {
		int32_t item, amount;
		if (consumables_menu_take(&item, &amount) && (unsigned)item < CONS_ITEM_COUNT && amount >= 1 && amount <= 10)
			cons_give(item, amount);
	} else return;
	__atomic_store_n(&s_slot, s_useItem ? SLOT_USING : SLOT_FREE, __ATOMIC_RELEASE);
}
