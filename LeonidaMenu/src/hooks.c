#include "menu_lifecycle.h"
#include "globals.h"
#include "natives.h"
#include "noclothing.h"
#include "runtime.h"
#include "tables.h"
#include "teleport.h"
#include "self_focus.h"
#include "self_move.h"
#include "self_camera.h"
#include "self_swim.h"
#include "self_stealth.h"
#include "self_air.h"
#include "self_powers.h"
#include "xhair_style.h"
#include "weapon_loadout.h"
#include "weapon_aimbot2.h"
#include "fun_extra2.h"
#include "fun_bloodgore.h"
#include "fun_pinball.h"
#include "fun_ufo.h"
#include "fun_vehicle.h"
#include "fun_storm.h"
#include "visual.h"
#include "offsets.h"
#include "fun_menu.h"
#include "fun_ped_effects.h"
#include "fun_effects.h"
#include "fun_extra.h"
#include "chaos_more.h"
#include "weapon_gameplay.h"
#include "esp_menu.h"
#include "esp_menu.h"
#include "camera_menu.h"
#include "vehsub_menu.h"
#include "vehx_menu.h"
#include "vehsub_parts.h"
#include "nearby_more.h"
#include "pad.h"
#include "patches_menu.h"

int32_t fun_ped_request_take(void); /* pad.c: the posted Fun "Nearby peds" arg */

// Inlined into script_hook at every tick site that queues a raw sound hash
// (0xe1d, 0x174d, 0x1b03, 0x1ca1, 0x2365, 0x345f, 0x421b). runtime.c keeps the
// same body out of line as sound_hash/sound, so mirror it here to keep the
// per-site hash immediates in script_hook.
static inline void hook_sound(uint32_t hash)
{
	for (int i = 0; i < 4; ++i)
		if (!g_sndQueue[i]) {
			g_sndQueue[i] = hash;
			g_sndDue[i] = (uint32_t)g_frame + 2;
			return;
		}
	((void (*)(uintptr_t, uint32_t, uint32_t, int, int, float))(uintptr_t)GAME_PLAY_SOUND)(
	    GAME_SOUND_MANAGER, hash, GAME_SOUND_BANK, 0, 0, -100.0f);
}

// inlined into script_hook @ 0x5d8–0xb69
static void suppress_controls(const uint32_t* controls, size_t count)
{
	for (size_t i = 0; i < count; ++i) {
		uint32_t control = controls[i];
		if (control == 0x877f1027 || control == 0x8cffe0a1 || control == 0x08bd758c || control == 0x37cdd50f ||
		    control == 0x4989fc43 || control == 0x78114ab3)
			continue;
		nat2(NATIVE_0x11D6124E121B891A, 0, control);
	}
}

// inlined into script_hook @ 0x35a–0x466
static void script_sounds(void)
{
#pragma clang loop unroll(disable)
	for (unsigned i = 0; i < 4; ++i) {
		if (g_sndQueue[i] && (int32_t)((uint32_t)g_frame - g_sndDue[i]) >= 0) {
			((void (*)(float, uintptr_t, uint32_t, uint32_t, int, int))(uintptr_t)GAME_PLAY_SOUND)(
			    -100.0f, 0x0d12ad40u, g_sndQueue[i], 0xc39b8368u, 0, 0);
			dbg_log(5, 0);
			g_sndQueue[i] = 0;
		}
	}
}

// inlined into script_hook @ 0x51c, 0x57e, 0xb6a, 0xc47, 0xc82, 0xcee, 0xd56
static inline uintptr_t hud_if_ready(void)
{
	uintptr_t hud = *(volatile uintptr_t*)(uintptr_t)GAME_HUD_OBJECT;
	return hud && *(volatile uint8_t*)(uintptr_t)GAME_HUD_READY ? hud : 0;
}

