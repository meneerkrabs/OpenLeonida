/* Host driver for src/bodyguard_more.c: a small fake game (vehicle pool, ped pool, script context, handle table) behind
 * fx_read32, fx_read64, fx_call, fx_entity_from_handle, the recording fx_host_stub.c behind fx_native. Prints "tag|field|..." lines
 * that tests/test_bodyguard_more.py compares against the v0.6 values. No game address is touched. */
#include <stdio.h>
#include <string.h>
#include "bodyguard_more.h"
#include "bodyguard_menu.h"
#include "bodyguard_effects.h"
#include "bodyguard_attack2.h"
#include "anim_effects.h"
#include "osk.h"
#include "globals.h"
#include "tables.h"
#include "weapon_effects.h"

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_ok, fx_host_fail, fx_host_rules;
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern FxEntity fx_host_player;
void fx_host_reset(void);
int bodyguard_more_convoy_add(FxEntity h, int owned);

BodyguardState g_bodyguard;
ModelState g_mdl;
int32_t g_frame;
int32_t g_bodyguardModel;

/* ---- fake memory: a flat heap plus a few global words ---- */
#define HEAP 0x20000000ull
#define HEAP_SZ 0x20000
static uint8_t heap[HEAP_SZ];
static struct { uint64_t addr, val; } glob[16];
static int nglob;
static int live[64];            /* object index -> alive */
static int fx_call_n;
static uint64_t fx_call_fn[64], fx_call_a0[64];

static void setg(uint64_t a, uint64_t v) { for (int i = 0; i < nglob; ++i) if (glob[i].addr == a) { glob[i].val = v; return; } glob[nglob].addr = a; glob[nglob++].val = v; }
static uint8_t* at(uintptr_t a, unsigned n) { return (a >= HEAP && a + n <= HEAP + HEAP_SZ) ? heap + (a - HEAP) : 0; }
static void w32(uint64_t a, uint32_t v) { memcpy(at(a, 4), &v, 4); }
static void w64(uint64_t a, uint64_t v) { memcpy(at(a, 8), &v, 8); }
static void wf(uint64_t a, float v) { memcpy(at(a, 4), &v, 4); }

uint64_t fx_read64(uintptr_t a) { for (int i = 0; i < nglob; ++i) if (glob[i].addr == a) return glob[i].val; uint64_t v = 0; uint8_t* p = at(a, 8); if (p) memcpy(&v, p, 8); return v; }
uint32_t fx_read32(uintptr_t a) { for (int i = 0; i < nglob; ++i) if (glob[i].addr == a) return (uint32_t)glob[i].val; uint32_t v = 0; uint8_t* p = at(a, 4); if (p) memcpy(&v, p, 4); return v; }
static int nwrites; static struct { uint64_t a; uint32_t v; } writes[32];
void fx_write32(uintptr_t a, uint32_t v) { if (nwrites < 32) { writes[nwrites].a = a; writes[nwrites++].v = v; } uint8_t* p = at(a, 4); if (p) memcpy(p, &v, 4); }
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; }

/* handles: {object address, 1}; the object lives while live[idx] */
#define OBJ(i) (HEAP + 0x1000ull + 0x200ull * (i))
static int obj_index(uint64_t o) { return (o >= OBJ(0) && o < OBJ(64) && !((o - OBJ(0)) % 0x200)) ? (int)((o - OBJ(0)) / 0x200) : -1; }
uintptr_t fx_entity_from_handle(const uint64_t* h)
{
	if (!h || h[1] != 1) return 0;
	int i = obj_index(h[0]);
	return i >= 0 && live[i] ? (uintptr_t)h[0] : 0;
}
static FxEntity H(int i) { return (FxEntity){{OBJ(i), 1}}; }

