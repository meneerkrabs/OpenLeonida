#include "world_weather.h"
#include "fx.h"
#include "globals.h"
#include "natives.h"

static uint32_t s_held, s_due;

/* SET_WEATHER_TYPE 0x01F6A4A5A6E8B0E5 (handler 0x6fc52e0), 7 slots,
 * {hash, 1, hold, 0, 0, 0, 1}: de exacte v0.6-aanroep (disasm 0x19f5..0x1a69,
 * slotconstanten uit 0x2f8a0 van het v0.6-menu). Niet afwijken zonder een
 * nieuwe v0.6-meting. */
static void world_weather_apply(uint32_t hash)
{
	uint64_t args[7] = {hash, 1, (uint64_t)(g_wxHold != 0), 0, 0, 0, 1};
	fx_native(NATIVE_0x01F6A4A5A6E8B0E5, args, 7, 0);
}

int world_weather_tick(void)
{
	const int32_t req = g_wxReq;
	if (req) g_wxReq = 0;
	if (req == (int32_t)WORLD_WEATHER_REQUEST_RESET) {
		s_held = 0;
		/* CLEAR_WEATHER_TYPE_PERSIST 0xECE1B51627A201A3 (handler 0x6fcc050), 0 slots,
		 * de v0.6 "Natural weather"-aanroep. */
		fx_native(NATIVE_0xECE1B51627A201A3, 0, 0, 0);
		return 1;
	}
	if (req) {
		s_held = (uint32_t)req;
		s_due = (uint32_t)g_frame + WORLD_WEATHER_HOLD_PERIOD;
		world_weather_apply(s_held);
		return 1;
	}
	if (g_wxHold && s_held && (int32_t)((uint32_t)g_frame - s_due) >= 0) {
		s_due = (uint32_t)g_frame + WORLD_WEATHER_HOLD_PERIOD;
		world_weather_apply(s_held);
	}
	return 0;
}

uint32_t world_weather_held(void)
{
	return s_held;
}
