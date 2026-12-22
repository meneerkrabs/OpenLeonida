/* Host harness for consumables_effects.c: fx_host_stub.c records the natives, the cons_game_* seam is scripted
 * here. The stub's fx_native is renamed at compile time so this file can emulate the one native that writes
 * through a pointer argument (the ammo maximum); every call still goes through the stub's recorder. */
#include <stdio.h>
#include <string.h>
#include "consumables_effects.h"
#include "consumables_menu.h"
#include "tables.h"

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_ok, fx_host_fail, fx_host_rules;
extern uint64_t fx_host_result[4], fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern FxEntity fx_host_player;
void fx_host_reset(void);
void fx_native_stub(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4]);

#define N_BUSY 0x7145d20u
#define N_CLEAR 0x71293e0u
#define N_CAN 0x7134610u
#define N_START 0x7140c40u
#define N_ARM_GET 0x704b4a0u
#define N_ARM_SET 0x7043ac0u
#define N_HAS 0x71791b0u
#define N_AMMO_ITEM 0x7186020u
#define N_AMMO_MAX 0x7177200u
#define N_SET_COUNT 0x717a720u

static int g_ammoMax;                 /* value the ammo-maximum native writes */
static ConsUseRequest g_seenUse[4];   /* request block as it was when CAN_USE / START_USE ran */
static int g_seenUses;

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	fx_native_stub(handler, args, slots, out);
	if (handler == N_AMMO_MAX) *(int32_t*)(uintptr_t)args[2] = g_ammoMax;
	if ((handler == N_CAN || handler == N_START) && g_seenUses < 4)
		memcpy(&g_seenUse[g_seenUses++], (void*)(uintptr_t)args[2], sizeof(ConsUseRequest));
}

/* ---- scripted game seam ---- */
static uintptr_t s_inventory = 0x7000aa00;
static int s_registry = 1;
static uint32_t s_txn = 0x1234, s_invalid = 0xffffffffu, s_info = 0x51, s_tree = 0x77, s_have = 2;
static struct { uintptr_t inventory; uint32_t item; int32_t amount; } s_gives[8];
static int s_giveCount, s_infoCalls, s_treeCalls, s_haveCalls;

uintptr_t cons_game_inventory(void) { return s_inventory; }
int cons_game_registry(uint32_t item) { (void)item; return s_registry; }
uint32_t cons_game_give(uintptr_t inventory, uint32_t item, int32_t amount, uint32_t* invalid)
{
	if (s_giveCount < 8) { s_gives[s_giveCount].inventory = inventory; s_gives[s_giveCount].item = item; s_gives[s_giveCount].amount = amount; }
	++s_giveCount;
	*invalid = s_invalid;
	return s_txn;
}
uint32_t cons_game_use_info(FxEntity ped, uint32_t item) { (void)ped; (void)item; ++s_infoCalls; return s_info; }
uint32_t cons_game_use_tree(uint32_t item) { (void)item; ++s_treeCalls; return s_tree; }
uint32_t cons_game_have(uintptr_t inventory, uint32_t item) { (void)inventory; (void)item; ++s_haveCalls; return s_have; }

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static void rule(uint64_t handler, uint64_t value)
{
	fx_host_rule_handler[fx_host_rules] = handler;
	memset(fx_host_rule_result[fx_host_rules], 0, 32);
	fx_host_rule_result[fx_host_rules][0] = value;
	++fx_host_rules;
}
static int calls_to(uint64_t handler)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; ++i) n += fx_host_calls[i].handler == handler;
	return n;
}
static const FxHostCall* nth(uint64_t handler, int index)
{
	for (int i = 0; i < fx_host_count; ++i)
		if (fx_host_calls[i].handler == handler && index-- == 0) return &fx_host_calls[i];
	return 0;
}
static void ticks(int n) { while (n-- > 0) consumables_effects_tick(); }
static void fresh(void)
{
	fx_host_reset();
	g_consAmount = 1; g_consSpawnTo = 0; g_consHand = 0;
	s_inventory = 0x7000aa00; s_registry = 1; s_txn = 0x1234; s_invalid = 0xffffffffu;
	s_info = 0x51; s_tree = 0x77; s_have = 2;
	s_giveCount = s_infoCalls = s_treeCalls = s_haveCalls = 0;
	g_seenUses = 0; g_ammoMax = 0;
	/* let a hand use left over from an earlier scenario run out, then forget what it called */
	ticks(64);
	fx_host_reset();
	s_giveCount = s_infoCalls = s_treeCalls = s_haveCalls = 0;
	g_seenUses = 0;
}

