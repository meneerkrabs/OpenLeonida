/* Drives the real Vehicle subpage effects (src/vehsub_effects.c) against the fx host stub: every implemented row
 * is switched on and off and the recorded native calls are compared with what v0.6 passes at its call sites. The
 * game seam (vehsub_game_*) is scripted here. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fx.h"
#include "vehsub_effects.h"
#include "vehsub_menu.h"
#include "vehsub_game.h"
#include "tables.h"

/* ---- stand-ins for the open menu's globals and tables ---- */
int32_t g_vsInside = 1, g_vsReplace = 1, g_frame, g_rgbR = 255, g_rgbG, g_rgbB, g_rgbReq, g_rgbZone, g_vsIdx = -1;
uintptr_t g_vsReq;
const VehicleRow kVeh[327] = {
    {0x11111111u, 0x22222222u, 0, 0x0400, 0}, /* row 0: flag 4 (aircraft) */
    {0xdeadbeefu, 0xcafebabeu, 0, 0x0000, 0}, /* row 1: ordinary car */
};

/* ---- scripted game seam ---- */
static uintptr_t s_object = 0x1000;      /* vehicle object for the car of this test */
static uintptr_t s_data = 0x2000;        /* item data */
static uint64_t s_model = 0xcafebabedeadbeefull;
static int s_aircraft, s_class;
static int32_t s_tokens[8];              /* category index -> current token */
static int s_token_lookups;
uintptr_t vehsub_game_vehicle_object(FxEntity veh) { return fx_valid(veh) ? s_object : 0; }
uintptr_t vehsub_game_vehicle_data(uintptr_t object) { (void)object; return s_data; }
int32_t vehsub_game_category_token(uintptr_t data, uint32_t category)
{
	(void)data;
	++s_token_lookups;
	/* The three Finish categories of v0.6 .rodata 0xfaf14, in order. */
	int i = category == 0xc22b0bd3u ? 0 : category == 0x1fd596cbu ? 1 : category == 0xdd9e4400u ? 2 : 7;
	return s_tokens[i];
}
uint64_t vehsub_game_vehicle_model(uintptr_t object) { (void)object; return s_model; }
int vehsub_game_vehicle_is_aircraft(uintptr_t object) { (void)object; return s_aircraft; }
int vehsub_game_vehicle_class(uintptr_t object) { (void)object; return s_object ? s_class : -1; }

/* ---- the stub's record (tests/fx_host_stub.c has no header) ---- */
typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count;
extern uint64_t fx_host_result[4];
extern uint64_t fx_host_rule_handler[16];
extern uint64_t fx_host_rule_result[16][4];
extern int fx_host_rules;
extern int fx_host_ok, fx_host_fail;
void fx_host_reset(void);

static const uint64_t CAR_A[2] = {0xaaaa, 0xbbbb}, CAR_B[2] = {0xcccc, 0xdddd};
static int failures;

#define CHECK(cond)                                                                                                    \
	do {                                                                                                           \
		if (!(cond)) {                                                                                         \
			++failures;                                                                                   \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                         \
		}                                                                                                      \
	} while (0)

static void set_car(const uint64_t slot[2])
{
	fx_host_rule_handler[0] = UINT64_C(0x6eeeb50);
	fx_host_rule_result[0][0] = slot[0];
	fx_host_rule_result[0][1] = slot[1];
	fx_host_rules = 1;
}

static void reset(int in_car)
{
	fx_host_reset();
	memset(s_tokens, 0, sizeof s_tokens);
	s_token_lookups = 0;
	s_object = 0x1000;
	s_data = 0x2000;
	s_model = 0xcafebabedeadbeefull;
	s_aircraft = s_class = 0;
	g_frame = 0;
	g_rgbReq = 0;
	g_rgbZone = 3;
	g_vsIdx = -1;
	g_vsReq = 0;
	g_vehsubFreeze = g_vehsubFire = g_vehsubEngineOn = g_vehsubDrift = g_vehsubInstantStop = g_vehsubCarWeapons = 0;
	g_vehsubHydraulics = g_vehsubCollisionBomb = g_vehsubTrick = g_vehsubSpeedLimiter = g_vehsubAutoDrive = 0;
	g_vehsubStunt = g_vehsubSpin = g_vehsubIndicators = g_vehsubSiren = g_vehsubMuteSiren = g_vehsubSeeThrough = 0;
	g_vehsubRainbow = 0;
	if (in_car) set_car(CAR_A);
	/* Leave every feature without a saved vehicle: one tick on foot undoes what was applied before. */
	set_car((const uint64_t[2]){0, 0});
	vehsub_effects_tick();
	fx_host_reset();
	if (in_car) set_car(CAR_A);
}

