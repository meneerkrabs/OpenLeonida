/* Nine rows that were inert, see nearby_more.h. Transcribed from leonida06-menu.elf (v0.6, .text offsets in the
 * comments); native addresses are the dispatcher constant + 0x400000.
 *
 * What is ported (pure + fx.h): Funny car index map/hash table and the 0x182d68 state machine incl. height reattach,
 * timeouts and car change/release; the strip consumer gate, ring and step compare; the aircraft Z request and the
 * style prep/apply lanes.
 *
 * Still missing (nothing invented, see nearby_more_blocker):
 *  Funny car     queue consumer FUN_001649b1 -> 0x1fd8210 that creates the prop (NmFunnyOps.enqueue) and the reply-ring
 *                scan (find_prop) have no game-side implementation in the port; ops are injected.
 *  Strip rows    the per-ped outfit removal FUN_0015f39c(&handle, -1) (0x5f39c, 0x108 byte frame, ped-info lookups
 *                0x619be/0x5f24b) and the pool-index collector 0x60300 are raw game functions the port does not have.
 *  Aircraft      the port spawn path (veh_spawn_tick) has no Z lane to consume the request.
 *  Random style  token pool builder (0x63de9, 0x6403a/0x6408c/0x64154/0x64185) and raw 0xa9cb50. Spawn customized: same. */
#include "nearby_more.h"
#include "spawn_nearby.h"

static const char* const kBlockers[NM_ROWS] = {
	[NM_FUNNY_DISGUISE] = "prop creation = queue consumer FUN_001649b1 -> 0x1fd8210 is not in the port (enqueue op injected); map + hash + state machine done",
	[NM_FUNNY_HEIGHT] = "reattach done (nm_funny_height / 0x9ed27 sequence); needs the owned prop from Disguise my car",
	[NM_FUNNY_ON] = "state machine done (nm_funny_tick); needs prop creation consumer and reply-ring scan 0x146640 (find_prop op)",
	[NM_STRIP_NEAREST] = "step/ring/gate done; needs outfit removal 0x5f39c(handle,-1) and pool-index scan 0x5b322 (30 m)",
	[NM_STRIP_NEARBY] = "step/ring/gate done; needs outfit removal 0x5f39c and collector 0x60300 over the ped pool",
	[NM_STRIP_LOOP] = "gate + 30-frame re-collect done (spawn_nearby_strip_loop_due); needs outfit removal 0x5f39c",
	[NM_AIRCRAFT_AIR] = "Z request done (nm_air_request); port spawn path has no consumer for .bss 0x141118",
	[NM_RANDOM_STYLE] = "prep/apply lanes done (nm_style_calls); needs token pool builder 0x63de9 + 0xa9cb50",
	[NM_SPAWN_CUSTOM] = "same consumer as Random style, mode 1 (117-entry category table 0xfa250, XML-restore exclusion)",
};

const char* nearby_more_blocker(int row)
{
	return row >= 0 && row < NM_ROWS ? kBlockers[row] : "unknown row";
}

/* ---- Funny car ---- */
/* .rodata 0x1024bc: 12 index bytes into the 16-byte table at .rodata 0xfb260; names at 0xfafe0 + u16 at +8. */
static const uint8_t kFunnyIndex[NM_FUNNY_COUNT] = {0, 1, 45, 39, 21, 19, 31, 25, 17, 35, 20, 12};
static const uint64_t kFunnyHash[NM_FUNNY_COUNT] = {
	0x54fb846b4b7d7821ull, 0x5bf44c7b7cc9fe4full, 0x37dc370ee2ede8fcull, 0xeb20ccf9e20a45e8ull,
	0x94a3f84147ae8483ull, 0x562d22a2b2a59d6aull, 0x2c89e0d0dc2be180ull, 0xe59f5e488a5ed79full,
	0xf58da3b9f8cc282eull, 0xbfbe1f3f93a833ceull, 0xcf1460d522d05a67ull, 0xb76fdf33b290c7eaull,
};
static const char* const kFunnyName[NM_FUNNY_COUNT] = {
	"Bike ramp", "Bowling ramp", "Shipping container", "Giant tyre", "Hay bale", "Dumpster",
	"Sofa", "Piano", "Portable toilet", "Coffin", "Shopping cart", "Dinghy",
};