static void t_tables(void)
{
	printf("items");
	for (int i = 0; i < CONS_ITEM_COUNT; ++i) printf(" %08x", kConsumableItems[i]);
	printf("\nweapons");
	for (int i = 0; i < CONS_REFILL_WEAPONS; ++i) printf(" %08x:%02x", kConsRefillWeapons[i].hash, kConsRefillWeapons[i].flags);
	printf("\nkinds");
	for (int i = 0; i < CONS_ITEM_COUNT; ++i) printf(" %d", cons_item_kind(kConsumableItems[i]));
	printf("\n");
}

static int rejected;
static void sound_hash(uint32_t hash) { CHECK(hash == 0x45021b6f); ++rejected; }
static void select_row(int g_page, const MenuItem* item)
{
	switch (item->action) {
#include "consumables_pad.inc"
	default: CHECK(0);
	}
}

static void t_rows(void)
{
	const MenuItem* tables[] = {kConsFood, kConsDrinks, kConsMedical, kConsOther};
	const int sizes[] = {22, 37, 8, 9};
	int index = 0;
	for (int p = 0; p < 4; ++p) {
		for (int n = 0; n < sizes[p]; ++n, ++index) {
			fresh();
			const MenuItem* row = &tables[p][n];
			int page = kConsumables[3 + p].page;
			CHECK(page == 80 + p && row->type == 0 && row->action == 61 && row->arg == index);
			rejected = 0;
			select_row(79, row);                  /* settings page cannot give items */
			select_row(80 + (p + 1) % 4, row);    /* wrong category */
			CHECK(rejected == 2 && !g_consReq);
			g_consAmount = 10; g_consHand = 2;
			select_row(page, row);
			CHECK(rejected == 2 && g_consReq == 10 && !s_giveCount);
			g_consAmount = 1; g_consHand = 0;
			select_row(80, &kConsFood[0]);        /* cannot replace an accepted give */
			CHECK(rejected == 3 && g_consReq == 10);
			rule(N_CAN, 1); rule(N_START, 1); rule(N_ARM_GET, 0x42c80000);
			rule(N_HAS, 1); rule(N_AMMO_ITEM, 0xabcdef01); g_ammoMax = 25;
			ticks(1);
			CHECK(!g_consReq && s_giveCount == 1 && s_gives[0].item == kConsumableItems[index]);
			CHECK(s_gives[0].amount == 10 && s_gives[0].inventory == s_inventory);
			ticks(10);
			CHECK(g_seenUses == 0);
			ticks(1);
			if (index == 12 || index == 74 || (index >= 31 && index <= 36)) {
				CHECK(!fx_host_count && g_consFx.status == CONS_FX_GIVEN); /* no prop claim */
			} else if (index >= 66 && index <= 68) {
				CHECK(g_consFx.status == CONS_FX_REFILLED);
				CHECK(calls_to(index == 66 ? N_ARM_SET : N_SET_COUNT) == (index == 66 ? 6 : index == 67 ? 56 : 4));
			} else {
				CHECK(g_seenUses == 2 && calls_to(N_START) == 1 && g_consFx.status == CONS_FX_USE_STARTED);
				CHECK(g_seenUse[1].item == kConsumableItems[index] && g_seenUse[1].hand == 2);
			}
			int count = fx_host_count;
			ticks(30);
			CHECK(s_giveCount == 1 && fx_host_count == count);
			if (failures) { printf("arg %d\n", index); return; }
		}
	}
	printf("tested %d\n", index);
}

static void t_rejects(void)
{
	fresh();
	CHECK(consumables_effects_action(78, 61, 0) == 0);
	CHECK(consumables_effects_action(84, 61, 0) == 0);
	CHECK(consumables_effects_action(80, 60, 0) == 0);
	CHECK(consumables_effects_action(80, 61, -1) == 0);
	CHECK(consumables_effects_action(80, 61, 76) == 0);
	ticks(30);
	CHECK(s_giveCount == 0);
	CHECK(fx_host_count == 0);
	CHECK(g_consReq == 0);
}