static uint64_t pending_inv, layout_ptr, seats_ptr;
uint64_t fx_call(uintptr_t fn, const uint64_t* a, int n)
{
	if (fx_call_n < 64) { fx_call_fn[fx_call_n] = fn; fx_call_a0[fx_call_n] = n ? a[0] : 0; ++fx_call_n; }
	switch (fn) {
	case 0xc962f0: { /* object -> handle: {obj, &out, flag} */
		FxEntity* out = (FxEntity*)(uintptr_t)a[1];
		*out = (FxEntity){{a[0], 1}};
		return 0;
	}
	case 0x422430: return layout_ptr;               /* vehicle id -> layout */
	case 0x4029d0: return seats_ptr;                /* vehicle id -> seat array */
	case 0x4226d0: case 0x897140: return 1;         /* FUN_0015c049 */
	case 0x1edff60: return pending_inv;             /* guard inventory */
	case 0x2cca6b0: return 0;
	default: return 0;
	}
}

/* ---- seams of the real build ---- */
static int room = 1, group_ready = 1, spawn_req = 1, spawn_take_n, effects_busy, ba2busy;
static FxEntity spawned = {{0, 0}};
static int spawn_model = -1, removed_n; static FxEntity removed[8];
int ol_bodyguard_group_ready(void) { return group_ready; }
int ol_bodyguard_task_room(void) { return room; }
int ol_bodyguard_ped_remove(FxEntity p) { if (removed_n < 8) removed[removed_n++] = p; return 1; }
int ol_model_spawn_request(int m) { spawn_model = m; return spawn_req; }
int ol_model_spawn_take(FxEntity* out) { if (!spawn_take_n) return 0; *out = spawned; return 1; }
int bodyguard_effects_busy(void) { return effects_busy; }
int ba2_busy(void) { return ba2busy; }
static char play_dict[64], play_clip[64]; static int play_calls, play_loop; static FxEntity play_ped;
int anim_effects_play(FxEntity t, const char* d, const char* c, int loop) { ++play_calls; play_ped = t; play_loop = loop; strcpy(play_dict, d); strcpy(play_clip, c); return 1; }
int anim_clip_resolve(uint32_t dict, uint32_t* clip) { (void)dict; if (!*clip) *clip = 0x44e21c90u; return 1; }
static int osk_opens, osk_state = 1, osk_result; static const char* osk_text = ""; static char osk_title[64];
int ol_osk_open(const char* t, const char* d) { (void)d; ++osk_opens; strcpy(osk_title, t); return 1; }
int ol_osk_poll(char* out, unsigned cap) { (void)cap; if (osk_result == 1) strcpy(out, osk_text); return osk_result; }
int32_t ol_osk_state_value(void) { return osk_state; }
int anim_effects_active(void) { return 0; }

/* ---- output ---- */
static void trace(const char* tag)
{
	for (int i = 0; i < fx_host_count; ++i) {
		FxHostCall* c = &fx_host_calls[i];
		printf("%s|%llx|%d", tag, (unsigned long long)c->handler, c->slots);
		for (int k = 0; k < c->slots && k < 12; ++k) printf("|%llx", (unsigned long long)c->args[k]); /* the stub records 12 slots */
		printf("\n");
	}
}
static void reset(void)
{
	fx_host_reset();
	bodyguard_more_reset();
	memset(heap, 0, sizeof heap);
	nglob = 0; memset(live, 0, sizeof live); fx_call_n = 0; nwrites = 0; removed_n = 0;
	memset(&g_bodyguard, 0, sizeof g_bodyguard);
	memset(&g_mdl, 0, sizeof g_mdl);
	room = group_ready = spawn_req = 1; spawn_take_n = 0; effects_busy = ba2busy = 0;
	osk_state = 1; osk_result = 0; osk_opens = 0; play_calls = 0; g_frame = 1000;
	fx_host_player = (FxEntity){{0x1111, 0x2222}};
}
static void rule(uint64_t handler, uint64_t r0, uint64_t r1)
{
	fx_host_rule_handler[fx_host_rules] = handler;
	fx_host_rule_result[fx_host_rules][0] = r0; fx_host_rule_result[fx_host_rules][1] = r1;
	fx_host_rule_result[fx_host_rules][2] = fx_host_rule_result[fx_host_rules][3] = 0;
	++fx_host_rules;
}
static void sounds(const char* tag) { printf("%s|ok=%d|fail=%d\n", tag, fx_host_ok, fx_host_fail); }