uint64_t nm_funny_hash(unsigned c) { return c < NM_FUNNY_COUNT ? kFunnyHash[c] : 0; }
const char* nm_funny_name(unsigned c) { return c < NM_FUNNY_COUNT ? kFunnyName[c] : 0; }
unsigned nm_funny_table_index(unsigned c) { return c < NM_FUNNY_COUNT ? kFunnyIndex[c] : 0xffffffffu; }

void nm_funny_spawn_pos(const float a[3], const float b[3], float out[3])
{
	out[0] = a[0] + b[0] * NM_FUNNY_SPAWN_K; /* vfmadd213ps 0x44f0b */
	out[1] = a[1] + b[1] * NM_FUNNY_SPAWN_K;
	out[2] = a[2] + NM_FUNNY_SPAWN_DZ;       /* 0x44f18 */
}

static uint64_t fbits(float v)
{
	union { float f; uint32_t u; } c = {.f = v};
	return c.u;
}

void nm_funny_attach_args(const uint64_t prop[2], const uint64_t car[2], int height_cm, uint64_t args[14])
{
	for (int i = 0; i < 14; i++) args[i] = 0;
	args[0] = prop[0]; args[1] = prop[1];
	args[2] = car[0]; args[3] = car[1];
	args[4] = (uint64_t)(int64_t)-1;                         /* 0x9edb1 */
	args[6] = fbits((float)height_cm / NM_FUNNY_HEIGHT_DIV); /* 0x9ed94..0x9edea */
	args[13] = 2;                                            /* 0x9ee03 */
}

int nm_funny_attach_game(const uint64_t prop[2], const uint64_t car[2], int height_cm)
{
	if (!(prop[0] | prop[1]) || !(car[0] | car[1])) return 0;
	if (prop[0] == car[0] && prop[1] == car[1]) return 0; /* 0x9ed70..0x9ed7b */
	uint64_t out[4], args[14];
	uint64_t detach[4] = {prop[0], prop[1], 1, 1};
	uint64_t prep[5] = {prop[0], prop[1], 0, 1, 0};
	nm_funny_attach_args(prop, car, height_cm, args);
	fx_native(NM_N_DETACH, detach, 4, out);
	fx_native(NM_N_ATTACH_PREP, prep, 5, out);
	fx_native(NM_N_ATTACH, args, 14, out);
	return 1;
}

static int same(const uint64_t a[2], const uint64_t b[2]) { return a[0] == b[0] && a[1] == b[1]; }
static int has(const uint64_t a[2]) { return (a[0] | a[1]) != 0; }

static void funny_release(NmFunny* s, const NmFunnyOps* o)
{
	if (o->release) o->release(o->ctx);          /* 0x9aee5: detach + clear 0x182d98.. */
	s->prop[0] = s->prop[1] = 0; s->car[0] = s->car[1] = 0;
	if (s->state == NM_FUNNY_REPLY_STATE) s->state = 0; /* 0x9af22 */
	s->car_flag = 0; s->token = 0;
}

int nm_funny_height(NmFunny* s, const NmFunnyOps* o, int height)
{
	if (!has(s->prop) || s->height_cached == height) return 0; /* 0x43f0d..0x43f19 */
	if (!o->prop_valid(o->ctx, s->prop)) return 0;               /* 0x43f22..0x43f2a */
	s->height_cached = height;                                   /* 0x9ed47 stores it first */
	if (!o->attach(o->ctx, s->prop, s->car, height)) {           /* 0x43f2c, 0x43f31: eax == 0 -> release */
		funny_release(s, o); s->toggle = 0;
	}
	return 1;
}