/* Clear the recording only; the scripted rules (which car the player is in) stay. */
static void clear(void)
{
	fx_host_count = 0;
	fx_host_ok = fx_host_fail = 0;
}

static int count_calls(uint64_t handler)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; ++i)
		if (fx_host_calls[i].handler == handler) ++n;
	return n;
}

static int call_is(int index, uint64_t handler, int slots, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4)
{
	if (index >= fx_host_count) return 0;
	const FxHostCall* c = &fx_host_calls[index];
	if (c->handler != handler || c->slots != slots) return 0;
	uint64_t want[5] = {a0, a1, a2, a3, a4};
	for (int i = 0; i < slots && i < 5; ++i)
		if (want[i] != (uint64_t)-1 && c->args[i] != want[i]) return 0;
	return 1;
}

static float f32(uint64_t u)
{
	float f;
	memcpy(&f, &u, 4);
	return f;
}

static void test_gradient_and_alpha(void)
{
	int r, g, b;
	struct { int c, r, g, b; } cases[] = {
	    {0, 255, 255, 255}, {20, 0, 0, 255}, {40, 0, 255, 255}, {60, 0, 255, 0},
	    {80, 255, 255, 0},  {100, 255, 0, 0}, {120, 255, 0, 255}, {140, 0, 0, 0},
	    {10, 127, 127, 255}, {35, 0, 191, 255}, {-5, 255, 255, 255}, {400, 0, 0, 0},
	};
	for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
		vehsub_gradient(cases[i].c, &r, &g, &b);
		CHECK(r == cases[i].r && g == cases[i].g && b == cases[i].b);
	}
	CHECK(vehsub_seethrough_alpha(0) == 255);
	CHECK(vehsub_seethrough_alpha(1) == 191);
	CHECK(vehsub_seethrough_alpha(2) == 127);
	CHECK(vehsub_seethrough_alpha(3) == 63);
	CHECK(vehsub_seethrough_alpha(4) == 25);
	CHECK(vehsub_seethrough_alpha(6) == 191); /* v0.6 reads value % 5 */
}

static void test_freeze(void)
{
	reset(1);
	g_vehsubFreeze = 1;
	vehsub_effects_tick();
	CHECK(fx_host_count == 3); /* vehicle-of-ped, SET_ENTITY_VELOCITY(0), freeze on */
	CHECK(call_is(1, UINT64_C(0x6f61490), 4, CAR_A[0], CAR_A[1], 0, 0, -1));
	CHECK(call_is(2, UINT64_C(0x6f641e0), 3, CAR_A[0], CAR_A[1], 1, -1, -1));
	/* On again, nothing changed, not the periodic slot: no new call. */
	clear();
	vehsub_effects_tick();
	CHECK(count_calls(UINT64_C(0x6f641e0)) == 0);
	/* The periodic slot of feature 1 re-applies. */
	clear();
	g_frame = 31;
	vehsub_effects_tick();
	CHECK(count_calls(UINT64_C(0x6f61490)) == 1 && count_calls(UINT64_C(0x6f641e0)) == 1);
	/* Off: unfreeze only (v0.6 skips the velocity call when the value is 0). */
	clear();
	g_vehsubFreeze = 0;
	vehsub_effects_tick();
	CHECK(count_calls(UINT64_C(0x6f61490)) == 0 && count_calls(UINT64_C(0x6f641e0)) == 1);
	CHECK(fx_host_calls[1].args[2] == 0);
	/* On in car A, then car B: unfreeze A, then freeze B. */
	reset(1);
	g_vehsubFreeze = 1;
	vehsub_effects_tick();
	clear();
	set_car(CAR_B);
	vehsub_effects_tick();
	CHECK(fx_host_count == 4);
	CHECK(call_is(1, UINT64_C(0x6f641e0), 3, CAR_A[0], CAR_A[1], 0, -1, -1));
	CHECK(call_is(2, UINT64_C(0x6f61490), 4, CAR_B[0], CAR_B[1], 0, 0, -1));
	CHECK(call_is(3, UINT64_C(0x6f641e0), 3, CAR_B[0], CAR_B[1], 1, -1, -1));
	/* On foot: the undo on B, nothing else. */
	clear();
	set_car((const uint64_t[2]){0, 0});
	vehsub_effects_tick();
	CHECK(fx_host_count == 2 && call_is(1, UINT64_C(0x6f641e0), 3, CAR_B[0], CAR_B[1], 0, -1, -1));
}