// inlined into script_hook @ 0x4b6–0xeae (sound queue tail @ 0xe1d)
static void notification_request(void)
{
	int request = g_nfReq;
	if (!request) return;
	g_nfReq = 0;
	union {
		uint64_t q[24];
		uint32_t d[48];
		uint8_t b[192];
	} data = {0};
	switch (request) {
	case 1: {
		uintptr_t hud = hud_if_ready();
		if (hud)
			((void (*)(uintptr_t, const char*))(uintptr_t)GAME_HELP_TEXT)(
			    hud,
			    "Leonida help text ~BLIP_EMOJI_THUMBS_UP~~n~Press ~INPUT_FRONTEND_ACCEPT~ ~o~orange~s~ ~b~bold~b~");
		break;
	}
	case 2: {
		uintptr_t hud = hud_if_ready();
		if (hud) {
			data.q[10] = (uintptr_t)"Leonida timed help: 10 s ~BLIP_EMOJI_FIRE~";
			data.d[11] = 0xede11bcf;
			data.q[8] = UINT64_C(0x4120000000000004);
			((void (*)(uintptr_t, void*))(uintptr_t)GAME_TIMED_HELP)(hud, &data);
		}
		break;
	}
	case 3: {
		uintptr_t hud = hud_if_ready();
		if (hud)
			((void (*)(uintptr_t, const char*))(uintptr_t)GAME_TICKER_TEXT)(
			    hud, "Leonida ticker: our own text in the game feed");
		break;
	}
	case 4:
	case 5:
	case 6: {
		uintptr_t hud = hud_if_ready();
		if (hud) {
			data.q[0] = 0xa4fb3d0;
			data.q[2] = 0xa4e36d0;
			data.b[0x7d] = 1;
			data.q[16] = 0x0fffffff;
			data.q[18] = (uintptr_t)"Leonida toast";
			data.q[20] = (uintptr_t)"Second line ~INPUT_FRONTEND_ACCEPT~ ~BLIP_EMOJI_FIRE~";
			data.d[11] = request == 4 ? 0x33104e7c : request == 5 ? 0xfdeccf42 : 0x9840eeb7;
			data.q[8] = UINT64_C(0x410000000000000c);
			((void (*)(uintptr_t, void*))(uintptr_t)GAME_TOAST)(hud, &data);
		}
		break;
	}
	case 7: {
		uintptr_t hud = hud_if_ready();
		if (hud) {
			data.q[10] = (uintptr_t)"Leonida game update banner";
			data.d[22] = 0x6ed20db5;
			data.q[8] = UINT64_C(0x40c0000000000003);
			data.d[11] = 0;
			((void (*)(uintptr_t, void*))(uintptr_t)GAME_NOTIFICATION_BANNER)(hud, &data);
		}
		break;
	}
	case 8: {
		uintptr_t hud = hud_if_ready();
		if (hud) {
			data.q[11] = (uintptr_t)"LEONIDA";
			data.q[12] = (uintptr_t)"Central message with our own text";
			data.q[8] = UINT64_C(0x40c0000000000001);
			data.d[11] = 0;
			((void (*)(uintptr_t, void*))(uintptr_t)GAME_CENTRAL_MESSAGE)(hud, &data);
		}
		break;
	}
	case 9: {
		uintptr_t manager = *(volatile uintptr_t*)(uintptr_t)GAME_OBJECTIVE_MANAGER;
		if (manager) {
			((void (*)(uintptr_t, const char*))(uintptr_t)GAME_OBJECTIVE_TEXT)(
			    manager, "Leonida objective: ~o~our own text~s~ at the bottom");
			nat1(NATIVE_0x2138E9FF1666FAAD, 0);
		}
		break;
	}
	case 10:
		nat1(NATIVE_0xD462AAF772414BFB, 4);
		nat0(NATIVE_0xD884BE07200F2BE8);
		break;
	}
	hook_sound(0x45021b6f);
}