/* ---- fake vehicle pool: object i, free seats, class from a kVeh row ---- */
static int veh_row_ground(void)
{
	for (int i = 0; i < 327; ++i) if (bm_vehicle_class((uint64_t)kVeh[i].u_00 | ((uint64_t)kVeh[i].u_04 << 32)) == 2) return i;
	return -1;
}
static void make_vehicle(int idx, float x, float y, int row, int seat0_taken)
{
	uint64_t o = OBJ(idx);
	live[idx] = 1;
	w32(o + 0x30, 2);
	w64(o + 0x38, HEAP + 0x18000);
	w32(o + 0x9c, 0x100 + idx);
	w32(o + 0xe8, 0);
	uint64_t info = HEAP + 0x10000 + 0x100ull * idx;
	w64(o + 0x20, info);
	w64(info + 0x60, (uint64_t)kVeh[row].u_00 | ((uint64_t)kVeh[row].u_04 << 32));
	wf(o + 0x70, x); wf(o + 0x74, y); w32(o + 0x7c, 0);
	(void)seat0_taken;
}

static void scenario_pure(void)
{
	printf("joaat|%x|%x\n", bm_joaat_raw(0, "Dict"), bm_joaat_final(bm_joaat_raw(0, "dict")));
	char t1[] = "mini@ tennis  swing", t2[] = "nospace", t3[] = "dict   ", t4[] = "a    b";
	const char *d, *c;
	printf("split|%d", bm_split_dict_clip(t1, &d, &c)); printf("|%s|%s\n", d, c);
	printf("split|%d\n", bm_split_dict_clip(t2, &d, &c));
	printf("split|%d\n", bm_split_dict_clip(t3, &d, &c));
	printf("split|%d", bm_split_dict_clip(t4, &d, &c)); printf("|%s|%s\n", d, c);
	printf("weapon|%d|%d|%d\n", bm_weapon_find("Tennis Racket"), bm_weapon_find("TENNIS RACKET"), bm_weapon_find("no such gun"));
	printf("ammo|%x|%x\n", bm_grant_ammo(100), bm_grant_ammo(111));
	FxEntity p = {{1, 2}}, v = {{3, 4}}, q = {{5, 6}};
	uint64_t a[14]; uintptr_t h = 0;
	int n = bm_chauffeur_task(p, v, 1, 1, 2.0f, 3.0f, 4.0f, a, &h);
	printf("chauf|%llx|%d", (unsigned long long)h, n); for (int i = 0; i < n; ++i) printf("|%llx", (unsigned long long)a[i]); printf("\n");
	n = bm_chauffeur_task(p, v, 7, 0, 0, 0, 0, a, &h);
	printf("chauf|%llx|%d", (unsigned long long)h, n); for (int i = 0; i < n; ++i) printf("|%llx", (unsigned long long)a[i]); printf("\n");
	n = bm_pet_task(p, q, a);
	printf("pettask|%d", n); for (int i = 0; i < n; ++i) printf("|%llx", (unsigned long long)a[i]); printf("\n");
	uint32_t st = 0;
	printf("tennis|%d", bm_tennis_step(0, 500, &st, 0, 0)); printf("|%u", st);
	printf("|%d", bm_tennis_step(0, 560, &st, 0, 0)); printf("|%u", st);
	printf("|%d", bm_tennis_step(0, 700, &st, 0, 0)); printf("|%u", st);
	st = 501; printf("|%d", bm_tennis_step(0, 640, &st, 1, 0)); printf("|%u", st);
	printf("|%d", bm_tennis_step(1, 0, &st, 0, 0)); printf("|%d\n", bm_tennis_step(1, 0, &st, 0, 2));
}