static void test_fire(void)
{
	reset(1);
	g_vehsubFire = 1;
	vehsub_effects_tick();
	CHECK(fx_host_count == 3);
	CHECK(call_is(1, UINT64_C(0x6f54230), 2, CAR_A[0], CAR_A[1], -1, -1, -1));
	CHECK(call_is(2, UINT64_C(0x6f54400), 5, CAR_A[0], CAR_A[1], fx_float(1.0f), 0, 0));
	/* Already burning (result bit 0): no second fire call. */
	clear();
	fx_host_rule_handler[1] = UINT64_C(0x6f54230);
	fx_host_rule_result[1][0] = 1;
	fx_host_rules = 2;
	g_frame = 33; /* periodic slot of feature 3 */
	vehsub_effects_tick();
	CHECK(count_calls(UINT64_C(0x6f54230)) == 1 && count_calls(UINT64_C(0x6f54400)) == 0);
	/* Off: v0.6's collision call is deliberately not copied; nothing is sent. */
	clear();
	g_vehsubFire = 0;
	vehsub_effects_tick();
	CHECK(fx_host_count == 1);
}

static void test_engine(void)
{
	reset(1);
	g_vehsubEngineOn = 1;
	vehsub_effects_tick();
	CHECK(fx_host_count == 4);
	CHECK(call_is(1, UINT64_C(0x71c2e80), 3, CAR_A[0], CAR_A[1], 1, -1, -1));
	CHECK(call_is(2, UINT64_C(0x7196ba0), 3, CAR_A[0], CAR_A[1], 2, -1, -1));
	CHECK(call_is(3, UINT64_C(0x719abf0), 5, CAR_A[0], CAR_A[1], 1, 1, 0));
	clear();
	g_vehsubEngineOn = 0;
	vehsub_effects_tick();
	CHECK(fx_host_count == 3);
	CHECK(call_is(1, UINT64_C(0x71c2e80), 3, CAR_A[0], CAR_A[1], 0, -1, -1));
	CHECK(call_is(2, UINT64_C(0x7196ba0), 3, CAR_A[0], CAR_A[1], 0, -1, -1));
	CHECK(count_calls(UINT64_C(0x719abf0)) == 0);
}

static void test_lights_and_look(void)
{
	reset(1);
	g_vehsubSeeThrough = 2;
	g_vehsubSiren = 1;
	g_vehsubMuteSiren = 1;
	g_vehsubIndicators = 1;
	vehsub_effects_tick();
	CHECK(fx_host_count == 6);
	CHECK(call_is(1, UINT64_C(0x6f5ca20), 4, CAR_A[0], CAR_A[1], 127, -1, -1));
	CHECK(call_is(2, UINT64_C(0x71954e0), 3, CAR_A[0], CAR_A[1], 1, -1, -1));
	CHECK(call_is(3, UINT64_C(0x71ade20), 3, CAR_A[0], CAR_A[1], 1, -1, -1));
	CHECK(call_is(4, UINT64_C(0x71b07f0), 4, CAR_A[0], CAR_A[1], 1, 1, -1)); /* hazards: left on, right on */
	CHECK(fx_host_calls[5].handler == UINT64_C(0x71b07f0) && fx_host_calls[5].args[2] == 0 && fx_host_calls[5].args[3] == 1);
	/* Left: left on, right off. Right: left off, right on. Off: both off. */
	const int want[4][2] = {{0, 0}, {1, 1}, {1, 0}, {0, 1}};
	for (int v = 0; v < 4; ++v) {
		clear();
		g_vehsubIndicators = v;
		vehsub_effects_tick();
		CHECK(call_is(1, UINT64_C(0x71b07f0), 4, CAR_A[0], CAR_A[1], 1, (uint64_t)want[v][0], -1));
		CHECK(call_is(2, UINT64_C(0x71b07f0), 4, CAR_A[0], CAR_A[1], 0, (uint64_t)want[v][1], -1));
	}
	/* See-through off: the alpha reset with the entity only. */
	clear();
	g_vehsubSeeThrough = 0;
	vehsub_effects_tick();
	CHECK(call_is(1, UINT64_C(0x6f5f860), 2, CAR_A[0], CAR_A[1], -1, -1, -1));
	CHECK(count_calls(UINT64_C(0x6f5ca20)) == 0);
}