static void t_give_and_use(void)
{
	fresh();
	g_consAmount = 3; g_consHand = 2;
	CHECK(consumables_effects_action(80, 61, 17) == 1); /* Apple */
	CHECK(g_consFx.status == CONS_FX_QUEUED);
	CHECK(s_giveCount == 0 && fx_host_count == 0);   /* nothing touches the game outside the tick */
	ticks(1);
	CHECK(s_giveCount == 1);
	CHECK(s_gives[0].inventory == 0x7000aa00 && s_gives[0].item == 0xf7680b7a && s_gives[0].amount == 3);
	CHECK(g_consFx.status == CONS_FX_GIVEN && g_consFx.txn == 0x1234 && g_consFx.kind == CONS_KIND_USE);
	CHECK(g_consFx.index == 17 && g_consFx.item == 0xf7680b7a && g_consFx.amount == 3);
	CHECK(fx_host_ok == 1 && fx_host_fail == 0);
	CHECK(g_consReq == 0);
	CHECK(fx_host_count == 0);
	ticks(10);
	CHECK(fx_host_count == 0);                        /* v0.6 waits 11 frames before the hand use */
	rule(N_CAN, 1); rule(N_START, 1);
	ticks(1);
	CHECK(fx_host_count == 3);
	const FxHostCall* c = &fx_host_calls[0];
	CHECK(c->handler == N_BUSY && c->slots == 3 && c->args[0] == 0x1111 && c->args[1] == 0x2222 && c->args[2] == 1);
	c = &fx_host_calls[1];
	CHECK(c->handler == N_CAN && c->slots == 3 && c->args[0] == 0x1111 && c->args[1] == 0x2222 && c->args[2] != 0);
	uint64_t block = c->args[2];
	c = &fx_host_calls[2];
	CHECK(c->handler == N_START && c->slots == 3 && c->args[0] == 0x1111 && c->args[1] == 0x2222 && c->args[2] == block);
	CHECK(g_seenUses == 2);
	const ConsUseRequest* u = &g_seenUse[0];
	uint8_t want[0x60];
	memset(want, 0, sizeof want);
	memcpy(want + 0x00, &(uint32_t){0xf7680b7a}, 4);
	memcpy(want + 0x04, &(uint32_t){0x51}, 4);
	memcpy(want + 0x08, &(uint32_t){0xffffffffu}, 4);
	memcpy(want + 0x28, &(float){-1.0f}, 4);
	memcpy(want + 0x2c, &(float){-1.0f}, 4);
	memcpy(want + 0x34, &(uint32_t){2}, 4);
	CHECK(memcmp(u, want, sizeof want) == 0);
	CHECK(memcmp(&g_seenUse[1], want, sizeof want) == 0);
	CHECK(s_infoCalls == 1 && s_treeCalls == 0);      /* the tree is only looked up when info is 0 */
	CHECK(g_consFx.status == CONS_FX_USE_STARTED);
	CHECK(fx_host_ok == 1 && fx_host_fail == 0);
	ticks(40);
	CHECK(fx_host_count == 3 && s_giveCount == 1);    /* one request, one give, one use */
}

static void t_use_tree_fallback_and_no_anim(void)
{
	fresh();
	s_info = 0; s_tree = 0x208050a0;
	CHECK(consumables_effects_action(80, 61, 0) == 1);
	rule(N_CAN, 1); rule(N_START, 0);
	ticks(12);
	CHECK(s_treeCalls == 1);
	CHECK(g_seenUses == 2 && g_seenUse[0].info == 0 && g_seenUse[0].tree == 0x208050a0);
	CHECK(calls_to(N_START) == 1);
	CHECK(g_consFx.status == CONS_FX_USE_NO_ANIM_HAVE);
	CHECK(fx_host_ok == 1 && fx_host_fail == 1);

	fresh();
	s_info = 0; s_tree = 0; s_have = 0;
	CHECK(consumables_effects_action(81, 61, 22) == 1);
	rule(N_CAN, 1);
	ticks(12);
	CHECK(calls_to(N_CAN) == 1 && calls_to(N_START) == 0); /* no info and no tree: never started */
	CHECK(g_consFx.status == CONS_FX_USE_NO_ANIM);
	CHECK(fx_host_fail == 1);

	fresh();
	CHECK(consumables_effects_action(81, 61, 22) == 1);
	ticks(12);                                        /* CAN_USE answers 0 */
	CHECK(calls_to(N_CAN) == 1 && calls_to(N_START) == 0);
	CHECK(g_consFx.status == CONS_FX_USE_NO_ANIM_HAVE);
}