static void scenario_convoy(void)
{
	reset();
	int row = veh_row_ground();
	uint64_t pool = HEAP + 0x4000;
	setg(0xdc27180, pool);
	w64(pool, OBJ(0)); w32(pool + 8, 0x200); w32(pool + 0xc, 4); w32(pool + 0x10, 3); w64(pool + 0x20, HEAP + 0x4100);
	for (int i = 0; i < 4; ++i) w32(HEAP + 0x4100 + 4 * i, 0x1ffff);
	/* layout: +0x670 -> seats struct, +0x83c byte1 = seat count 2; seat array 0x84.. all 0x1ffff */
	layout_ptr = HEAP + 0x5000; seats_ptr = HEAP + 0x6000;
	w64(layout_ptr + 0x670, HEAP + 0x8000); w32(HEAP + 0x8000 + 0x83c, 2u << 8);
	for (int i = 0; i < 16; ++i) w32(seats_ptr + 0x84 + 4 * i, 0x1ffff);
	make_vehicle(0, 12.0f, 21.0f, row, 0);   /* 5.0 away: the pick */
	make_vehicle(1, 40.0f, 20.0f, row, 0);   /* 900 away: in range, farther */
	make_vehicle(2, 300.0f, 20.0f, row, 0);  /* too far */
	w32(pool + 0xc, 3);
	for (int i = 0; i < 3; ++i) w32(HEAP + 0x4100 + 4 * i, 0x1ffffu);
	printf("nearest|%d", bodyguard_more_action(BODYGUARD_CONVOY_PAGE, 74, 1));
	FxEntity h = {{0}}; int owned = 0, rel = 0; uint32_t st = 0;
	/* Read output slots and counters only after the call that updates them. */
	int found = bodyguard_more_convoy_slot(0, &h, &owned, &rel, &st);
	printf("|%d|%llx|%d|%d|%d|%s\n", found, (unsigned long long)h.slot[0], owned, rel, bodyguard_more_convoy_count(), bodyguard_more_message());
	sounds("nearest_sound");
	int again = bodyguard_more_action(BODYGUARD_CONVOY_PAGE, 74, 1);
	printf("nearest_again|%d|%d|%s\n", again, bodyguard_more_convoy_count(), bodyguard_more_message());
	trace("nearest_trace");
	/* add my car */
	rule(0x719f040, OBJ(2), 1);
	int mine = bodyguard_more_action(BODYGUARD_CONVOY_PAGE, 74, 2);
	printf("mine|%d|%d|%s\n", mine, bodyguard_more_convoy_count(), bodyguard_more_message());
	/* full + duplicate through the FUN_0016b7b8 transcription */
	int duplicate = bodyguard_more_convoy_add(H(2), 0);
	int owned_duplicate = bodyguard_more_convoy_add(H(1), 1);
	/* three listed; five more fill the v0.7.1 limit of eight, the ninth is refused */
	int filled = 0;
	for (int i = 8; i < 13; ++i) { live[i] = 1; filled += bodyguard_more_convoy_add(H(i), 0); }
	printf("filled|%d|%d\n", filled, bodyguard_more_convoy_count());
	int extra = bodyguard_more_convoy_add(H(5), 0);
	printf("add|%d|%d|%d\n", duplicate, owned_duplicate, extra);
	live[5] = 1; live[1] = 1;
	int full = bodyguard_more_convoy_add(H(5), 0);
	printf("add_full|%d|%d\n", full, bodyguard_more_convoy_count());
	/* remove: marks release + stamp, upkeep clears unowned, deletes owned with empty seats */
	fx_host_count = 0; fx_call_n = 0;
	printf("remove|%d", bodyguard_more_action(BODYGUARD_CONVOY_PAGE, 74, 3));
	for (int i = 0; i < 8; ++i) { bodyguard_more_convoy_slot(i, &h, &owned, &rel, &st); printf("|%d,%d,%u", owned, rel, st); }
	printf("\n");
	live[2] = 1;
	bodyguard_more_tick();
	printf("after_tick|%d", bodyguard_more_convoy_count());
	for (int i = 0; i < fx_call_n; ++i) if (fx_call_fn[i] == 0x2cca6b0) printf("|del=%llx", (unsigned long long)fx_call_a0[i]);
	printf("\n");
	sounds("remove_sound");
	/* an owned car with empty seats is deleted after Remove, one the player sits in is only released */
	bodyguard_more_reset();
	make_vehicle(4, 0, 0, veh_row_ground(), 0); make_vehicle(6, 0, 0, veh_row_ground(), 0);
	bodyguard_more_convoy_add(H(4), 1);
	bodyguard_more_convoy_add(H(6), 1);
	fx_call_n = 0; fx_host_count = 0;
	bodyguard_more_action(BODYGUARD_CONVOY_PAGE, 74, 3);
	rule(0x6eeeb50, OBJ(6), 1);
	bodyguard_more_tick();
	printf("owned_del|count=%d", bodyguard_more_convoy_count());
	for (int i = 0; i < fx_call_n; ++i) if (fx_call_fn[i] == 0x2cca6b0) printf("|del=%llx", (unsigned long long)fx_call_a0[i]);
	printf("\n");
	/* pad-thread path: post then tick */
	bodyguard_more_reset(); fx_host_rules = 0;
	live[4] = 1; bodyguard_more_convoy_add(H(4), 0);
	int posted = bodyguard_more_post(BODYGUARD_CONVOY_PAGE, 74, 3);
	int other_action = bodyguard_more_post(BODYGUARD_CONVOY_PAGE, 74, 4);
	int other_page = bodyguard_more_post(70, 74, 3);
	printf("post|%d|%d|%d\n", posted, other_action, other_page);
	bodyguard_more_tick();
	bodyguard_more_convoy_slot(0, &h, &owned, &rel, &st);
	printf("post_tick|rel=%d|stamp=%u|count=%d\n", rel, st, bodyguard_more_convoy_count());
}