static void test_speed_limiter(void)
{
	reset(1);
	fx_host_rule_handler[1] = UINT64_C(0x6f64340);
	float v[4] = {10.0f, 0.0f, 0.0f, 0.0f};
	memcpy(fx_host_rule_result[1], v, 16);
	fx_host_rules = 2;
	g_vehsubSpeedLimiter = 1; /* 30 km/h = 8.333 m/s */
	vehsub_effects_tick();
	/* 10 > 8.33 + 0.2: target = 10 - 0.25 = 9.75, scale 0.975 */
	CHECK(call_is(1, UINT64_C(0x6f64340), 3, CAR_A[0], CAR_A[1], 0, -1, -1));
	CHECK(call_is(2, UINT64_C(0x6f61490), 4, CAR_A[0], CAR_A[1], fx_xy(9.75f, 0.0f), fx_float(0.0f), -1));
	CHECK(fabsf(f32(fx_host_calls[2].args[2]) - 9.75f) < 1e-5f);
	/* Under the limit: no velocity call. */
	clear();
	v[0] = 8.0f;
	memcpy(fx_host_rule_result[1], v, 16);
	vehsub_effects_tick();
	CHECK(count_calls(UINT64_C(0x6f61490)) == 0);
	/* Aircraft (kVeh flag 4), or class 12..14: untouched. */
	clear();
	v[0] = 50.0f;
	memcpy(fx_host_rule_result[1], v, 16);
	s_aircraft = 1;
	vehsub_effects_tick();
	s_aircraft = 0;
	s_class = 13;
	vehsub_effects_tick();
	s_class = 15;
	vehsub_effects_tick();
	CHECK(count_calls(UINT64_C(0x6f61490)) == 1);
	/* Just above the limit: the target never drops below the limit itself. */
	clear();
	v[0] = 8.55f; /* above limit + margin, below limit + step: clamps to the limit */
	memcpy(fx_host_rule_result[1], v, 16);
	vehsub_effects_tick();
	CHECK(fx_host_count == 3 && fabsf(f32(fx_host_calls[2].args[2]) - 30.0f / 3.6f) < 1e-4f);
	/* Choice Off (0): nothing. */
	clear();
	g_vehsubSpeedLimiter = 0;
	vehsub_effects_tick();
	CHECK(fx_host_count == 1);
}

static void test_paint(void)
{
	reset(1);
	g_vehsubColour = 20;
	vehsub_effects_tick();
	CHECK(g_rgbReq == 1 && g_rgbZone == 0 && g_rgbR == 0 && g_rgbG == 0 && g_rgbB == 255);
	g_rgbReq = 0;
	g_frame = 40; /* Finish refresh slot */
	vehsub_effects_tick();
	CHECK(g_rgbReq == 0); /* unchanged colour: no new request */
	g_vehsubColour = 100;
	g_frame = 1;
	vehsub_effects_tick();
	CHECK(g_rgbReq == 1 && g_rgbR == 255 && g_rgbG == 0 && g_rgbB == 0);
	g_rgbReq = 0;
	set_car(CAR_B);
	vehsub_effects_tick(); /* another car: applied again */
	CHECK(g_rgbReq == 1);
	/* Rainbow: speed 3 waits 72 - 18 = 54 frames per step; the first step is gradient index 21. */
	reset(1);
	g_vehsubRainbow = 1;
	g_vehsubRainbowSpeed = 3;
	for (int i = 0; i < 53; ++i) vehsub_effects_tick();
	CHECK(g_rgbReq == 0);
	vehsub_effects_tick();
	CHECK(g_rgbReq == 1 && g_rgbR == 0 && g_rgbG == 12 && g_rgbB == 255); /* 21: one step (255 / 20) towards cyan */
	g_rgbReq = 0;
	for (int i = 0; i < 54; ++i) vehsub_effects_tick();
	CHECK(g_rgbReq == 1 && g_rgbR == 0 && g_rgbG == 25 && g_rgbB == 255); /* 22: (0 * 2 + 255 * 2) / 20 towards cyan */
	/* Speed 10: twelve frames per step. */
	reset(1);
	g_vehsubRainbow = 1;
	g_vehsubRainbowSpeed = 10;
	for (int i = 0; i < 11; ++i) vehsub_effects_tick();
	CHECK(g_rgbReq == 0);
	vehsub_effects_tick();
	CHECK(g_rgbReq == 1);
	/* On foot nothing is requested. */
	reset(0);
	g_vehsubColour = 60;
	g_vehsubRainbow = 1;
	vehsub_effects_tick();
	CHECK(g_rgbReq == 0);
}

