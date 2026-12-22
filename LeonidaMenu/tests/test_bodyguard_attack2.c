/* Host driver for bodyguard_attack2.c: fake game memory, recorded natives (tests/fx_host_stub.c), stubbed hooks.
 * Prints scenario lines `tag|...` that tests/test_bodyguard_attack2.py asserts. */
#include <stdio.h>
#include <string.h>
#include "bodyguard_attack2.h"
#include "bodyguard_menu.h"

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_rules, fx_host_ok, fx_host_fail;
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern FxEntity fx_host_player;
extern FxVec3 fx_host_player_pos;
void fx_host_reset(void);

BodyguardState g_bodyguard;

/* ---- fake game memory + write log ---- */
static struct { uintptr_t a; uint64_t v; } mem[64]; static int nmem;
static struct { uintptr_t a; uint32_t v; } wlog[64]; static int nw;
static uint64_t* slot(uintptr_t a) { for (int i = 0; i < nmem; ++i) if (mem[i].a == a) return &mem[i].v; mem[nmem].a = a; mem[nmem].v = 0; return &mem[nmem++].v; }
static void put(uintptr_t a, uint64_t v) { *slot(a) = v; }
uint64_t fx_read64(uintptr_t a) { return *slot(a); }
uint32_t fx_read32(uintptr_t a) { return (uint32_t)*slot(a); }
void fx_write16(uintptr_t a, uint16_t v) { *slot(a) = v; }
void fx_write32(uintptr_t a, uint32_t v) { *slot(a) = v; wlog[nw].a = a; wlog[nw++].v = v; }
uintptr_t fx_entity_from_handle(const uint64_t* h) { return (h[0] | h[1]) ? 0x40000000u : 0; }
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n) { (void)f; (void)a; (void)n; return 0; }
int fx_ray(float ax, float ay, float az, float bx, float by, float bz, const uint64_t* ig, uint32_t fl, float* hp)
{ (void)ax; (void)ay; (void)az; (void)bx; (void)by; (void)bz; (void)ig; (void)fl; (void)hp; return 0; }

/* ---- hooks ---- */
static int h_req_model = -1, h_req_count, h_room = 1, h_removed;
static uint64_t h_next = 0x100;
int ol_model_spawn_request(int m) { h_req_model = m; ++h_req_count; return 1; }
int ol_model_spawn_take(FxEntity* o) { o->slot[0] = h_next++; o->slot[1] = 0; return 1; }
int ol_bodyguard_group_ready(void) { return 1; }
int ol_bodyguard_task_room(void) { return h_room; }
int ol_bodyguard_ped_remove(FxEntity p) { (void)p; ++h_removed; return 1; }

static void rule(uintptr_t h, uint64_t o0, uint64_t o1) { int i = fx_host_rules++; fx_host_rule_handler[i] = h; fx_host_rule_result[i][0] = o0; fx_host_rule_result[i][1] = o1; fx_host_rule_result[i][2] = fx_host_rule_result[i][3] = 0; }

static void reset(void)
{
	fx_host_reset(); nmem = nw = 0; h_req_model = -1; h_req_count = 0; h_room = 1; h_removed = 0; h_next = 0x100;
	memset(&g_bodyguard, 0, sizeof g_bodyguard);
	bodyguard_attack2_reset();
	rule(0x6f5b4f0, 1, 0); /* IS_ENTITY_A_PED */
}

static void ctx_setup(int human)
{
	put(0xc71ee78, 0x10000000); put(0xc71ee80, 1);
	put(0x10000000, 0x8171d92); put(0x10000010, 1); put(0x10000008, 0x20000000);
	put(0x20000000, 0x30000000); put(0x30000000, 0xa72fa80);
	put(0x40000020, 0x50000000); put(0x50000264, human ? 0xf6a70676u : 0x12345678u);
	for (int i = 0; i < 5; ++i) put(0x30000018 + 4 * i, 0xA0 + i);
}

static void dump_calls(const char* tag, int from)
{
	for (int i = from; i < fx_host_count; ++i) {
		printf("%s|%llx|%d", tag, (unsigned long long)fx_host_calls[i].handler, fx_host_calls[i].slots);
		for (int k = 0; k < fx_host_calls[i].slots; ++k) printf("|%llx", (unsigned long long)fx_host_calls[i].args[k]);
		printf("\n");
	}
}

static void run_ticks(int n) { for (int i = 0; i < n; ++i) bodyguard_attack2_tick(); }