static void scenario_pet(void)
{
	reset();
	for (int pet = 0; pet < 3; ++pet) {
		bodyguard_more_reset();
		g_bodyguard.pet = pet;
		live[7] = 1;
		spawned = H(7); spawn_take_n = 1;
		rule(0x6f5b4f0, 1, 0);
		fx_host_count = 0;
		int accepted = bodyguard_more_action(BODYGUARD_OTHER_PEDS_PAGE, 58, 2061);
		printf("pet|%d|%d", accepted, bodyguard_more_busy());
		bodyguard_more_tick(); bodyguard_more_tick();
		printf("|model=%d|pets=%d|busy=%d\n", spawn_model, bodyguard_more_pets(), bodyguard_more_busy());
		if (pet == 0) trace("pet_trace");
		fx_host_rules = 0;
	}
	/* busy elsewhere */
	bodyguard_more_reset(); effects_busy = 1; fx_host_fail = 0;
	int busy = bodyguard_more_action(BODYGUARD_OTHER_PEDS_PAGE, 58, 2061);
	printf("pet_busy|%d|%d\n", busy, fx_host_fail);
	effects_busy = 0;
	/* delete spawned removes the pet; dismiss does not */
	bodyguard_more_reset(); live[7] = 1; spawned = H(7); spawn_take_n = 1; rule(0x6f5b4f0, 1, 0);
	bodyguard_more_action(BODYGUARD_OTHER_PEDS_PAGE, 58, 2061); bodyguard_more_tick(); bodyguard_more_tick();
	int dismissed = bodyguard_more_action(BODYGUARD_OTHER_PEDS_PAGE, 58, 2063);
	printf("dismiss|%d|pets=%d\n", dismissed, bodyguard_more_pets());
	int deleted = bodyguard_more_delete_spawned();
	printf("delete|%d|pets=%d|removed=%d|%llx\n", deleted, bodyguard_more_pets(), removed_n, (unsigned long long)removed[0].slot[0]);
	/* chauffeur stays inert */
	bodyguard_more_reset(); fx_host_fail = 0; fx_host_count = 0;
	int chauffeur = bodyguard_more_action(BODYGUARD_OTHER_PEDS_PAGE, 58, 2062);
	printf("chauffeur|%d|fail=%d|natives=%d|blocker=%d\n", chauffeur, fx_host_fail, fx_host_count,
	       bodyguard_more_blocker(BODYGUARD_OTHER_PEDS_PAGE, 58, 2062) != 0);
}