static void test_finish(void)
{
	/* An unchanged Finish (Gloss) never touches the car, not even after a vehicle change. */
	reset(1);
	g_frame = 9;
	vehsub_effects_tick();
	set_car(CAR_B);
	vehsub_effects_tick();
	CHECK(fx_host_count == 2 && s_token_lookups == 0);
	/* Chrome chosen: the pass runs on the ninth tick after the change, then never again. */
	g_vehsubFinish = 6;
	clear();
	/* Eight frames after the change: still nothing; the ninth tick is the pass. */
	for (int i = 0; i < 8; ++i) vehsub_effects_tick();
	CHECK(fx_host_count == 8 && s_token_lookups == 0);
	vehsub_effects_tick();
	CHECK(s_token_lookups == 3);
	CHECK(fx_host_count == 12); /* nine vehicle lookups + three adds, nothing to remove */
	CHECK(call_is(9, UINT64_C(0x7193a60), 3, CAR_B[0], CAR_B[1], 0xd7d4faba, -1, -1));
	CHECK(call_is(10, UINT64_C(0x7193a60), 3, CAR_B[0], CAR_B[1], 0xe82e4e98, -1, -1));
	CHECK(call_is(11, UINT64_C(0x7193a60), 3, CAR_B[0], CAR_B[1], 0x147395c8, -1, -1));
	clear();
	for (int i = 0; i < 30; ++i) vehsub_effects_tick();
	CHECK(fx_host_count == 30 && s_token_lookups == 3);
	/* Gloss chosen while the car wears Matte (finish 2): remove the three Matte tokens, add the Gloss ones. */
	s_tokens[0] = 0x630af3e6;
	s_tokens[1] = 0xf36e3644;
	s_tokens[2] = 0xfe2c6d59;
	g_vehsubFinish = 0;
	clear();
	for (int i = 0; i < 9; ++i) vehsub_effects_tick();
	CHECK(fx_host_count == 15); /* nine vehicle lookups, then the pass: three removes, three adds */
	CHECK(call_is(9, UINT64_C(0x71a0790), 3, CAR_B[0], CAR_B[1], 0x630af3e6, -1, -1));
	CHECK(call_is(10, UINT64_C(0x7193a60), 3, CAR_B[0], CAR_B[1], 0xfb76ceb1, -1, -1));
	CHECK(call_is(11, UINT64_C(0x71a0790), 3, CAR_B[0], CAR_B[1], 0xf36e3644, -1, -1));
	CHECK(call_is(12, UINT64_C(0x7193a60), 3, CAR_B[0], CAR_B[1], 0x6fdfbf3f, -1, -1));
	CHECK(call_is(13, UINT64_C(0x71a0790), 3, CAR_B[0], CAR_B[1], 0xfe2c6d59, -1, -1));
	CHECK(call_is(14, UINT64_C(0x7193a60), 3, CAR_B[0], CAR_B[1], 0xf33fd98e, -1, -1));
	/* The car wears Matte metallic (finish 4) except for the first category: one add. The pass looks at the car
	 * of its own tick (CAR_B here, CAR_A in the last block). */
	s_tokens[0] = 0;
	s_tokens[1] = 0x3afa0810;
	s_tokens[2] = 0x19a3fa89;
	g_vehsubFinish = 4;
	clear();
	for (int i = 0; i < 9; ++i) vehsub_effects_tick();
	CHECK(fx_host_count == 10 && call_is(9, UINT64_C(0x7193a60), 3, CAR_B[0], CAR_B[1], 0x3ec79964, -1, -1));
	/* On foot at the ninth tick, or without item data: no natives. */
	g_vehsubFinish = 1;
	clear();
	for (int i = 0; i < 8; ++i) vehsub_effects_tick();
	set_car((const uint64_t[2]){0, 0});
	vehsub_effects_tick(); /* the ninth, on foot: no pass, but the counter is consumed */
	CHECK(fx_host_count == 9 && s_token_lookups == 9);
	g_vehsubFinish = 2;
	set_car(CAR_A);
	s_data = 0;
	clear();
	for (int i = 0; i < 9; ++i) vehsub_effects_tick();
	CHECK(fx_host_count == 9 && s_token_lookups == 9);
	s_data = 0x2000;
}