int main(void)
{
	FxEntity ped = {{0x55, 0x66}};

	/* A: weapon grant */
	reset(); ctx_setup(1); g_bodyguard.attacker_weapon = 2;
	printf("eq_ret|%d\n", bodyguard_attack2_equip(ped, 1));
	dump_calls("eq", 0);
	for (int i = 0; i < nw; ++i) printf("eqw|%lx|%x\n", (unsigned long)wlog[i].a, wlog[i].v);
	printf("eq_restored|%llx|%llx\n", (unsigned long long)fx_read64(0x30000018), (unsigned long long)fx_read64(0x30000028));
	reset(); ctx_setup(1); g_bodyguard.attacker_weapon = 0;
	int none = bodyguard_attack2_equip(ped, 1);
	printf("eq_none|%d|%d\n", none, fx_host_count);
	reset(); ctx_setup(1); g_bodyguard.attacker_weapon = 2;
	int kind3 = bodyguard_attack2_equip(ped, 3);
	printf("eq_kind3|%d|%d\n", kind3, fx_host_count);
	reset(); ctx_setup(0); g_bodyguard.attacker_weapon = 2;
	int animal = bodyguard_attack2_equip(ped, 1);
	printf("eq_animal|%d|%d\n", animal, fx_host_count);
	reset(); g_bodyguard.attacker_weapon = 2; ctx_setup(1); put(0xc71ee80, 0);
	int noctx = bodyguard_attack2_equip(ped, 1);
	printf("eq_noctx|%d|%d\n", noctx, fx_host_count);
	for (int w = 1; w < 7; ++w) { reset(); ctx_setup(1); g_bodyguard.attacker_weapon = w; bodyguard_attack2_equip(ped, 1); printf("eq_w|%d|%llx\n", w, (unsigned long long)fx_host_calls[0].handler); printf("eq_wh|%d|%x|%x\n", w, wlog[0].v, wlog[1].v); }

	/* B: Spawn attackers job (model Security=2, count 2, weapon 3) */
	reset(); ctx_setup(1); g_bodyguard.attacker_model = 2; g_bodyguard.attacker_count = 2; g_bodyguard.attacker_weapon = 3;
	printf("b_action|%d\n", bodyguard_attack2_action(BODYGUARD_PED_SPAWN_ATTACKERS));
	int again = bodyguard_attack2_action(BODYGUARD_PED_SPAWN_ATTACKERS);
	printf("b_again|%d|%d\n", again, fx_host_fail);
	run_ticks(6); printf("b_model|%d|%d|%d|%d\n", h_req_model, h_req_count, ba2_owned(BA2_KIND_ATTACKER), ba2_busy());
	dump_calls("b", 0);

	/* C: passengers */
	reset(); ctx_setup(1); g_bodyguard.attacker_model = 0; g_bodyguard.attacker_count = 1; g_bodyguard.attacker_weapon = 0;
	int no_vehicle = bodyguard_attack2_action(BODYGUARD_PED_PASSENGERS);
	printf("c_noveh|%d|%d|%d\n", no_vehicle, fx_host_fail, h_req_count);
	rule(0x6eeeb50, 0x77, 0x88); rule(0x71ab1d0, 4, 0); rule(0x7197c60, 1, 0);
	printf("c_action|%d\n", bodyguard_attack2_action(BODYGUARD_PED_PASSENGERS));
	int pre = fx_host_count; run_ticks(4); printf("c_state|%d|%d|%d\n", h_req_model, ba2_owned(BA2_KIND_PASSENGER), ba2_busy());
	dump_calls("c", pre);
	reset(); rule(0x6eeeb50, 0x77, 0x88); rule(0x71ab1d0, 4, 0); rule(0x7197c60, 0, 0);
	int full = bodyguard_attack2_action(BODYGUARD_PED_PASSENGERS);
	printf("c_full|%d|%d\n", full, ba2_busy());
	reset(); rule(0x6eeeb50, 0x77, 0x88); rule(0x71ab1d0, 4, 0); rule(0x7197c60, 1, 0);
	FxEntity vehicle = {{0}};
	int seat = ba2_free_seat(ped, &vehicle);
	printf("c_seat|%d|%llx|%llx\n", seat, (unsigned long long)vehicle.slot[0], (unsigned long long)vehicle.slot[1]);

	/* D: sentry */
	reset(); ctx_setup(1); g_bodyguard.attacker_model = 1; g_bodyguard.attacker_weapon = 0;
	printf("d_action|%d\n", bodyguard_attack2_action(BODYGUARD_PED_SENTRY));
	run_ticks(4); printf("d_state|%d|%d|%d\n", h_req_model, ba2_owned(BA2_KIND_SENTRY), ba2_busy());
	dump_calls("d", 0);
	reset(); g_bodyguard.attacker_model = 1; h_room = 0; bodyguard_attack2_action(BODYGUARD_PED_SENTRY); run_ticks(3);
	{ int t = 0; for (int i = 0; i < fx_host_count; ++i) t += fx_host_calls[i].handler == 0x7132350; printf("d_noroom|%d\n", t); }

	/* E: inert rows */
	reset();
	int attackers = bodyguard_attack2_action(BODYGUARD_PED_VEHICLE_ATTACKERS);
	int clone = bodyguard_attack2_action(BODYGUARD_PED_CLONE);
	printf("e_inert|%d|%d|%d|%d\n", attackers, clone, fx_host_count, h_req_count);
	printf("e_block|%d|%d|%d\n", bodyguard_attack2_blocker(BODYGUARD_PED_VEHICLE_ATTACKERS) != 0, bodyguard_attack2_blocker(BODYGUARD_PED_CLONE) != 0, bodyguard_attack2_blocker(BODYGUARD_PED_SENTRY) != 0);

	/* F: pure helpers */
	{
		Ba2VehiclePlan p; float pos[3] = {10, 20, 30}, out[3];
		for (unsigned c = 0; c < 4; ++c) { ba2_vehicle_plan(c & 1, c, 0, &p); printf("f_plan|%u|%llx|%g|%d|%d|%d|%d\n", c, (unsigned long long)p.vehicle_hash, p.z_offset, p.slot, p.model, p.crew, p.kind); }
		ba2_vehicle_plan(0, 0, 1, &p); ba2_vehicle_anchor(&p, 1.0f, 0.0f, pos, 0, 0, out); printf("f_anchor_nogr|%g|%g|%g\n", out[0], out[1], out[2]);
		ba2_vehicle_plan(1, 0, 1, &p); ba2_vehicle_anchor(&p, 0.0f, 1.0f, pos, 1, 5.0f, out); printf("f_anchor_gr|%g|%g|%g\n", out[0], out[1], out[2]);
		printf("f_seat|%d|%d|%d|%d\n", ba2_crew_seat(0), ba2_crew_seat(1), ba2_crew_seat(2), ba2_crew_seat(3));
		reset(); { FxEntity veh = {{0x77, 0x88}}; ba2_crew_place(ped, veh, 0, fx_host_player); ba2_crew_place(ped, veh, 1, fx_host_player); }
		{ int c = 0; for (int i = 0; i < fx_host_count; ++i) c += fx_host_calls[i].handler == 0x711bf30; printf("f_combat_calls|%d\n", c); dump_calls("fw", 0); }
		uint8_t before[8] = {1, 0, 1, 0, 0, 0, 1, 0}, now[8] = {1, 1, 1, 0, 1, 0, 1, 0}; int slots[8];
		unsigned t = ba2_clone_begin(2, before, 1);
		printf("f_clone|%u|%u|%u\n", t, ba2_clone_begin(1, before, 1), ba2_clone_begin(0, before, 1));
		int n = ba2_clone_adopt(t, 1, now, slots);
		printf("f_adopt|%d|%d|%d", n, n > 0 ? slots[0] : -1, n > 1 ? slots[1] : -1);
		printf("|%d\n", ba2_clone_adopt(t, 0, now, slots));
	}

	/* G: delete masks */
	reset(); ctx_setup(1); g_bodyguard.attacker_count = 1; g_bodyguard.attacker_weapon = 0;
	bodyguard_attack2_action(BODYGUARD_PED_SPAWN_ATTACKERS); run_ticks(3);
	rule(0x6eeeb50, 0x77, 0x88); rule(0x71ab1d0, 4, 0); rule(0x7197c60, 1, 0);
	bodyguard_attack2_action(BODYGUARD_PED_PASSENGERS); run_ticks(3);
	printf("g_before|%d|%d\n", ba2_owned(BA2_KIND_ATTACKER), ba2_owned(BA2_KIND_PASSENGER));
	int deleted = bodyguard_attack2_delete(0x42);
	printf("g_del42|%d|%d|%d\n", deleted, ba2_owned(BA2_KIND_ATTACKER), ba2_owned(BA2_KIND_PASSENGER));
	int remaining = bodyguard_attack2_delete(0x7e);
	printf("g_del7e|%d|%d\n", remaining, ba2_owned(0));
	printf("end\n");
	return 0;
}