static void scenario_typed(void)
{
	reset();
	/* Type facial animation */
	osk_text = "  dict clip  "; osk_result = 1; osk_state = 1;
	rule(0x70d1830, 1, 0); rule(0x70d1940, 1, 0);
	int face = bodyguard_more_action(BODYGUARD_ANIMATIONS_PAGE, 53, 4);
	printf("face|%d|%s|busy=%d\n", face, osk_title, bodyguard_more_keyboard_busy());
	bodyguard_more_tick();
	bodyguard_more_tick();
	trace("face_trace");
	/* Play on != Me refuses, Sync != Off refuses the body animation */
	reset(); osk_text = "dict clip"; osk_result = 1;
	g_bodyguard.play_on = 1;
	bodyguard_more_action(BODYGUARD_ANIMATIONS_PAGE, 53, 3); bodyguard_more_tick();
	printf("anim_playon|plays=%d|fail=%d\n", play_calls, fx_host_fail);
	reset(); osk_text = "mini@tennis base"; osk_result = 1; g_bodyguard.loop = 1;
	bodyguard_more_action(BODYGUARD_ANIMATIONS_PAGE, 53, 3);
	printf("anim_title|%s\n", osk_title);
	bodyguard_more_tick();
	printf("anim|plays=%d|%s|%s|loop=%d|ped=%llx\n", play_calls, play_dict, play_clip, play_loop, (unsigned long long)play_ped.slot[0]);
	/* no clip: refused */
	reset(); osk_text = "justadict"; osk_result = 1;
	bodyguard_more_action(BODYGUARD_ANIMATIONS_PAGE, 53, 3); bodyguard_more_tick();
	printf("anim_noclip|plays=%d|fail=%d\n", play_calls, fx_host_fail);
	/* dialog already open elsewhere */
	reset(); osk_state = 0;
	int busy = bodyguard_more_action(BODYGUARD_ANIMATIONS_PAGE, 53, 3);
	printf("osk_busy|%d|opens=%d|fail=%d\n", busy, osk_opens, fx_host_fail);
	/* cancel: no sound */
	reset(); osk_result = -1;
	bodyguard_more_action(BODYGUARD_ANIMATIONS_PAGE, 53, 3); bodyguard_more_tick();
	printf("osk_cancel|ok=%d|fail=%d|busy=%d\n", fx_host_ok, fx_host_fail, bodyguard_more_keyboard_busy());
}

static int guards_list(FxEntity* out, int max) { if (max < 1) return 0; out[0] = H(9); return 1; }