static void t_busy_is_bounded(void)
{
	fresh();
	CHECK(consumables_effects_action(80, 61, 17) == 1);
	rule(N_BUSY, 1);
	ticks(400);
	CHECK(calls_to(N_BUSY) == 4);                     /* three clears, then give up */
	CHECK(calls_to(N_CLEAR) == 3);
	CHECK(calls_to(N_CAN) == 0 && calls_to(N_START) == 0);
	const FxHostCall* c = nth(N_CLEAR, 0);
	CHECK(c && c->slots == 7 && c->args[0] == 0x1111 && c->args[1] == 0x2222);
	CHECK(c && c->args[2] == 0 && c->args[3] == 0 && c->args[4] == 1 && c->args[5] == 1 && c->args[6] == 0);
	CHECK(g_consFx.status == CONS_FX_USE_GAVE_UP);
	int before = fx_host_count;
	ticks(100);
	CHECK(fx_host_count == before);

	fresh();                                          /* busy once, then free */
	CHECK(consumables_effects_action(80, 61, 17) == 1);
	rule(N_BUSY, 1);
	ticks(12);
	CHECK(calls_to(N_BUSY) == 1 && calls_to(N_CLEAR) == 1 && g_consFx.status == CONS_FX_USE_BUSY);
	fx_host_rules = 0;
	rule(N_CAN, 1); rule(N_START, 1);
	ticks(20);
	CHECK(calls_to(N_BUSY) == 1);                     /* the retry waits for its stamp */
	ticks(1);
	CHECK(calls_to(N_BUSY) == 2 && calls_to(N_START) == 1 && g_consFx.status == CONS_FX_USE_STARTED);
}

static void t_failures(void)
{
	fresh();
	s_inventory = 0;
	CHECK(consumables_effects_action(80, 61, 1) == 1);
	ticks(30);
	CHECK(g_consFx.status == CONS_FX_NO_INVENTORY && s_giveCount == 0 && fx_host_fail == 1 && fx_host_count == 0);

	fresh();
	s_registry = 0;
	CHECK(consumables_effects_action(80, 61, 1) == 1);
	ticks(30);
	CHECK(g_consFx.status == CONS_FX_NOT_FOUND && s_giveCount == 0 && fx_host_fail == 1 && fx_host_count == 0);

	fresh();
	s_registry = -1;
	CHECK(consumables_effects_action(80, 61, 1) == 1);
	ticks(30);
	CHECK(g_consFx.status == CONS_FX_NOT_CONSUMABLE && s_giveCount == 0 && fx_host_fail == 1);

	fresh();
	FxEntity keep = fx_host_player;
	fx_host_player = (FxEntity){{0, 0}};
	CHECK(consumables_effects_action(80, 61, 1) == 1);
	ticks(30);
	CHECK(g_consFx.status == CONS_FX_NO_PLAYER && s_giveCount == 0 && fx_host_fail == 1 && fx_host_count == 0);
	fx_host_player = keep;
}

static void t_guards(void)
{
	fresh();
	g_consAmount = 11;
	CHECK(!consumables_effects_action(80, 61, 0));
	g_consAmount = 0;
	CHECK(!consumables_effects_action(80, 61, 0));
	g_consAmount = 1; g_consHand = -1;
	CHECK(!consumables_effects_action(80, 61, 0));
	g_consHand = 0; g_consSpawnTo = 2;
	CHECK(!consumables_effects_action(80, 61, 0) && !g_consReq);
	g_consSpawnTo = 0;
	/* A refused give must not launch hand use or refill equipment. */
	s_txn = s_invalid;
	for (int p = 0; p < 4; ++p) {
		int index = (int[]){17, 31, 66, 67}[p];
		CHECK(consumables_effects_action(80 + p, 61, index));
		ticks(15);
		CHECK(g_consFx.status == CONS_FX_REFUSED && !fx_host_count && !fx_host_ok);
	}
	CHECK(s_giveCount == 4 && fx_host_fail == 4);

	for (int change = 0; change < 3; ++change) {
		fresh();
		CHECK(consumables_effects_action(80, 61, 17));
		ticks(1);
		CHECK(!consumables_effects_action(81, 61, 22));
		if (change == 0) ++fx_host_player.slot[0];
		if (change == 1) ++fx_host_player.slot[1];
		if (change == 2) ++s_inventory;
		rule(N_BUSY, 1);
		ticks(100);
		CHECK(!fx_host_count && s_giveCount == 1 && g_consFx.status != CONS_FX_GIVEN);
		fx_host_player = (FxEntity){{0x1111, 0x2222}};
		CHECK(consumables_effects_action(80, 61, 12)); /* slot released */
		ticks(1);
		CHECK(g_consFx.status == CONS_FX_GIVEN);
	}
}