int nm_funny_tick(NmFunny* s, const NmFunnyOps* o, const uint64_t cur[2], int toggle, unsigned choice, int height,
		  uint32_t tick, const float base[3], int long_mode)
{
	int calls = 0;
	s->toggle = toggle;
	if (has(s->prop)) {
		/* owned prop exists */
		if (!toggle) { funny_release(s, o); calls++; }                         /* 0x43e9e..0x43eac */
		else if (!has(cur) || same(cur, s->car)) {                            /* 0x43ecf */
			if (nm_funny_height(s, o, height)) calls++;
		} else { funny_release(s, o); s->toggle = 0; calls++; }               /* 0x43e8a: other car */
	} else if (toggle) {
		if (!has(cur)) {                                                       /* 0x43f3b */
			s->toggle = 0; o->notify(o->ctx, 6); calls++;                       /* "Get in a vehicle" */
		} else { s->car[0] = cur[0]; s->car[1] = cur[1]; }                    /* 0x43eba */
	}
	/* creation: only while the car is set and no request is in flight, .text 0x44eed..0x44f8a */
	if (s->toggle && has(s->car) && !has(s->prop)) {
		if (s->state == 0) {
			float pos[3] = {base[0], base[1], base[2]};
			unsigned ch = choice < NM_FUNNY_COUNT ? choice : 0;
			if (o->enqueue(o->ctx, kFunnyHash[ch], pos, kFunnyName[ch])) {     /* 0x451ba: FUN_001649b1 */
				s->state = NM_FUNNY_REPLY_STATE; s->life = 0; s->wait = 0;      /* 0x451d2..0x451f8 */
				s->token = tick + 1;                                            /* 0x45207 */
			} else if (++s->wait > (long_mode ? 600u : NM_FUNNY_WAIT_ON)) {   /* 0x44f44..0x44f68 */
				s->wait = 0; o->notify(o->ctx, 6); funny_release(s, o); s->toggle = 0;
			}
			calls++;
		} else {
			uint64_t found[2] = {0, 0};
			if (o->find_prop(o->ctx, kFunnyHash[choice < NM_FUNNY_COUNT ? choice : 0], base, found)) {
				s->prop[0] = found[0]; s->prop[1] = found[1];                   /* 0x44069..0x44093 */
				s->state = 0;
				s->height_cached = height;
				if (!o->attach(o->ctx, s->prop, s->car, height)) { funny_release(s, o); s->toggle = 0; o->notify(o->ctx, 6); }
				calls++;
			} else if (++s->life > (long_mode ? 1800u : NM_FUNNY_LIFE)) {      /* 0x4416a..0x4418e */
				s->state = 0; o->notify(o->ctx, 6); funny_release(s, o); s->toggle = 0; calls++;
			}
		}
	}
	return calls;
}

/* ---- Strip rows ---- */
int nm_strip_gate(const NmStrip* s, uint32_t tick, int a, int b, int c, int d)
{
	if (!s->oneshot && !s->loop) return 0;                 /* 0x24d8..0x24e8 */
	if (tick - s->last_step < NM_STRIP_STEP_FRAMES) return 0; /* 0x24ee..0x24fd, unsigned jb */
	return !(a || b || c || d);                            /* 0x2503..0x2531 */
}

int nm_strip_fresh(const NmStrip* s, uint32_t id)
{
	for (unsigned i = 0; i < NM_STRIP_RING; i++)
		if (s->ring[i] == id) return 0;                    /* 0x61e50..0x61e60 */
	return 1;
}

void nm_strip_push(NmStrip* s, uint32_t id)
{
	s->ring[s->cursor & 0xffu] = id;                       /* 0x268a..0x2690 */
	s->cursor++;
}

int nm_strip_apply(uint32_t step_word, unsigned type_byte)
{
	if (step_word == NM_STRIP_STEP_DONE) return 0;         /* 0x2676 */
	if ((uint8_t)(type_byte - 1u) < 2u) return 0;          /* 0x269a: decb, cmpb $2, jb */
	return 1;
}

int nm_strip_model_ok(uint32_t w) { return w == NM_STRIP_MODEL_MARK; }

int nm_strip_collect(const NmStrip* s, float radius_m, uint32_t (*get_id)(FxEntity), FxEntity* out, int max)
{
	FxEntity all[32];
	int n = fx_nearby_peds(radius_m, all, 32), k = 0;
	for (int i = 0; i < n && k < max; i++)
		if (nm_strip_fresh(s, get_id(all[i]))) out[k++] = all[i];
	return k;
}

/* ---- Spawn options ---- */
void nm_air_request(uint64_t model, int toggle, int busy, int guard, const float pos[3], float out[3], NmAirReq* r)
{
	r->dz = spawn_nearby_aircraft_dz(model, toggle, busy, guard);
	r->apply = r->dz != 0.0f;
	out[0] = pos[0]; out[1] = pos[1]; out[2] = pos[2] + r->dz; /* .bss 0x141118 = z + dz */
}

int nm_style_calls(uint32_t token, uint32_t saved, uint64_t v0, uint64_t v1, uint64_t args[2][3])
{
	int n = 0;
	if (token != saved) {                                  /* 0x63bb1 only when the saved token differs */
		spawn_nearby_style_args(v0, v1, token, args[n]); n++;
	}
	spawn_nearby_style_args(v0, v1, token, args[n]); n++;  /* 0x63bd2 */
	return n;
}