// 0x15790
void esp_line(float x0, float y0, float x1, float y1, int color, unsigned alpha)
{
	float dx = x1 - x0, dy = y1 - y0;
	float length;
	float square = __builtin_fmaf(dx, dx, dy * dy);
	__asm__("sqrtss %1, %0" : "=x"(length) : "x"(square));
	if (length < 0.0005f || x0 < -2.0f || x0 > 3.0f || x1 < -2.0f || x1 > 3.0f || y0 < -2.0f || y0 > 3.0f ||
	    y1 < -2.0f || y1 > 3.0f || g_espLeft <= 0)
		return;

	float nx = dx / length, ny = dy / length * 0.5625f;
	float width_square = __builtin_fmaf(nx, nx, ny * ny);
	float width;
	__asm__("sqrtss %1, %0" : "=x"(width) : "x"(width_square));
	width *= (float)g_espPx / 2160.0f;
	float x = (x0 + x1) * 0.5f, y = (y0 + y1) * 0.5f;
	if (g_espOrg >= 0) {
		x -= g_espOrgXY[0];
		y -= g_espOrgXY[1];
	}

	float ax = __builtin_fabsf(dx), ay = __builtin_fabsf(dy);
	float hi = ax > ay ? ax : ay, lo = ax < ay ? ax : ay;
	float angle = 0.0f;
	if (hi != 0.0f) {
		float t = lo / hi, t2 = t * t;
		angle = (((((t2 * -0.0117212f + 0.05265332f) * t2 - 0.11643287f) * t2 + 0.19354346f) * t2 - 0.33262348f) * t2 +
		         0.99997723f) *
		        t;
		if (ax < ay) angle = 1.5707964f - angle;
		if (dx < 0.0f) angle = 3.1415927f - angle;
		if (dy > 0.0f) angle = -angle;
	}

	const EspRgbRow* rgb = &kEspRgb[color];
	uint64_t args[10] = {
	    UINT64_MAX, nat_float(x), nat_float(y), nat_float(length), nat_float(width), nat_float(angle), rgb->r,
	    rgb->g,     rgb->b,       alpha};
	int buffer = (*(volatile uint8_t*)(uintptr_t)GAME_FRAME_BUFFER_INDEX & 1) != 0;
	uintptr_t base = buffer ? GAME_DRAW_BUFFER_1 : GAME_DRAW_BUFFER_0;
	volatile uint32_t* count = (volatile uint32_t*)(uintptr_t)(buffer ? GAME_DRAW_COUNT_1 : GAME_DRAW_COUNT_0);
	uint32_t before = *count;
	(void)nat_call(NATIVE_0xC55C0C33D58CEC75, args, 10);
	if (g_espOrg >= 0 && before < 400 && *count == before + 1)
		*(volatile int32_t*)(base + (uintptr_t)before * 0x50 + 0x30) = g_espOrg;
	--g_espLeft;
}

#include "hook_world.inc"
#include "hook_vehicle.inc"
#include "hook_esp.inc"

// 0x1d0
void script_hook(void);