static void t_inventory_only(void)
{
	fresh();
	g_consAmount = 10;
	CHECK(consumables_effects_action(83, 61, 74) == 1); /* Pet Snacks */
	ticks(40);
	CHECK(s_giveCount == 1 && s_gives[0].item == 0x98c9086d && s_gives[0].amount == 10);
	CHECK(g_consFx.status == CONS_FX_GIVEN && g_consFx.kind == CONS_KIND_INVENTORY_ONLY);
	CHECK(fx_host_ok == 1 && fx_host_count == 0);     /* never held: no hand use */

	fresh();
	s_txn = 0xffffffffu;                              /* the game's invalid id */
	CHECK(consumables_effects_action(80, 61, 12) == 1); /* Belial Hot Sauce */
	ticks(40);
	CHECK(s_giveCount == 1 && g_consFx.status == CONS_FX_REFUSED && fx_host_fail == 1 && fx_host_ok == 0);
	CHECK(fx_host_count == 0);
}

static void t_sixpack(void)
{
	fresh();
	CHECK(consumables_effects_action(81, 61, 31) == 1);
	ticks(40);
	CHECK(s_giveCount == 1 && s_gives[0].item == 0xa97b9828);
	CHECK(g_consFx.kind == CONS_KIND_SIXPACK && g_consFx.status == CONS_FX_GIVEN);
	CHECK(fx_host_count == 0);                        /* the carried prop is not implemented: no natives */
}

static void t_armour(void)
{
	fresh();
	float full = 100.0f; uint32_t bits; memcpy(&bits, &full, 4);
	rule(N_ARM_GET, bits);
	CHECK(consumables_effects_action(82, 61, 66) == 1);
	ticks(1);
	CHECK(s_giveCount == 1 && s_gives[0].item == 0xa4d3299c);
	CHECK(calls_to(N_ARM_GET) == 6 && calls_to(N_ARM_SET) == 6 && fx_host_count == 12);
	for (int slot = 0; slot < 6; ++slot) {
		const FxHostCall* g = nth(N_ARM_GET, slot);
		const FxHostCall* s = nth(N_ARM_SET, slot);
		CHECK(g && g->slots == 3 && g->args[0] == 0x1111 && g->args[1] == 0x2222 && g->args[2] == (uint64_t)slot);
		CHECK(s && s->slots == 4 && s->args[0] == 0x1111 && s->args[1] == 0x2222 && s->args[2] == bits && s->args[3] == (uint64_t)slot);
	}
	CHECK(g_consFx.status == CONS_FX_REFILLED && g_consFx.count == 6 && fx_host_ok == 1);
	ticks(40);
	CHECK(fx_host_count == 12);                       /* no hand use for armour */

	fresh();                                          /* every slot reads 0.0: nothing to write */
	CHECK(consumables_effects_action(82, 61, 66) == 1);
	ticks(1);
	CHECK(calls_to(N_ARM_GET) == 6 && calls_to(N_ARM_SET) == 0);
	CHECK(g_consFx.status == CONS_FX_NOTHING_TO_REFILL && fx_host_fail == 1);

	fresh();                                          /* negative and NaN are not "greater than zero" */
	rule(N_ARM_GET, 0xbf800000u);
	CHECK(consumables_effects_action(82, 61, 66) == 1);
	ticks(1);
	CHECK(calls_to(N_ARM_SET) == 0);
	fresh();
	rule(N_ARM_GET, 0x7fc00000u);
	CHECK(consumables_effects_action(82, 61, 66) == 1);
	ticks(1);
	CHECK(calls_to(N_ARM_SET) == 0);
}

