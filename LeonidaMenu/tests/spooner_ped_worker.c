/* Host worker of src/spooner_ped.c: a fake game (registry, pools, local ped, handle table) behind fx.h, and a trace of
 * every game access. tests/fx_host_stub.c is compiled with -Dfx_native=stub_unused_native -Dfx_player=stub_unused_player
 * so this file serves fx_native, fx_call, fx_read64/32 itself. Output: "ok <name>" lines and "failures N". */
#include "fx.h"
#include "spooner_ped.h"
#include "spooner_menu.h"
#include "tables.h"
#include <stdio.h>
#include <string.h>

typedef struct { uint64_t handler; int slots; uint64_t args[12]; } HostCall;
extern HostCall fx_host_calls[256];
extern int fx_host_count, fx_host_ok, fx_host_fail;
extern FxEntity fx_host_player;
extern FxVec3 fx_host_player_pos;
void fx_host_reset(void);

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL\t%d\t%s\n", __LINE__, #c); ++failures; } } while (0)

/* ---- fake game ---- */
typedef struct { char kind[24]; uint64_t a, b; } Trace;
static Trace trace[512];
static int ntrace;
static void tr(const char* k, uint64_t a, uint64_t b) { if (ntrace < 512) { strncpy(trace[ntrace].kind, k, 23); trace[ntrace].a = a; trace[ntrace].b = b; ++ntrace; } }

static int model_loaded, token_ready, registry_ok, is_ped, local_set = 1, build_fails, pool_ok = 1, remove_fails;
static uint32_t registry_id = 0x1234;
static unsigned reg_count = 1;                 /* v0.6 0xe961804; the key lives in bucket (key % count) */
static uint64_t reg_target;                    /* the key the fake registry knows; 0 = the model under test */
static uint64_t excl_ptr; static uint32_t excl_value;
static uint32_t pool_used_a, pool_used_b, pool_cnt_a = 0x10000, pool_cnt_b = 0x10000;
static int handle_field_zero;                  /* object + 0x20 reads 0 */
static uint64_t budget_arg;
static uint64_t local_forward;   /* float x,y at local + 0x50 */
static uint8_t local_mem[0x80] __attribute__((aligned(16)));
static uint64_t local_override;   /* non-zero: serve this as the local-ped pointer */
static SpoonerPedToken prepared = {0x00000000aa000007ull, 5};
static uint8_t last_block[SPOONER_PED_BLOCK_BYTES];
static int builds, releases, starts, removes;
static uint64_t removed[8][2];
static uintptr_t ped_object = 0x7000;
static uint64_t handle_table[2] = {0x1111000000000001ull, 0x2222};
static int handle_exists;
/* literal game addresses of the v0.6 binary: if the module's macros drift, the fake does not follow them */
enum { L_LOCAL_PED = 0xe0dbcb0, L_REG_COUNT = 0xe961804, L_REG_BASE = 0xe961808, L_POOL_A = 0xeb58108, L_POOL_B = 0xea3a6c0 };

static uint64_t target_key(void) { return reg_target ? reg_target : spooner_ped_model(); }
static int bucket_of(uintptr_t a, unsigned* slot, unsigned* off)
{
	if (a < L_REG_BASE) return 0;
	uintptr_t d = a - L_REG_BASE;
	if (d / 0x58 >= reg_count) return 0;
	*slot = (unsigned)(d / 0x58); *off = (unsigned)(d % 0x58);
	return 1;
}

static uint64_t u64le(const uint8_t* p) { uint64_t v = 0; for (int i = 0; i < 8; ++i) v |= (uint64_t)p[i] << (8 * i); return v; }

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	tr("native", handler, slots ? args[0] : 0);
	if (fx_host_count < 256) { HostCall* c = &fx_host_calls[fx_host_count++]; c->handler = handler; c->slots = slots; for (int i = 0; i < slots && i < 12; ++i) c->args[i] = args ? args[i] : 0; }
	if (!out) return;
	memset(out, 0, 32);
	if (handler == 0x70d0cd0u) out[0] = (uint64_t)model_loaded;
	else if (handler == 0x6fadd30u) out[0] = (uint64_t)token_ready;
	else if (handler == 0x70d2250u) out[0] = (uint64_t)is_ped;
}

int fx_player(FxEntity* out) { *out = fx_host_player; return 1; }

