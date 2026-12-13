/* Spawn options / Nearby strip rows, see spawn_nearby.h. Transcribed from leonida06-menu.elf (v0.6); native addresses
 * are the v0.6 dispatcher constant + 0x400000 (tools/v06_port.py --verify). No game access in this file.
 *
 * Blockers (inert rows) - each names the missing building block, nothing is invented:
 *  Aircraft air   Z delta + guard are transcribed (spawn_nearby_aircraft_dz); missing is the spawn-position consumer:
 *                 v0.6 stores pos.z + dz into .bss 0x141118 (.text 0x6054..0x6061) for the spawn request 0x141040.. which
 *                 the port's spawn path (veh_spawn_tick) does not take.
 *  Random style   timer and consumer test transcribed; the consumer FUN_000639e5(&0x141060, 0) needs the token pool
 *                 builder (.text 0x63de9 collector, pool helpers 0x6403a/0x6408c/0x64154/0x64185) and the raw game
 *                 function 0xa9cb50 (vehicle info from id +0x9c); no port equivalent.
 *  Spawn custom   same consumer FUN_000639e5(&0x141060, 1): category order is the 117-entry table at .rodata 0xfa250
 *                 and the XML-restore exclusion lives in the unported builder.
 *  Strip nearest  action 52/8 -> .text 0x14daf scan (pool .text 0x5b322, radius 30 m, type 3, model-info skip 0xf6a70676)
 *                 then the per-ped strip via 0x18d8 / 0x61e7c / ring .bss 0x13cf20: needs the per-model outfit removal
 *                 (ped info +0x20 lookups) that the port does not have; fx_nearby_peds has no pool-index API.
 *  Strip nearby   action 52/11 -> collector FUN_00060300 (radius .data 0x1186ac, 32 nearest, 600 slots) + consumer
 *                 .text 0x24bb..0x26d8: same missing outfit removal.
 *  Strip loop     reader of .bss 0x13cf10 is .text 0x24e1 (consumer gate) and .text 0x219b9 (re-collect every 30 frames);
 *                 Off = gate falls back to the one-shot flag .bss 0x139700. Same missing outfit removal. */
#include "spawn_nearby.h"

static const char* const kBlockers[SN_ROWS] = {
	[SN_AIRCRAFT_AIR] = "needs spawn-position consumer for pos.z+400 (v0.6 .bss 0x141118 into request 0x141040); port spawn path has no Z lane",
	[SN_RANDOM_STYLE] = "needs style token pool builder (v0.6 0x63de9 + 0x6403a/0x6408c/0x64154/0x64185) and raw game fn 0xa9cb50",
	[SN_SPAWN_CUSTOM] = "needs same FUN_000639e5 mode 1: 117-entry category table 0xfa250 and XML-restore exclusion in the unported builder",
	[SN_STRIP_NEAREST] = "needs per-model outfit removal (v0.6 0x18d8/0x61e7c, ring 0x13cf20) and a ped pool-index scan (0x5b322)",
	[SN_STRIP_NEARBY] = "needs same outfit removal as Strip nearest plus collector 0x60300 over the ped pool",
	[SN_STRIP_LOOP] = "needs same outfit removal; gate 0x13cf10 read at 0x24e1 / 0x219b9 is transcribed (spawn_nearby_strip_loop_due)",
};

const char* spawn_nearby_blocker(int row)
{
	return row >= 0 && row < SN_ROWS ? kBlockers[row] : 0;
}