static void t_explosives(void)
{
	fresh();
	g_ammoMax = 25;
	rule(N_HAS, 1); rule(N_AMMO_ITEM, 0xabcdef01u);
	CHECK(consumables_effects_action(83, 61, 68) == 1);
	ticks(1);
	int want = 0;
	uint32_t first = 0;
	for (int i = 0; i < CONS_REFILL_WEAPONS; ++i)
		if (kConsRefillWeapons[i].flags & 2) { if (!want) first = kConsRefillWeapons[i].hash; ++want; }
	printf("explosive_weapons %d\n", want);
	CHECK(want > 0);
	CHECK(s_giveCount == 1 && s_gives[0].item == 0x083e46a4);
	CHECK(calls_to(N_HAS) == want && calls_to(N_AMMO_ITEM) == want && calls_to(N_AMMO_MAX) == want && calls_to(N_SET_COUNT) == want);
	const FxHostCall* c = nth(N_HAS, 0);
	CHECK(c && c->slots == 5 && c->args[0] == 0x1111 && c->args[1] == 0x2222 && c->args[2] == first && c->args[3] == 0 && c->args[4] == 0);
	c = nth(N_AMMO_ITEM, 0);
	CHECK(c && c->slots == 3 && c->args[0] == 0x1111 && c->args[1] == 0x2222 && c->args[2] == first);
	c = nth(N_AMMO_MAX, 0);
	CHECK(c && c->slots == 4 && c->args[0] == 0x1111 && c->args[1] == 0x2222 && c->args[2] != 0 && c->args[3] == first);
	c = nth(N_SET_COUNT, 0);
	CHECK(c && c->slots == 5 && c->args[0] == 0x1111 && c->args[1] == 0x2222 && c->args[2] == 0xabcdef01u && c->args[3] == 25 && c->args[4] == 0);
	CHECK(g_consFx.status == CONS_FX_REFILLED && g_consFx.count == want && fx_host_ok == 1);
}

static void t_ammo(void)
{
	fresh();                                          /* owned, but no ammo item / no maximum: nothing is set */
	rule(N_HAS, 1);
	CHECK(consumables_effects_action(83, 61, 67) == 1);
	ticks(1);
	int want = 0;
	for (int i = 0; i < CONS_REFILL_WEAPONS; ++i) want += (kConsRefillWeapons[i].flags & 0xe) == 8;
	printf("ammo_weapons %d\n", want);
	CHECK(s_giveCount == 1 && s_gives[0].item == 0xbfd0c5c4);
	CHECK(calls_to(N_HAS) == want && calls_to(N_AMMO_ITEM) == want && calls_to(N_AMMO_MAX) == want);
	CHECK(calls_to(N_SET_COUNT) == 0);
	CHECK(g_consFx.status == CONS_FX_NOTHING_TO_REFILL && !g_consFx.count && fx_host_fail == 1);

	fresh();                                          /* owns nothing */
	CHECK(consumables_effects_action(83, 61, 67) == 1);
	ticks(1);
	CHECK(calls_to(N_HAS) == want && calls_to(N_AMMO_ITEM) == 0 && calls_to(N_SET_COUNT) == 0);
	CHECK(g_consFx.status == CONS_FX_NOTHING_TO_REFILL && fx_host_fail == 1);
}

static void t_ground_stays_a_request(void)
{
	fresh();
	g_consSpawnTo = CONS_SPAWN_GROUND; g_consAmount = 4;
	CHECK(consumables_effects_action(80, 61, 5) == 0);
	CHECK(g_consFx.status == CONS_FX_GROUND);
	ticks(40);
	CHECK(s_giveCount == 0 && fx_host_count == 0);
	int32_t item = -1, amount = -1;
	CHECK(consumables_menu_take(&item, &amount) == 1 && item == 5 && amount == 4); /* still there for a spawner */
}

int main(int argc, char** argv)
{
	const char* name = argc > 1 ? argv[1] : "";
	static const struct { const char* name; void (*run)(void); } tests[] = {
	    {"tables", t_tables}, {"rows", t_rows}, {"rejects", t_rejects}, {"give_and_use", t_give_and_use},
	    {"use_tree", t_use_tree_fallback_and_no_anim}, {"busy", t_busy_is_bounded}, {"failures", t_failures},
	    {"guards", t_guards}, {"inventory_only", t_inventory_only}, {"sixpack", t_sixpack}, {"armour", t_armour},
	    {"explosives", t_explosives}, {"ammo", t_ammo}, {"ground", t_ground_stays_a_request}};
	for (unsigned i = 0; i < sizeof tests / sizeof tests[0]; ++i)
		if (!strcmp(tests[i].name, name)) { tests[i].run(); printf(failures ? "FAILED %d\n" : "ok\n", failures); return failures != 0; }
	printf("unknown test %s\n", name);
	return 2;
}