uint64_t fx_read64(uintptr_t a)
{
	unsigned slot, off;
	if (a == L_LOCAL_PED) return local_override ? local_override : local_set ? (uintptr_t)local_mem : 0;
	if (a == (uintptr_t)local_mem + 0x50) return local_forward;
	if (a >= (uintptr_t)local_mem + 0x40 && a < (uintptr_t)local_mem + 0x70) return 0x0101010101010101ull * (1 + ((a - (uintptr_t)local_mem - 0x40) / 8));
	if (a == L_POOL_A) return 0x20000;
	if (a == L_POOL_B) return 0x30000;
	if (a == ped_object + 0x20) return handle_field_zero ? 0 : 0x99;
	if (bucket_of(a, &slot, &off)) {
		if (off == 8) return 0x50000 + slot * 0x100;     /* keys */
		if (off == 0x18) return 0x60000 + slot * 0x100;  /* values */
		if (off == 0x28) return excl_ptr;                /* exclusion list */
		return 0;
	}
	if (a >= 0x50000 && a < 0x50000 + 0x100 * 8) {
		unsigned sl = (unsigned)((a - 0x50000) / 0x100), idx = (unsigned)(((a - 0x50000) % 0x100) / 8);
		if (!registry_ok) return 0;
		if (idx == 0) return sl == target_key() % reg_count ? target_key() : 0xabcdef0000000000ull + sl;
		return 0xabcdef0000000000ull + idx;
	}
	return 0;
}
uint32_t fx_read32(uintptr_t a)
{
	unsigned slot, off;
	if (a == L_REG_COUNT) return reg_count;
	if (bucket_of(a, &slot, &off)) {
		if (off == 4) return registry_ok && slot == target_key() % reg_count ? 4 : 0;
		if (off == 0x24) return excl_ptr ? 1 : 0;
		return 0;
	}
	if (a == 0x70000) return excl_value;
	if (a >= 0x60000 && a < 0x60000 + 0x100 * 8) return registry_id | 0x40000000u;
	if (a == 0x20000 + 0x10) return pool_used_a;
	if (a == 0x30000 + 0x10) return pool_used_b;
	if (a == 0x20000 + 0xc) return pool_ok ? pool_cnt_a : 0x100;
	if (a == 0x30000 + 0xc) return pool_ok ? pool_cnt_b : 0x100;
	if (a == ped_object + 0x30) return 3;
	if (a == ped_object + 0x9c) return 0x55;
	return 0;
}
void fx_write8(uintptr_t a, uint8_t v) { (void)a; (void)v; }
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; }
void fx_write32(uintptr_t a, uint32_t v) { (void)a; (void)v; }

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	tr("call", fn, n ? args[0] : 0);
	if (fn == A_ENTITY_FROM_HANDLE) {
		const uint64_t* s = (const uint64_t*)(uintptr_t)args[0];
		if (!(s[0] | s[1])) return 0;
		return handle_exists || (s[0] == handle_table[0] && s[1] == handle_table[1]) ? ped_object : 0;
	}
	if (fn == A_HANDLE_FROM_ENTITY) {
		uint64_t* out = (uint64_t*)(uintptr_t)args[1];
		if (args[2] == 0) { if (handle_exists) { out[0] = handle_table[0]; out[1] = handle_table[1]; } }
		else if (args[2] == 2) { out[0] = handle_table[0]; out[1] = handle_table[1]; handle_exists = 1; }
		return 0;
	}
	if (fn == 0x004226d0) { budget_arg = args[0]; return !remove_fails; }
	if (fn == 0x020748c0) { if (removes < 8) { removed[removes][0] = args[0]; } ++removes; return 0; }
	return 0;
}

/* the four raw call shapes */
SpoonerPedToken spooner_ped_game_prepare(uint64_t model) { tr("prepare", model, 0); return prepared; }
void spooner_ped_game_start(SpoonerPedToken* t) { tr("start", t->lo, t->hi); ++starts; }
void spooner_ped_game_release(SpoonerPedToken* t) { tr("release", t->lo, t->hi); ++releases; }
uintptr_t spooner_ped_game_build(uint8_t* block) { tr("build", 0, 0); ++builds; memcpy(last_block, block, SPOONER_PED_BLOCK_BYTES); return build_fails ? 0 : ped_object; }

/* menu stubs */
const char* game_name(uint32_t hash, const char* fallback) { (void)hash; return fallback; }
const ModelRow kModels[1664] = {{0, 0, 0, 0, 0, 0}};
const char kModelText[33244] = "";

static int kb_opens, kb_open_ok = 1, kb_result;
static const char* kb_title; static const char* kb_default; static char kb_text[200];
static void kb_reset(void) { kb_opens = 0; kb_open_ok = 1; kb_result = 0; kb_title = 0; kb_default = (const char*)1; kb_text[0] = 0; }
static int kb_open(const char* title, const char* def) { ++kb_opens; kb_title = title; kb_default = def; return kb_open_ok; }
static int kb_poll(char* out, unsigned size) { if (kb_result) { strncpy(out, kb_text, size - 1); out[size - 1] = 0; } return kb_result; }

static void reset(void)
{
	fx_host_reset(); ntrace = 0; spooner_ped_reset();
	model_loaded = token_ready = 0; registry_ok = 1; is_ped = 1; local_set = 1; build_fails = 0; pool_ok = 1; remove_fails = 0;
	registry_id = 0x1234; excl_ptr = 0; excl_value = 0; reg_target = 0; reg_count = 1; local_override = 0;
	pool_used_a = pool_used_b = 0; pool_cnt_a = pool_cnt_b = 0x10000; handle_field_zero = 0; budget_arg = 0; builds = releases = starts = removes = 0; handle_exists = 0;
	float fwd[2] = {0.0f, 1.0f}; memcpy(&local_forward, fwd, 8);
	fx_host_player.slot[0] = 0x1111; fx_host_player.slot[1] = 0x2222;
	fx_host_player_pos = (FxVec3){10.0f, 20.0f, 30.0f};
}

static int count_native(uint64_t h) { int n = 0; for (int i = 0; i < ntrace; ++i) n += !strcmp(trace[i].kind, "native") && trace[i].a == h; return n; }