static void scenario_guard_weapon(void)
{
	reset();
	int unbound = bodyguard_more_action(BODYGUARD_MENU_PAGE, 53, 6);
	printf("gw_unbound|%d|%d\n", unbound, bodyguard_more_blocker(BODYGUARD_MENU_PAGE, 53, 6) != 0);
	bodyguard_more_bind_guards(guards_list);
	live[9] = 1; w32(OBJ(9) + 0x9c, 0x109);
	pending_inv = HEAP + 0x7000; w64(pending_inv + 0x18, HEAP + 0x7100);
	uint64_t arr = HEAP + 0x9000, holder = HEAP + 0x9100, ctx = HEAP + 0x9200;
	setg(0xc71ee78, arr); setg(0xc71ee80, 1);
	w32(arr + 0x10 - 0x10, 0x8171d92); w32(arr + 0x10, 1); w64(arr + 0x10 - 8, holder); w64(holder, ctx); w64(ctx, 0xa72fa80ull);
	for (int i = 0; i < 5; ++i) w32(ctx + 0x18 + 4 * i, 0xa0 + i);
	osk_text = " tennis racket "; osk_result = 1;
	fx_host_fail = 0;
	rule(0x71791b0, 1, 0);
	int weapon = bodyguard_more_action(BODYGUARD_MENU_PAGE, 53, 6);
	printf("gw|%d|%s\n", weapon, osk_title);
	bodyguard_more_tick();
	for (int i = 0; i < nwrites; ++i) printf("gw_write|%llx|%x\n", (unsigned long long)(writes[i].a - ctx), writes[i].v);
	trace("gw_trace");
	sounds("gw_sound");
	/* unknown name: tone 6, no give */
	reset(); bodyguard_more_bind_guards(guards_list); osk_text = "zzzz"; osk_result = 1; fx_host_count = 0;
	bodyguard_more_action(BODYGUARD_MENU_PAGE, 53, 6); bodyguard_more_tick();
	printf("gw_nomatch|natives=%d|fail=%d\n", fx_host_count, fx_host_fail);
}

static void scenario_animal(void)
{
	reset();
	uint64_t pool = HEAP + 0x4000;
	setg(0xe0ece80, pool); setg(0xb4f6398, HEAP + 0x3000);
	w64(pool, OBJ(0)); w32(pool + 8, 0x200); w32(pool + 0xc, 4); w64(pool + 0x20, HEAP + 0x4100);
	for (int i = 0; i < 4; ++i) w32(HEAP + 0x4100 + 4 * i, 0x1ffffu);
	live[0] = 1; w32(OBJ(0) + 0x30, 3);                           /* the player */
	fx_host_player = H(0);
	for (int i = 1; i < 4; ++i) {
		uint64_t o = OBJ(i);
		live[i] = 1; w32(o + 0x30, 3); w64(o + 0x38, HEAP + 0x18000); w32(o + 0x9c, i); w32(o + 0xe8, 0);
		w64(o + 0x20, HEAP + 0x12000 + 0x400ull * i);
		w32(HEAP + 0x12000 + 0x400ull * i + 0x264, i == 3 ? 0xf6a70676u : 0x11111111u); /* ped 3 is a human */
		wf(o + 0x70, 10.0f + 3.0f * i); wf(o + 0x74, 20.0f); w32(o + 0x7c, 0);
		w32(HEAP + 0x3000 + i, 0);                                 /* state byte 0 = alive */
	}
	wf(OBJ(2) + 0x70, 11.0f);                                      /* ped 2 is the nearest animal (1 m), ped 1 is 3 m */
	rule(0x707c7a0, 1, 0);
	g_mdl.saved_ped_id[0] = g_mdl.saved_ped_id[1] = 0;
	int animal = bodyguard_more_action(BODYGUARD_PLAYER_ACTIONS_PAGE, 58, 2065);
	printf("animal|%d|%s\n", animal, bodyguard_more_message());
	trace("animal_trace");
	printf("animal_state|saved=%llx|prev=%llx|body=%d\n", (unsigned long long)g_mdl.saved_ped_id[0], (unsigned long long)g_mdl.previous_ped_id[0], bodyguard_more_animal_body());
	sounds("animal_sound");
	/* no animal in range */
	reset();
	setg(0xe0ece80, pool); setg(0xb4f6398, HEAP + 0x3000);
	w64(pool, OBJ(0)); w32(pool + 8, 0x200); w32(pool + 0xc, 1); w64(pool + 0x20, HEAP + 0x4100); w32(HEAP + 0x4100, 0x1ffffu);
	live[0] = 1; w32(OBJ(0) + 0x30, 3); fx_host_player = H(0);
	fx_host_count = 0;
	int missing = bodyguard_more_action(BODYGUARD_PLAYER_ACTIONS_PAGE, 58, 2065);
	printf("animal_none|%d|%s|natives=%d\n", missing, bodyguard_more_message(), fx_host_count);
}