/* .rodata 0xf1e30 + 218*16 .. 326*16: first 8 bytes of each 16-byte entry = model hash. */
static const uint64_t kAircraft[SN_AIR_COUNT] = {
	0x964e35f77d2e6f77ull, 0x27169b29eb40b641ull, 0x785d0aefe4dfabbbull,
	0xa63baa8e11cbbcffull, 0x82626dc593d0a997ull, 0x7261f9eaa39b720eull,
	0x58fc7079f9a30abaull, 0xa71a14de62abc578ull, 0x1b71d2901009eb57ull,
	0x82db2b6c2c21a79aull, 0x8be72b3190f3264eull, 0xd1ac77f0e14dbc67ull,
	0xc4b9356855245200ull, 0x719e595bd68e4625ull, 0xa10bb1f7eda7d841ull,
	0x01707a893e970344ull, 0xafbe251620daf34dull, 0xa44599a225b944eeull,
	0xf9c61f0e90752bedull, 0x67a1cbfe0addfd54ull, 0xe083106878133705ull,
	0x6c0088be0b1440a1ull, 0xa12d0adfb58e0bc1ull, 0x3b0670bea7102573ull,
	0x4987c27afc041e6dull, 0x0bb9fdefc4bde3dbull, 0x9f174535f0776a5bull,
	0x3e44c05a19e2ebbdull, 0x833f7939ecb6a4e3ull, 0x4f0a932de35a0e73ull,
	0xb1aabbe379e6c06bull, 0xddef8843112b2f92ull, 0x813b4b530e463889ull,
	0xa2d98d0bff75babbull, 0x585d8e38d55ed8b4ull, 0x449a8943a9da8b26ull,
	0x2e5f37f8732e594full, 0xd9dfb2a33dcc6cd0ull, 0xefa16c1fc306c197ull,
	0xbd6121ad56729dc4ull, 0x37bbc46694970469ull, 0xeebae6ad3830e800ull,
	0x684a6b97b6b0ac27ull, 0x04183f18c5bb63b7ull, 0x8b94586263ca99c1ull,
	0x49bcb0cd2d5cee43ull, 0x8fdcf2bd589c7ca0ull, 0x2559ba9e0e35b891ull,
	0x090032e09079f6feull, 0xfda9bea1d416f987ull, 0xdb4399e43a1c19deull,
	0xf93024c990fa5beeull, 0x81641535832fbd74ull, 0xc5d7b9cd1ca9d5deull,
	0x14a504b2366c4081ull, 0xf3482f1c2bba4f6full, 0xa8e5b3b75595f855ull,
	0x4b82320cc5293143ull, 0xf5ccdb992ca0bfd0ull, 0x7859cdc26928ce2dull,
	0xb961de72c18edf77ull, 0x384976e3228fb145ull, 0xef09b242b682b9a9ull,
	0x1e24e10baa8f013aull, 0x3cbd42c50f146e14ull, 0x61e7a0a5901b7f5cull,
	0x87b4c6dc5b0f23aeull, 0x93081c85322f5e40ull, 0xe335f1738a073febull,
	0x2d3ad15fd56bcbc0ull, 0x7f6580222551992eull, 0x3f0d910b190db6fcull,
	0x812159b63354bdf5ull, 0x95419d130db9cfc8ull, 0x5206c866c9a12887ull,
	0x36a5593334cf0b3aull, 0xc6046e50d9aab079ull, 0xb237161f01b3a9adull,
	0x3d4c96a3b2bd14feull, 0x5e5e5958d4ad69d2ull, 0xe9c20f736c4eca84ull,
	0x8ab3b730a31fa764ull, 0x1ae7fb9402b19c09ull, 0xc7d11853c8f8ddbdull,
	0x1d8b67fc5923e749ull, 0x4b07db8965f39ab4ull, 0x482842f930e9cb85ull,
	0x524ee43f28963650ull, 0xe629c6719a92536full, 0xdb8cb92a4cba3353ull,
	0x590d9a862b150f3bull, 0xddaeb6deb3f0cbdaull, 0x2e6077a8514a5f6cull,
	0xfe29572e616c25adull, 0x7d26acdbd3bcb481ull, 0xfd51227d82adb62full,
	0x8fff5e427eb5b1ceull, 0x8970c692a0dae75cull, 0x15a062e3fd993486ull,
	0x7b4e1d9f1cb85552ull, 0x36d5b35f2db4decfull, 0xb93e52d4dd9036ffull,
	0x2b33b0680b745963ull, 0x9d6ce81487aafe39ull, 0x64784d26585b4c19ull,
	0x9c1ef98e53d915cfull, 0x0d9ca116d9c1b64aull, 0xfc6d3606fce5c4b4ull,
	0xdded95fd84dec483ull,
};

uint64_t spawn_nearby_aircraft_hash(unsigned i)
{
	return i < SN_AIR_COUNT ? kAircraft[i] : 0;
}

float spawn_nearby_aircraft_dz(uint64_t model, int toggle, int busy, int inside_guard)
{
	if (!toggle || busy || inside_guard) return 0.0f; /* .text 0x603a, 0x6043, 0x6047..0x604e */
	for (unsigned i = 0; i < SN_AIR_COUNT; i++)
		if (kAircraft[i] == model) return SN_AIR_ZDELTA; /* .text 0x6342 match, 0x6a87 index >= 218 */
	return 0.0f;
}

void spawn_nearby_style_timers(uint32_t frame, int random_style, int spawn_custom, uint32_t* due_style, uint32_t* due_custom)
{
	*due_style = random_style ? ((frame + SN_STYLE_DELAY_RANDOM) | 1u) : 0u; /* 0x16ec6..0x16ee0 */
	*due_custom = 0;
	if (spawn_custom) /* 0x16ee6..0x16f0e */
		*due_custom = (frame + (random_style ? SN_STYLE_DELAY_CUSTOM_RANDOM : SN_STYLE_DELAY_CUSTOM)) | 1u;
}

int spawn_nearby_style_due(uint32_t frame, uint32_t due)
{
	return due != 0 && (int32_t)(frame - due) >= 0; /* cmpl %eax,%ecx; js */
}

void spawn_nearby_style_args(uint64_t veh0, uint64_t veh1, uint32_t token, uint64_t args[3])
{
	args[0] = veh0;
	args[1] = veh1;
	args[2] = token;
}

float spawn_nearby_strip_radius_sq(int radius_m)
{
	if (radius_m > SN_STRIP_RADIUS_CAP) return SN_STRIP_RADIUS_CAP_SQ; /* 0x60360..0x60367 */
	return (float)radius_m * (float)radius_m;                          /* 0x60371..0x60379 */
}

int spawn_nearby_strip_loop_due(uint32_t frame, uint32_t last_collect)
{
	return frame - last_collect >= SN_STRIP_LOOP_FRAMES; /* 0x219b9..0x219c8, unsigned jb */
}