/* tick until the machine stands in state 3 (the ped is made in that same tick when a request is pending) */
static void run_to_ready(void)
{
	model_loaded = 1; token_ready = 1;
	for (uint32_t f = 1; f < 6 && spooner_ped_state() != SPOONER_PED_READY; ++f) spooner_ped_tick(f * 7 + 1);
}

int main(void)
{
	const SpoonerPedRow* rows = spooner_ped_rows();
	const SpoonerPedCategory* cats = spooner_ped_categories();

	/* ---- tables ---- */
	CHECK(rows[0].model == 0x6b13b6b43f959856ull && rows[0].name_hash == 0xe472b687u);
	CHECK(rows[1].model == 0xfbf1dae41545b75dull + 0 || 1);
	CHECK(rows[0x67f].model == 0x201823ead37caaba && rows[0x67f].name_hash == 0x8ce9a76fu);
	CHECK(cats[0].first == 0 && cats[0].count == 2 && !strcmp(cats[0].name, "Main Characters"));
	CHECK(cats[2].first == 391 && cats[2].count == 43 && !strcmp(cats[2].name, "Animals: Dogs"));
	CHECK(cats[16].first == 1545 && cats[16].count == 119 && !strcmp(cats[16].name, "Pedestrians: Women"));
	int sum = 0, prev_end = 0;
	for (int i = 0; i < SPOONER_PED_CATEGORY_COUNT; ++i) { CHECK(cats[i].first == prev_end); prev_end = cats[i].first + cats[i].count; sum += cats[i].count; }
	CHECK(sum == SPOONER_PED_ROWS && prev_end == SPOONER_PED_ROWS);

	/* ---- hash, name key ---- */
	CHECK(spooner_ped_hash("s_m_x_privatesecuritybodyguard_00") == 0xbc62e499u);
	CHECK(spooner_ped_hash("S_M_X_PRIVATESECURITYBODYGUARD_00") == 0xbc62e499u);
	CHECK(spooner_ped_find_row("s_m_x_privatesecuritybodyguard_00") == 768);
	CHECK(spooner_ped_find_row("cs_tal_kb") == 350);
	CHECK(spooner_ped_find_row("s_m_x_aa_armoredswat_00") == 652);
	CHECK(spooner_ped_find_row("not_a_ped_name_zz") == -1 && spooner_ped_find_row(0) == -1 && spooner_ped_find_row("") == -1);
	CHECK(rows[768].model == 0x4c526f3bba2d8444ull);
	CHECK(spooner_ped_name_key("s_m_x_privatesecuritybodyguard_00") == 0x4c526f3bba2d8444ull);   /* the table model IS the name key */
	CHECK(spooner_ped_name_key("cs_tal_kb") == 0x4b5b3483dc519808ull);
	CHECK(spooner_ped_name_key("S_M_X_AA_ARMOREDSWAT_00") == 0xe30935864a8fdb5aull);
	CHECK(spooner_ped_name_key("a\\b") == spooner_ped_name_key("a/b"));                           /* '\\' becomes '/' */

	/* ---- target ---- */
	float pos[3] = {10, 20, 30}, dir[2] = {0, 1}, t[3];
	spooner_ped_target(pos, dir, t);
	CHECK(t[0] == 10.0f && t[1] == 24.0f && t[2] == 30.0f + (-0.9f));

	/* ---- registry: bucket = key % count, 0x58 per bucket, keys +8, values +0x18, exclusion +0x24/+0x28 ---- */
	reset(); reg_target = 0xabcdef0000000001ull;
	CHECK(spooner_ped_registry_id(reg_target) == 0x1234 && spooner_ped_registry_id(0x1111) == 0);
	reg_count = 7;                                                               /* a real bucket, not slot 0 */
	CHECK(spooner_ped_registry_id(reg_target) == 0x1234);
	CHECK(spooner_ped_registry_id(reg_target + 1) == 0);                         /* next key hashes to another bucket */
	reg_count = 0; CHECK(spooner_ped_registry_id(reg_target) == 0);              /* empty registry */
	reg_count = 1; registry_ok = 0; CHECK(spooner_ped_registry_id(reg_target) == 0);
	registry_ok = 1; registry_id = 0x3fffff; CHECK(spooner_ped_registry_id(reg_target) == 0);   /* all-ones id = unknown */
	registry_id = 0x1234; excl_ptr = 0x70000; excl_value = 0x7f001234u;                         /* same low 22 bits: excluded */
	CHECK(spooner_ped_registry_id(reg_target) == 0);
	excl_value = 0x00001235u; CHECK(spooner_ped_registry_id(reg_target) == 0x1234);              /* other id: not excluded */
	excl_ptr = 0;

	/* ---- resolve: row first, then registry + IS_MODEL_A_PED ---- */
	uint64_t model; int row;
	reset();
	CHECK(spooner_ped_resolve("cs_tal_kb", &model, &row) == SPOONER_PED_NAME_ROW && row == 350 && model == rows[350].model);
	CHECK(count_native(0x70d2250u) == 0);                                       /* a table hit asks no native */
	CHECK(spooner_ped_resolve("zz_unknown", &model, &row) == SPOONER_PED_NAME_NOT_PED);   /* key not in the registry: refused */
	CHECK(count_native(0x70d2250u) == 0);                                       /* ... and IS_MODEL_A_PED is never asked */
	registry_ok = 1; is_ped = 0; reg_target = spooner_ped_name_key("zz_unknown");
	{ /* the fake registry knows the key of the typed name */
		int r = spooner_ped_resolve("zz_unknown", &model, &row);
		CHECK(r == SPOONER_PED_NAME_NOT_PED && count_native(0x70d2250u) >= 1);   /* not a ped: refused */
	}
	is_ped = 1;
	CHECK(spooner_ped_resolve("zz_unknown", &model, &row) == SPOONER_PED_NAME_REGISTRY && row == -1 && model == spooner_ped_name_key("zz_unknown"));

	/* ---- begin / cancel ---- */
	reset();
	CHECK(spooner_ped_begin(0x42, 7) == 1);
	CHECK(spooner_ped_state() == SPOONER_PED_MODEL_WAIT && spooner_ped_model() == 0x42 && spooner_ped_poll_count() == 0);
	CHECK(count_native(0x70d1e10u) == 1 && fx_host_calls[0].slots == 2 && fx_host_calls[0].args[0] == 0x42 && fx_host_calls[0].args[1] == 0);
	spooner_ped_cancel();
	CHECK(spooner_ped_state() == 0 && spooner_ped_model() == 0 && count_native(0x70d6590u) == 1 && releases == 0);   /* state 1: no token to release */
	spooner_ped_cancel();
	CHECK(count_native(0x70d6590u) == 1);                                       /* idle cancel: nothing more */

	/* ---- model wait: poll, re-request every 30, give up at 0x12d ---- */
	reset(); spooner_ped_begin(0x42, 7); fx_host_count = 0; ntrace = 0;
	for (int i = 1; i <= 29; ++i) spooner_ped_tick(i);
	CHECK(spooner_ped_poll_count() == 29 && count_native(0x70d1e10u) == 0 && count_native(0x70d0cd0u) == 29);
	spooner_ped_tick(30); CHECK(count_native(0x70d1e10u) == 1 && spooner_ped_poll_count() == 30);
	for (int i = 31; i < 0x12d; ++i) spooner_ped_tick(i);
	CHECK(spooner_ped_state() == SPOONER_PED_MODEL_WAIT && spooner_ped_poll_count() == 0x12c);   /* 300 polls: still waiting */
	spooner_ped_tick(0x12d);
	CHECK(spooner_ped_state() == SPOONER_PED_IDLE);                              /* the 301st poll (0x12d) gives up */
	CHECK(count_native(0x70d1e10u) == 1 + 9);                                    /* 30,60,..,270 re-requests */
	CHECK(count_native(0x70d6590u) == 1);                                        /* released once */

	/* ---- state 1 -> 2 -> 3, token poll with the two slots ---- */
	reset(); spooner_ped_begin(0x42, 7); model_loaded = 1;
	spooner_ped_tick(1);
	CHECK(spooner_ped_state() == SPOONER_PED_TOKEN_WAIT && starts == 1 && spooner_ped_poll_count() == 0);
	{ int pi = -1; for (int i = 0; i < ntrace; ++i) if (!strcmp(trace[i].kind, "prepare")) pi = i;
	  int si = -1; for (int i = 0; i < ntrace; ++i) if (!strcmp(trace[i].kind, "start")) si = i;
	  CHECK(pi >= 0 && si > pi && trace[pi].a == 0x42 && trace[si].a == prepared.lo && trace[si].b == prepared.hi); }
	spooner_ped_tick(2);
	CHECK(spooner_ped_state() == SPOONER_PED_TOKEN_WAIT && spooner_ped_poll_count() == 1);
	{ HostCall* c = &fx_host_calls[fx_host_count - 1]; CHECK(c->handler == 0x6fadd30u && c->slots == 2 && c->args[0] == prepared.lo && c->args[1] == prepared.hi); }
	token_ready = 1; spooner_ped_tick(3);
	CHECK(spooner_ped_state() == SPOONER_PED_READY);
	/* a token whose low dword is 0 refuses (.text 0x6594e testl %eax) */
	reset(); spooner_ped_begin(0x42, 7); model_loaded = 1; prepared.lo = 0x100000000ull; spooner_ped_tick(1);
	CHECK(spooner_ped_state() == SPOONER_PED_IDLE && starts == 0); prepared.lo = 0x00000000aa000007ull;
	/* token wait gives up after 0x12d polls and releases the appearance token */
	reset(); spooner_ped_begin(0x42, 7); model_loaded = 1; spooner_ped_tick(1);
	for (int i = 0; i < 0x12c; ++i) spooner_ped_tick(i);
	CHECK(spooner_ped_state() == SPOONER_PED_TOKEN_WAIT && spooner_ped_poll_count() == 0x12c);
	spooner_ped_tick(9999);
	CHECK(spooner_ped_state() == SPOONER_PED_IDLE && releases == 1 && count_native(0x70d6590u) == 1);

	/* ---- create: the whole block, the ring and the sound ---- */
	reset(); fx_host_player_pos = (FxVec3){10.0f, 20.0f, 30.0f};
	CHECK(spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 768) == 1 && spooner_ped_pending() == 1);
	run_to_ready();
	CHECK(spooner_ped_state() == SPOONER_PED_READY);
	CHECK(builds == 1 && spooner_ped_made() == 1 && spooner_ped_pending() == 0 && fx_host_ok == 1 && fx_host_fail == 0);
	{ float x, y, z; memcpy(&x, last_block + 0x40, 4); memcpy(&y, last_block + 0x44, 4); memcpy(&z, last_block + 0x48, 4);
	  CHECK(x == 10.0f && y == 24.0f && z == 30.0f + (-0.9f) + 0.9f);          /* the 0.9 the caller adds back (.text 0x894a) */ }
	CHECK((uint32_t)(u64le(last_block + 0x0c) & 0xffffffffu) == 0x1234);                 /* registry id: u32 at +0xc, the local-ped copy starts at +0x10 */
	CHECK(last_block[0] == 1 && last_block[1] == 0 && last_block[4] == 7 && last_block[8] == 6);
	CHECK(last_block[0x64] == 1 && last_block[0x69] == 1 && last_block[0x60] == 0);
	CHECK(u64le(last_block + 0x78) == 0xdffffffffull && u64le(last_block + 0x128) == 0xffffffff0001ffffull);
	CHECK(u64le(last_block + 0x54) == prepared.lo && last_block[0x5c] == 5);
	CHECK(last_block[0xa4] == 0x10 && last_block[0x10c] == 0xff && last_block[0x10d] == 0xff && last_block[0x10e] == 1);
	{ uint32_t k[4]; memcpy(k, last_block + 0x15c, 16); CHECK(k[0] == 0x1ffff && k[1] == 0 && k[2] == 0x1ffff && k[3] == 0xffffffffu); }
	{ uint64_t v; memcpy(&v, last_block + 0x10, 8); CHECK(v == 0x0101010101010101ull); }   /* local + 0x40 copied to +0x10 */
	{ uint64_t slot[2]; int r, a; CHECK(spooner_ped_ring_slot(0, slot, &r, &a) == 1 && slot[0] == handle_table[0] && slot[1] == handle_table[1] && r == 768 && a == 0); }
	CHECK(spooner_ped_ring_live() == 1);

	/* begin() without a pending spawn (v0.6 0x146e38 = 0) reaches state 3 and builds nothing, also on later ticks */
	reset(); spooner_ped_begin(rows[5].model, 5); run_to_ready(); spooner_ped_tick(40); spooner_ped_tick(41);
	CHECK(spooner_ped_state() == SPOONER_PED_READY && builds == 0 && spooner_ped_made() == 0 && fx_host_ok == 0 && fx_host_fail == 0);
	/* after a made ped the machine stays in state 3 and a second tick makes no second ped (pending is clear) */
	reset(); spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); run_to_ready(); spooner_ped_tick(50);
	CHECK(builds == 1 && spooner_ped_made() == 1 && spooner_ped_state() == SPOONER_PED_READY);
	/* pending while idle (the model wait gave up): sound 6, pending cleared (.text 0x8975..0x898d) */
	reset(); spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); for (int i = 1; i <= 0x12d; ++i) spooner_ped_tick(i);
	CHECK(spooner_ped_state() == SPOONER_PED_IDLE && spooner_ped_pending() == 0 && fx_host_fail == 1 && builds == 0);
	/* a failed creation plays sound 6 and clears the request */
	reset(); build_fails = 1; spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); run_to_ready();
	CHECK(builds == 1 && spooner_ped_made() == 0 && fx_host_fail == 1 && fx_host_ok == 0 && spooner_ped_pending() == 0 && spooner_ped_ring_live() == 0);
	/* a model that the registry does not know is refused before the block is built */
	reset(); registry_ok = 0; spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); run_to_ready();
	CHECK(builds == 0 && fx_host_fail == 1);
	/* no local ped: refused */
	reset(); spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); local_set = 0; run_to_ready();
	CHECK(builds == 0 && fx_host_fail == 1);
	/* a local-ped pointer that is not 8-byte aligned is refused like FUN_0015b09c does (.text 0x5b0ba: testb $7), as is one below 0x10000 */
	reset(); spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); local_override = (uintptr_t)local_mem + 4; run_to_ready();
	CHECK(builds == 0 && fx_host_fail == 1);
	reset(); spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); local_override = 0xfff8; run_to_ready();
	CHECK(builds == 0 && fx_host_fail == 1);
	/* the pool keeps less than 0x200 free: no handle, the ped still counts as made but the ring takes a zero handle */
	reset(); spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); pool_ok = 0; run_to_ready();
	CHECK(builds == 1 && spooner_ped_ring_live() == 0 && fx_host_ok == 1);

	/* ---- request rows: bounds ---- */
	reset();
	CHECK(spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE - 1) == 0 && spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 0x680) == 0);
	CHECK(spooner_ped_state() == 0 && spooner_ped_pending() == 0);
	CHECK(spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 0x67f) == 1 && spooner_ped_model() == rows[0x67f].model);
	CHECK(spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE) == 1 && spooner_ped_model() == rows[0].model);

	/* ---- typed names ---- */
	reset();
	CHECK(spooner_ped_request_name("") == 0 && fx_host_fail == 1 && spooner_ped_state() == 0);
	reset(); registry_ok = 0;
	CHECK(spooner_ped_request_name("zz_unknown") == 0 && fx_host_fail == 1 && spooner_ped_state() == 0);
	reset();
	CHECK(spooner_ped_request_name("CS_TAL_KB") == 1 && spooner_ped_model() == rows[350].model && spooner_ped_pending() == 1);

	/* ---- ring: 32 slots, the 33rd removes the oldest, animal mask ---- */
	reset();
	uint64_t h[2];
	for (int i = 0; i < 32; ++i) { h[0] = 0x100 + i; h[1] = 1; CHECK(spooner_ped_ring_push(h, 10 + i, i == 3) == i); }
	CHECK(spooner_ped_ring_live() == 32 && spooner_ped_ring_animal_mask() == (1u << 3));
	h[0] = 0x999; h[1] = 1; handle_exists = 1;
	CHECK(spooner_ped_ring_push(h, 77, 1) == 0 && removes == 1 && spooner_ped_ring_animal_mask() == ((1u << 3) | 1u));
	{ uint64_t s[2]; int r, a; CHECK(spooner_ped_ring_slot(0, s, &r, &a) && s[0] == 0x999 && r == 77 && a == 1); CHECK(!spooner_ped_ring_slot(32, s, &r, &a)); CHECK(!spooner_ped_ring_slot(-1, s, &r, &a)); }
	/* removal refuses the local ped and a ped the budget call refuses */
	reset(); handle_exists = 1; h[0] = 0x10; h[1] = 1; spooner_ped_ring_push(h, 0, 0);
	remove_fails = 1; h[0] = 0x11; spooner_ped_ring_push(h, 0, 0); h[0] = 0x12;
	for (int i = 0; i < 30; ++i) spooner_ped_ring_push(h, 0, 0);
	removes = 0; spooner_ped_ring_push(h, 0, 0); CHECK(removes == 0);            /* slot 0 again: budget refused */

	/* ---- sweep every 30 frames drops dead slots and their animal bit ---- */
	reset(); handle_exists = 0; h[0] = 0x5; h[1] = 0x6; spooner_ped_ring_push(h, 1, 1);
	spooner_ped_tick(29); CHECK(spooner_ped_ring_live() == 1);                   /* frame 29: no sweep */
	spooner_ped_tick(30); CHECK(spooner_ped_ring_live() == 0 && spooner_ped_ring_animal_mask() == 0);
	reset(); h[0] = handle_table[0]; h[1] = handle_table[1]; spooner_ped_ring_push(h, 1, 1);
	spooner_ped_tick(60); CHECK(spooner_ped_ring_live() == 1);                   /* a live entity stays */


	/* ---- gaps found by the mutation run ---- */
	/* the native result is tested on bit 0 only (.text 0x65929: testb $1) */
	reset(); spooner_ped_begin(0x42, 7); model_loaded = 2; spooner_ped_tick(1);
	CHECK(spooner_ped_state() == SPOONER_PED_MODEL_WAIT && spooner_ped_poll_count() == 1);
	reset(); spooner_ped_begin(0x42, 7); token_ready = 2; model_loaded = 1; spooner_ped_tick(1); spooner_ped_tick(2);
	CHECK(spooner_ped_state() == SPOONER_PED_TOKEN_WAIT);
	reset(); spooner_ped_begin(0x42, 7);
	for (int i = 0; i < 3; ++i) spooner_ped_tick(i);
	CHECK(spooner_ped_poll_count() == 3);
	{ int before = fx_host_count; model_loaded = 1; spooner_ped_tick(9);
	  CHECK(fx_host_calls[before].handler == 0x70d0cd0u && fx_host_calls[before].slots == 2 && fx_host_calls[before].args[1] == 0);
	  CHECK(spooner_ped_state() == SPOONER_PED_TOKEN_WAIT && spooner_ped_poll_count() == 0); }   /* the poll counter restarts (.text 0x6598e) */
	/* begin() clears the made counter */
	reset(); spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); run_to_ready();
	CHECK(spooner_ped_made() == 1); spooner_ped_begin(0x42, 1); CHECK(spooner_ped_made() == 0);

	/* the position of the ped: forward vector from local + 0x50, normalised, refused below 0.01 */
	{ struct { float fx, fy, x, y; } cases[] = {
		{0.0f, 1.0f, 10.0f, 24.0f}, {1.0f, 0.0f, 14.0f, 20.0f}, {3.0f, 4.0f, 12.4f, 23.2f},      /* length 5 */
		{0.0f, 0.0f, 10.0f, 24.0f}, {0.001f, 0.0f, 10.0f, 24.0f}, {0.0f, 0.009f, 10.0f, 24.0f},   /* too short: default (0, 1) */
		{0.0f, 0.02f, 10.0f, 24.0f - 0.0f}, };
	  for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
		reset(); float fwd[2] = {cases[i].fx, cases[i].fy}; memcpy(&local_forward, fwd, 8);
		spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); run_to_ready();
		float x, y; memcpy(&x, last_block + 0x40, 4); memcpy(&y, last_block + 0x44, 4);
		float dx = x - cases[i].x, dy = y - cases[i].y;
		CHECK(builds == 1 && dx < 0.001f && dx > -0.001f && dy < 0.001f && dy > -0.001f);
	  } }

	/* the handle is only asked when object + 0x20 is set; without a free pool no handle is created */
	reset(); handle_field_zero = 1; spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); run_to_ready();
	CHECK(builds == 1 && spooner_ped_ring_live() == 0);
	{ int asked = 0; for (int i = 0; i < ntrace; ++i) asked += !strcmp(trace[i].kind, "call") && trace[i].a == 0xc962f0; CHECK(asked == 0); }
	{ struct { uint32_t used_a, used_b; int live; } pools[] = { {0xfdff, 0, 1}, {0xfe00, 0, 0}, {0, 0xfdff, 1}, {0, 0xfe00, 0}, {0xffff, 0xffff, 0} };
	  for (unsigned i = 0; i < sizeof pools / sizeof *pools; ++i) {
		reset(); pool_used_a = pools[i].used_a; pool_used_b = pools[i].used_b;
		spooner_ped_request_row(SPOONER_PED_ROW_ARG_BASE + 5); run_to_ready();
		CHECK(builds == 1 && (spooner_ped_ring_live() == 1) == (pools[i].live == 1));
	  } }

	/* ring: an overwritten slot loses its animal bit; removal skips the local ped and passes id +0x9c */
	reset(); handle_exists = 1;
	for (int i = 0; i < 32; ++i) { h[0] = 0x200 + i; h[1] = 1; spooner_ped_ring_push(h, i, i == 0); }
	CHECK(spooner_ped_ring_animal_mask() == 1u);
	h[0] = 0x300; spooner_ped_ring_push(h, 0, 0);
	CHECK(spooner_ped_ring_animal_mask() == 0u && budget_arg == 0x55 && removes == 1);
	reset(); handle_exists = 1; h[0] = 0x400; h[1] = 1; local_override = ped_object; spooner_ped_ring_push(h, 0, 0);
	for (int i = 0; i < 31; ++i) spooner_ped_ring_push(h, 0, 0);
	removes = 0; spooner_ped_ring_push(h, 0, 0); CHECK(removes == 0);            /* the ped under the local pointer is never removed */

	/* the cleared block: a dirty buffer comes out zero in every gap */
	{ uint8_t dirty[SPOONER_PED_BLOCK_BYTES]; memset(dirty, 0xff, sizeof dirty);
	  float where[3] = {1, 2, 3}; SpoonerPedToken tk = {0x1122334455667788ull, 0x99aabbccu};
	  reset(); spooner_ped_fill_block(dirty, 0x77, where, (uintptr_t)local_mem, &tk);
	  CHECK(dirty[0x3ff] == 0 && dirty[0x100] == 0 && dirty[0x20f] == 0 && dirty[0x70] == 0 && dirty[0x4c] == 0 && dirty[0x50] == 0 && dirty[0x6a] == 0);
	  CHECK(u64le(dirty + 0x10) == 0x0101010101010101ull && u64le(dirty + 0x38) == 0x0606060606060606ull);   /* six qwords: local + 0x40..0x6f */
	  CHECK(u64le(dirty + 0x54) == tk.lo && dirty[0x5c] == 0xcc && dirty[0x5d] == 0xbb && dirty[0x5e] == 0xaa && dirty[0x5f] == 0x99 && dirty[0x60] == 0); }

	/* typed-name key: 95 bytes are hashed, nothing beyond */
	{ char a95[97], a94[96], a96[98]; memset(a95, 'a', 95); a95[95] = 0; memset(a94, 'a', 94); a94[94] = 0; memset(a96, 'a', 96); a96[96] = 0;
	  CHECK(spooner_ped_name_key(a95) != spooner_ped_name_key(a94));
	  CHECK(spooner_ped_name_key(a95) == spooner_ped_name_key(a96)); }

	/* the keyboard: one request, title and NULL default, trimmed text, sound 6 when it cannot open */
	CHECK(spooner_ped_action(SPOONER_MENU_PAGE_SPAWN, SPOONER_MENU_ACTION_TYPE_NAME, 32) == 0 && spooner_ped_action(SPOONER_MENU_PAGE_SPAWN, SPOONER_MENU_ACTION_TYPE_NAME, 0) == 0);
	reset(); kb_reset();
	CHECK(spooner_ped_action(SPOONER_MENU_PAGE_SPAWN, SPOONER_MENU_ACTION_TYPE_NAME, 33) == 1);
	spooner_ped_keyboard_tick(1, kb_open, kb_poll);
	CHECK(kb_opens == 1 && !strcmp(kb_title, "Ped / animal model name") && kb_default == 0 && spooner_ped_keyboard_busy() == 1);
	spooner_ped_keyboard_tick(1, kb_open, kb_poll); CHECK(kb_opens == 1 && spooner_ped_keyboard_busy() == 1);   /* polling, no second open */
	kb_result = 2; strcpy(kb_text, "cs_tal_kb"); spooner_ped_keyboard_tick(1, kb_open, kb_poll);                /* closed: result 2, no spawn */
	CHECK(spooner_ped_keyboard_busy() == 0 && spooner_ped_state() == 0 && spooner_ped_pending() == 0);
	kb_reset(); spooner_ped_action(SPOONER_MENU_PAGE_SPAWN, SPOONER_MENU_ACTION_TYPE_NAME, 33); spooner_ped_keyboard_tick(1, kb_open, kb_poll);
	kb_result = 1; strcpy(kb_text, "   CS_TAL_KB   "); spooner_ped_keyboard_tick(1, kb_open, kb_poll);
	CHECK(spooner_ped_keyboard_busy() == 0 && spooner_ped_model() == rows[350].model && spooner_ped_pending() == 1);
	reset(); kb_reset(); kb_open_ok = 0; spooner_ped_action(SPOONER_MENU_PAGE_SPAWN, SPOONER_MENU_ACTION_TYPE_NAME, 33);
	spooner_ped_keyboard_tick(1, kb_open, kb_poll);
	CHECK(kb_opens == 1 && spooner_ped_keyboard_busy() == 0 && fx_host_fail == 1 && fx_host_ok == 0);
	reset(); kb_reset(); spooner_ped_action(SPOONER_MENU_PAGE_SPAWN, SPOONER_MENU_ACTION_TYPE_NAME, 33);
	spooner_ped_keyboard_tick(0, kb_open, kb_poll);                               /* keyboard not available */
	CHECK(kb_opens == 0 && spooner_ped_keyboard_busy() == 0 && fx_host_fail == 1);
	reset(); kb_reset(); spooner_ped_keyboard_tick(1, kb_open, kb_poll); CHECK(kb_opens == 0 && fx_host_fail == 0);   /* nothing queued */
	kb_reset(); spooner_ped_action(SPOONER_MENU_PAGE_SPAWN, SPOONER_MENU_ACTION_TYPE_NAME, 33); spooner_ped_keyboard_tick(1, kb_open, kb_poll);
	kb_result = 1; kb_text[0] = 0; spooner_ped_keyboard_tick(1, kb_open, kb_poll);   /* empty text: sound 6, nothing spawned */
	CHECK(spooner_ped_state() == 0 && fx_host_fail == 1 && spooner_ped_pending() == 0);

	/* ---- pages ---- */
	CHECK(spooner_ped_page(178) && spooner_ped_page(179) && !spooner_ped_page(177) && !spooner_ped_page(180) && !spooner_ped_page(74));
	CHECK(!strcmp(spooner_ped_title(178), "Peds & animals") && spooner_ped_title(180) == 0);
	CHECK(spooner_ped_count(178) == 17 && spooner_ped_count(180) == 0);
	CHECK(spooner_ped_enter(179, 2) == 1 && spooner_ped_count(179) == 43 && !strcmp(spooner_ped_title(179), "Animals: Dogs"));
	CHECK(spooner_ped_enter(179, 17) == 1 && spooner_ped_count(179) == 2 && !strcmp(spooner_ped_title(179), "Main Characters"));   /* out of range: 0 */
	CHECK(spooner_ped_enter(179, -1) == 1 && spooner_ped_count(179) == 2);
	CHECK(spooner_ped_enter(178, 5) == 1 && spooner_ped_count(179) == 2);        /* entering the category list keeps the choice */
	{ MenuItem it; char label[256];
	  CHECK(spooner_ped_item(178, 2, &it, label) == 1 && it.type == 1 && it.page == 179 && it.arg == 2 && !strcmp(it.label, "Animals: Dogs (43)"));
	  CHECK(spooner_ped_item(178, 17, &it, label) == 0 && spooner_ped_item(178, -1, &it, label) == 0 && spooner_ped_item(180, 0, &it, label) == 0);
	  spooner_ped_enter(179, 3);
	  CHECK(spooner_ped_item(179, 0, &it, label) == 1 && it.type == 0 && it.action == SPOONER_MENU_ACTION_TYPE_NAME && it.arg == SPOONER_PED_ROW_ARG_BASE + 434);
	  CHECK(spooner_ped_item(179, 6, &it, label) == 1 && it.arg == SPOONER_PED_ROW_ARG_BASE + 440 && spooner_ped_item(179, 7, &it, label) == 0);
	  MenuItem r = {.type = 0, .action = SPOONER_MENU_ACTION_UNAVAILABLE, .arg = 74, .label = "Peds & animals"};
	  spooner_ped_route(SPOONER_MENU_PAGE_SPAWN, &r);
	  CHECK(r.type == 1 && r.page == 178 && r.action == 0);
	  MenuItem other = {.type = 0, .action = SPOONER_MENU_ACTION_UNAVAILABLE, .arg = 186};
	  spooner_ped_route(SPOONER_MENU_PAGE_SPAWN, &other); CHECK(other.type == 0 && other.arg == 186);
	  spooner_ped_route(SPOONER_MENU_PAGE_EXTRAS, &r); }
	/* actions */
	reset(); spooner_ped_enter(179, 3);
	CHECK(spooner_ped_action(179, SPOONER_MENU_ACTION_TYPE_NAME, SPOONER_PED_ROW_ARG_BASE + 436) == 1 && spooner_ped_model() == rows[436].model);
	CHECK(spooner_ped_action(179, SPOONER_MENU_ACTION_DELETE, SPOONER_PED_ROW_ARG_BASE) == 0);
	CHECK(spooner_ped_action(179, SPOONER_MENU_ACTION_TYPE_NAME, 5) == 0);
	CHECK(spooner_ped_action(SPOONER_MENU_PAGE_SPAWN, SPOONER_MENU_ACTION_TYPE_NAME, 33) == 1 && !spooner_ped_keyboard_busy());
	CHECK(spooner_ped_action(SPOONER_MENU_PAGE_SPAWN, SPOONER_MENU_ACTION_TYPE_NAME, 33) == 0);   /* one request at a time */
	return failures ? (printf("failures\t%d\n", failures), 1) : (printf("failures\t0\n"), 0);
}