static void test_commands(void)
{
	reset(1);
	/* Reset to stock (action 30, arg 1) zeroes the Stance state; arg 0 is not claimed. */
	g_vehsubRideHeight = 5;
	g_vehsubWheelWidthRear = -2;
	g_vehsubTailTint = 3;
	CHECK(!vehsub_effects_action(133, 30, 0));
	CHECK(g_vehsubRideHeight == 5 && g_vehsubFxStatus == VEHSUB_FX_UNSUPPORTED);
	CHECK(vehsub_effects_action(133, 30, 1));
	CHECK(!g_vehsubRideHeight && !g_vehsubWheelWidthRear && !g_vehsubTailTint && !g_vehsubHeadTint);
	CHECK(g_vehsubFxStatus == VEHSUB_FX_DONE && fx_host_ok == 1 && fx_host_fail == 0);
	/* Unsupported pairs return 0 so pad.c keeps its own handling (26 -> g_vsDelete). */
	CHECK(!vehsub_effects_action(132, 26, 0));
	CHECK(!vehsub_effects_action(131, 58, 514));
	CHECK(!vehsub_effects_action(131, 58, 516));
	CHECK(!vehsub_effects_action(131, 58, 534));
	CHECK(!vehsub_effects_action(131, 58, 513));
	CHECK(g_vehsubFxStatus == VEHSUB_FX_UNSUPPORTED);
	/* Clone last car: the last vehicle's model is in the vehicle table -> spawn index. */
	clear();
	set_car(CAR_B); /* includeLast = 1 goes through the same rule */
	g_vsIdx = -1;
	g_vehsubFxStatus = 0;
	CHECK(vehsub_effects_action(131, 58, 533));
	CHECK(g_vehsubFxStatus == VEHSUB_FX_DONE && g_vsIdx == 1 && g_vsReq == 0 && fx_host_ok == 1);
	CHECK(call_is(0, UINT64_C(0x6eeeb50), 3, 0x1111, 0x2222, 1, -1, -1));
	/* Unknown model: the spawn request itself. */
	clear();
	s_model = 0x123456789abcdef0ull;
	CHECK(vehsub_effects_action(131, 58, 533));
	CHECK(g_vehsubFxStatus == VEHSUB_FX_DONE && g_vsIdx == -1 && g_vsReq == 0x123456789abcdef0ull);
	/* No last vehicle. */
	clear();
	set_car((const uint64_t[2]){0, 0});
	CHECK(vehsub_effects_action(131, 58, 533));
	CHECK(g_vehsubFxStatus == VEHSUB_FX_NO_LAST_CAR && fx_host_fail == 1);
	/* The menu entry point refuses foreign pages and passes the handled ones through. */
	CHECK(!vehsub_menu_action(37, 30, 1));
	CHECK(!vehsub_menu_action(135, 30, 1));
	clear();
	CHECK(vehsub_menu_action(133, 30, 1) && fx_host_ok == 1);
}

int main(void)
{
	CHECK(vehsub_spawn_height(10.f, 4, 1) == 9.1f);
	g_vehsubAircraftAir = 1;
	CHECK(vehsub_spawn_height(10.f, 4, 1) == 410.f);
	g_vsInside = 0;
	CHECK(vehsub_spawn_height(10.f, 4, 1) == 9.1f);
	g_vsInside = 1;
	CHECK(vehsub_spawn_height(10.f, 0, 1) == 9.1f);
	CHECK(vehsub_spawn_height(10.f, 8, 1) == 9.1f);
	CHECK(vehsub_spawn_height(10.f, 5, 1) == 9.1f);
	CHECK(vehsub_spawn_height(10.f, 4, 0) == 9.1f);
	g_vehsubAircraftAir = 0;
	test_gradient_and_alpha();
	test_freeze();
	test_fire();
	test_engine();
	test_lights_and_look();
	test_speed_limiter();
	test_paint();
	test_finish();
	test_commands();
	printf("%s (%d failures)\n", failures ? "vehsub effects FAILED" : "vehsub effects ok", failures);
	return failures != 0;
}