void script_hook(void)
{
	if (!g_args || g_scriptFrame == g_frame) return;
	g_scriptFrame = g_frame;
	unsigned log_pos = (unsigned)__atomic_fetch_add(&g_hookPos, 1, __ATOMIC_SEQ_CST);
	g_hookLog[log_pos & 63] = 'S';
	if (g_dbgOn == 2) dbg_log(8, 0);

	g_ui_active = (uint32_t)nat0(NATIVE_0x720E1FEEB8C2F549) != 0;
	if (g_open && !g_ui_active) {
		suppress_controls(GTA6_CTL_DPAD_UP, 21);
		suppress_controls(GTA6_CTL_DPAD_DOWN, 16);
		suppress_controls(GTA6_CTL_DPAD_LEFT, 34);
		suppress_controls(GTA6_CTL_DPAD_RIGHT, 38);
		suppress_controls(GTA6_CTL_SQUARE, 58);
		suppress_controls(GTA6_CTL_CIRCLE, 47);
		suppress_controls(GTA6_CTL_CROSS, 54);
	}
	script_sounds();
	teleport_tick();
	/* The loader's tick watchdog reads this word (types.h OL_CTRL_TICKS). It is written here, after teleport_tick() returned, and not in
	 * ol_menu_tick_completed(): that function is linked by host harnesses that have no control block, and a tick that is cut short
	 * (a native that does not come back) must not count as completed. ol_menu_tick_count() only rises once teleport_tick() got as far
	 * as its RPC step, so a stalled value here means a tick that does not complete. */
	*(volatile uint32_t*)((char*)g_args + OL_CTRL_TICKS) = ol_menu_tick_count();
	/* Health & body > Infinite focus en Movement > Super run / Run speed, in de
	 * v0.6-tickvolgorde: het focus-blok (0x9fbe..0xa654) komt vóór Super run
	 * (0xa2bc..0xa75b) in de v0.6 zelf-tick. Elke module heeft zijn eigen poorten. */
	self_focus_tick();
	self_move_tick();
	/* Self > First person / Fast swim / Undetectable: de eigen appliers van deze rijen
	 * (v0.6 .text 0x12b91, 0x404ac en 0x2c301+0x2c627 in FUN_0012c0fe), na
	 * self_effects_tick() uit teleport_tick(). Elke module heeft zijn eigen poorten. */
	self_camera_tick();
	self_swim_tick();
	self_stealth_tick();
	/* Fun "Nearby peds" one-shot rows: take the posted arg first, then tick. */
	{
		int32_t funPedArg = fun_ped_request_take();
		if (funPedArg) (void)fun_ped_effects_action(FUN_MENU_NEARBY_PAGE, 45, funPedArg);
		fun_ped_effects_tick();
	}
	/* Fun world/vehicle/screen rows. Self owns the time scale (shared Self/Fun preset and
	 * ESP override, written in self_effects_tick() from teleport_tick() above): this entry
	 * never writes it, and the ESP slow-motion writer esp_menu_tick stays out. */
	fun_effects_tick_without_time();
	fun_extra_tick();
#ifndef OL_NO_NEW_TICKS
	/* Run the Off edges too: each owner releases its own saved state. */
	xhair_style_tick((uint32_t)g_scriptFrame);
	weapon_loadout_tick();
	weapon_handling_tick();
	fx2_nearby_gravity();
	fx2_hole_tick();
	self_powers_tick();
	fun_pinball_tick();
	fun_bloodgore_tick();
	chaos_more_tick(); /* v0.6 0x130dca.c: planner, ped chaos, massacre, waypoint blasts */
#endif
	/* Self > Walk on water / air, flight: de vier eigen tick-blokken uit v0.6
	 * FUN_0013e60e (sink 0x406be, jetpack 0x3feb3, surface 0x41559, pk 0x40c38).
	 * Psychokinesis krijgt zijn doelwitlijst van de beller; zonder lijst doet hij niets. */
	self_air_sink_tick();
	self_air_jetpack_tick();
	self_air_surface_tick();
	self_air_psychokinesis_tick();
	/* Extras: voertuigmatrix-rijen. De stickbytes komen uit de pad-hook; pad.c levert nog
	 * geen analoge assen, dus 128/128 (midden) tot die er zijn. */
	fun_vehicle_tick(g_padButtons, 128, 128);
	fun_storm_tick();   /* Fun > Chaos: de stormrij, v0.6 scheduler met cadans */
	hello_tick();
	notification_request();
	flood_tick();
	water_tick();
	wind_tick();
	camera_menu_tick();
	postfx_tick();
	time_tick();
	veh_spawn_tick();
#ifndef OL_NO_NEW_TICKS
	fun_ufo_tick();
#endif
	xml_vehicle_apply_tick();
	vehsub_menu_tick(); /* before veh_item_tick so a paint request of the same frame is still consumed by the open colour path */
	veh_item_tick();
	veh_look_tick();
	vehx_menu_tick();
	vehsub_parts_tick(g_padButtons);
	nearby_more_funny_tick(); /* Vehicle Menu > Funny car: Disguise / Height / Disguise my car (v0.6 p177), after the Spooner spawner */
	esp_tick();
	noclothing_tick();
	visual_tick();
	patches_menu_tick();

	if (g_args->probe_trigger == 1) run_probe(g_args);
	if (g_reqUi) {
		g_reqUi = 0;
		nat1(NATIVE_0x4B9BA7B224E42F80, UINT64_C(0xf12c8d5e71c5119b));
		nat1(NATIVE_0x4B9BA7B224E42F80, UINT64_C(0x97af5e91d0cf2a75));
	}
	uint64_t dict = g_reqTxd;
	if (dict) {
		g_reqTxd = 0;
		nat1(NATIVE_0x4B9BA7B224E42F80, dict);
	}
}