static void scenario_tennis(void)
{
	reset();
	/* no racket: first press asks, second press inside the window is the (inert) grant path */
	rule(0x71791b0, 0, 0);
	int first = bodyguard_more_action(BODYGUARD_PLAYER_ACTIONS_PAGE, 58, 2067);
	printf("tennis1|%d|%s\n", first, bodyguard_more_message());
	g_frame += 10;
	int second = bodyguard_more_action(BODYGUARD_PLAYER_ACTIONS_PAGE, 58, 2067);
	printf("tennis2|%d|natives=%d|fail=%d\n", second, fx_host_count, fx_host_fail);
	printf("tennis_blocker|%d\n", bodyguard_more_blocker(BODYGUARD_PLAYER_ACTIONS_PAGE, 58, 2067) != 0);
	/* racket held: Play on != Me gives the message, Me plays the swing dictionary */
	reset(); rule(0x71791b0, 1, 0); rule(0x70d1830, 1, 0); rule(0x70d1940, 1, 0);
	g_bodyguard.play_on = 3;
	int play_on = bodyguard_more_action(BODYGUARD_PLAYER_ACTIONS_PAGE, 58, 2067);
	printf("tennis_playon|%d|%s\n", play_on, bodyguard_more_message());
	g_bodyguard.play_on = 0; g_bodyguard.loop = 0; fx_host_count = 0;
	printf("tennis_swing|%d\n", bodyguard_more_action(BODYGUARD_PLAYER_ACTIONS_PAGE, 58, 2067));
	bodyguard_more_tick();
	for (int i = 0; i < fx_host_count; ++i) {
		if (fx_host_calls[i].handler != 0x713e140) continue;
		const uint8_t* b = (const uint8_t*)(uintptr_t)fx_host_calls[i].args[2];
		uint32_t w[0x98 / 4]; memcpy(w, b, sizeof w);
		printf("tennis_block");
		for (unsigned k = 0; k < sizeof w / 4; ++k) printf("|%x", w[k]);
		printf("\n");
		fx_host_calls[i].args[2] = 0;
	}
	trace("tennis_trace");
}

static void scenario_support(void)
{
	printf("support|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d\n",
	       bodyguard_more_supported(69, 74, 1), bodyguard_more_supported(69, 74, 2), bodyguard_more_supported(69, 74, 3),
	       bodyguard_more_supported(71, 58, 2061), bodyguard_more_supported(71, 58, 2062), bodyguard_more_supported(71, 58, 2063),
	       bodyguard_more_supported(67, 53, 3), bodyguard_more_supported(67, 53, 4), bodyguard_more_supported(72, 58, 2065),
	       bodyguard_more_supported(72, 58, 2067), bodyguard_more_supported(66, 53, 6), bodyguard_more_supported(72, 58, 2066));
	printf("support_foreign|%d|%d|%d|%d\n", bodyguard_more_supported(67, 53, 5), bodyguard_more_supported(71, 58, 2057),
	       bodyguard_more_supported(68, 58, 1282), bodyguard_more_supported(69, 74, 4));
}

int main(void)
{
	scenario_support();
	scenario_pure();
	scenario_convoy();
	scenario_pet();
	scenario_typed();
	scenario_guard_weapon();
	scenario_animal();
	scenario_tennis();
	printf("end\n");
	return 0;
}
