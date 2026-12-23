/* Nine rows that were inert, see nearby_more.h. Transcribed from leonida06-menu.elf (v0.6, .text offsets in the
 * comments); native addresses are the dispatcher constant + 0x400000.
 *
 * What is ported (pure + fx.h): Funny car index map/hash table and the 0x182d68 state machine incl. height reattach,
 * timeouts and car change/release, since round 4 also live through nearby_more_funny_tick on the port's own blocks
 * (Spooner creator, UFO attach helpers; see the block at the end of this file); the strip consumer gate, ring and
 * step compare; the aircraft Z request and the style prep/apply lanes.
 *
 * Still missing (nothing invented, see nearby_more_blocker):
 *  Funny car     v0.6's own queue consumer FUN_001649b1 -> 0x1fd8210 and reply-ring scan 0x146640; the live row
 *                takes the prop from the Spooner creator and the request's own result instead.
 *  Strip rows    the per-ped outfit removal FUN_0015f39c(&handle, -1) (0x5f39c, 0x108 byte frame, ped-info lookups
 *                0x619be/0x5f24b) and the pool-index collector 0x60300 are raw game functions the port does not have.
 *  Aircraft      the port spawn path (veh_spawn_tick) has no Z lane to consume the request.
 *  Random style  token pool builder (0x63de9, 0x6403a/0x6408c/0x64154/0x64185) and raw 0xa9cb50. Spawn customized: same. */
#include "nearby_more.h"
#include "spawn_nearby.h"
#include "fx.h"
#include "offsets.h"
#include "globals.h"
#include "spooner_spawn.h"
#include "vehsub_menu.h"

static const char* const kBlockers[NM_ROWS] = {
	[NM_FUNNY_DISGUISE] = "live through nearby_more_funny_tick on the Spooner creator; v0.6 queue FUN_001649b1 and reply ring 0x146640 not ported",
	[NM_FUNNY_HEIGHT] = "live: nm_funny_height reattaches the owned prop (0x9ed27); no prop until Disguise my car delivers one",
	[NM_FUNNY_ON] = "live through nearby_more_funny_tick: Spooner creator instead of FUN_001649b1, request result instead of the reply ring, the prop is detached not deleted on release",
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

/* ======================================================================== Disguise my car, the live row
 * v0.6 .text 0x43dc2..0x44f8a (the car query, the visibility check 0x43e21, the machine nm_funny_tick and the
 * creation 0x44eed..0x44f8a). The three rows of kVehsubFunny feed it: Disguise picks the prop hash of the
 * transcribed table (kFunnyHash), Height (cm) is the attach height, Disguise my car is the toggle.
 * The blocks v0.6 takes from its own menu code are replaced by blocks this port already runs; nothing is
 * invented:
 *   - the prop comes from the Spooner creator (spooner_spawn_request_loose_at -> game 0x1fd8210), the path of
 *     spawn_moving.c and fun_ufo.c, not from the four-slot queue FUN_001649b1: a busy Spooner is v0.6's full
 *     queue (0x44f44..0x44f68, 300 frames then the fail sound) and the reply-ring scan 0x43f8e is the
 *     request's own result (a new object id whose model key is the prop), as in fun_ufo.c;
 *   - the spawn base 0x44ef2..0x44f30 (car position, 6 m back, 0.9 m down) takes "back" from the seated
 *     player's forward (local ped +0x50/+0x54, the read the Spooner creator uses), not from 0x9af4f;
 *   - the car is hidden with SET_ENTITY_VISIBLE (0x440fc) only after IS_ENTITY_VISIBLE said it was visible
 *     (0x43e21: an invisible car is someone else's, the row refuses with the fail sound), and shown again on
 *     every way out (0x9af15): toggle off, other car, no car;
 *   - on release the prop is detached and stays in the world as the Spooner object it is (the Spooner remove
 *     rows delete it); the release body of 0x9aee5 is not transcribed here.
 * Port guards the v0.6 words do not have: the message row 6 (here the fail sound) sounds once per toggle
 * period while the player is on foot, an owned prop that no longer resolves is dropped so the row recreates
 * it, and a pending request is forgotten (the car shown at once) when the toggle goes off during the
 * creation wait. */
#define NM_N_PED_FORWARD 0x50 /* local ped +0x50/+0x54: float[2] forward, spooner_spawn.c player_forward */
static NmFunny s_funny;
static uint32_t s_funny_spawn_id;      /* the Spooner object id before our request (fun_ufo.c s_spawn_id) */
static int s_funny_hidden;             /* we hid the car in s_hidden_car */
static FxEntity s_hidden_car;
static FxEntity s_refused;             /* the car that was already invisible: one fail sound per car */
static int s_funny_notified;           /* the on-foot message of this toggle period has sounded */
static int s_funny_base_ok;

static int nm_ptr_ok(uint64_t p) { return (p & 7u) == 0 && p >= 0x10000u && p < 0x800000000000ull; }

static int funny_enqueue(void* ctx, uint64_t hash, const float pos[3], const char* name)
{
	(void)ctx; (void)name;
	if (!hash || !s_funny_base_ok) return 0; /* no car position: the request would land at the origin */
	s_funny_spawn_id = spooner_spawn_object_id(); /* noted before the request clears the result */
	return spooner_spawn_request_loose_at(hash, pos) ? 1 : 0;
}

static int funny_find(void* ctx, uint64_t hash, const float pos[3], uint64_t out[2])
{
	(void)ctx; (void)pos;
	if (spooner_spawn_state() != SPOONER_SPAWN_IDLE) return 0;
	uint32_t id = spooner_spawn_object_id();
	if (!id || id == s_funny_spawn_id) return 0; /* nothing new: the previous result stays */
	uint64_t h[2] = {0, 0};
	spooner_spawn_handle(h);
	if (!(h[0] | h[1])) return 0;
	uintptr_t obj = fx_entity_from_handle(h);
	/* fun_ufo.c model_of (FUN_0015cdff): object +0x20 is the model info, +0x60 the model key */
	if (!nm_ptr_ok(obj)) return 0;
	uintptr_t info = (uintptr_t)fx_read64(obj + 0x20u);
	if (!nm_ptr_ok(info) || fx_read64(info + 0x60u) != hash) return 0;
	out[0] = h[0]; out[1] = h[1];
	return 1;
}

static int funny_prop_valid(void* ctx, const uint64_t prop[2])
{
	(void)ctx;
	return nm_ptr_ok(fx_entity_from_handle(prop)); /* FUN_0015bae8 of the handle */
}

static int funny_attach(void* ctx, const uint64_t prop[2], const uint64_t car[2], int height_cm)
{
	(void)ctx;
	return nm_funny_attach_game(prop, car, height_cm); /* 0x9ed27: detach, prep, the 14-slot attach */
}

static void funny_show_car(void)
{
	if (!s_funny_hidden) return;
	if (nm_ptr_ok(fx_entity_from_handle(s_hidden_car.slot))) {
		uint64_t out[4] = {0, 0, 0, 0};
		const uint64_t show[3] = {s_hidden_car.slot[0], s_hidden_car.slot[1], 1};
		fx_native(NM_N_CAR_FLAG, show, 3, out); /* 0x9af15 */
	}
	s_funny_hidden = 0;
	s_hidden_car = (FxEntity){{0, 0}};
}

static void funny_op_release(void* ctx)
{
	NmFunny* s = ctx;
	if ((s->prop[0] | s->prop[1]) && nm_ptr_ok(fx_entity_from_handle(s->prop))) {
		uint64_t out[4] = {0, 0, 0, 0};
		const uint64_t detach[4] = {s->prop[0], s->prop[1], 1, 1};
		fx_native(NM_N_DETACH, detach, 4, out); /* 0x9aee5: the prop leaves the car, it stays a Spooner object */
	}
}

static void funny_notify(void* ctx, int sound)
{
	(void)ctx; (void)sound;
	if (s_funny_notified) return; /* v0.6 sets a message row every tick on foot; one sound per toggle period */
	s_funny_notified = 1;
	fx_sound_fail(); /* 0x5c645(6): the port's refusal sound (fun_ufo.c) */
}

static const NmFunnyOps s_funny_ops = {funny_find, funny_prop_valid, funny_enqueue, funny_attach, funny_op_release,
                                       funny_notify, &s_funny};

/* The spawn base of 0x44ef2..0x44f30 from the car's position and the seated player's forward. */
static void funny_base(FxEntity car, float base[3])
{
	FxVec3 pos;
	s_funny_base_ok = 0;
	base[0] = base[1] = base[2] = 0.0f;
	if (!fx_coords(car, &pos)) return;
	float fwd[3] = {0.0f, 1.0f, 0.0f}; /* spooner_spawn.c: a forward shorter than 0.01 falls back to (0, 1) */
	uintptr_t ped = (uintptr_t)fx_read64(GAME_LOCAL_PED_POINTER);
	if (nm_ptr_ok(ped)) {
		uint64_t raw = fx_read64(ped + NM_N_PED_FORWARD);
		__builtin_memcpy(fwd, &raw, 8);
		if (!(fwd[0] * fwd[0] + fwd[1] * fwd[1] >= 0.0001f)) { fwd[0] = 0.0f; fwd[1] = 1.0f; }
	}
	float a[3] = {pos.x, pos.y, pos.z};
	nm_funny_spawn_pos(a, fwd, base);
	s_funny_base_ok = 1;
}

static void funny_step(int toggle, const uint64_t cur[2], const float base[3])
{
	nm_funny_tick(&s_funny, &s_funny_ops, cur, toggle, (unsigned)g_vehsubDisguise, g_vehsubHeight, (uint32_t)g_frame,
	              base, 0);
}

void nearby_more_funny_tick(void)
{
	int toggle = g_vehsubDisguiseOn != 0;
	int owned = (s_funny.prop[0] | s_funny.prop[1]) != 0 || s_funny.state != 0 || s_funny_hidden;
	if (!toggle && !owned) { /* nothing asked and nothing owned: no game call */
		s_refused = (FxEntity){{0, 0}};
		s_funny_notified = 0;
		return;
	}
	FxEntity ped;
	if (!fx_player(&ped)) return;  /* keep what we own; it is released once the player is back */
	uint64_t out[4] = {0, 0, 0, 0};
	const uint64_t ask[3] = {ped.slot[0], ped.slot[1], 0};
	fx_native(NM_N_GET_PED_VEHICLE, ask, 3, out); /* 0x43dc2 */
	uint64_t cur[2] = {out[0], out[1]};
	int in_car = (cur[0] | cur[1]) != 0;
	const float none[3] = {0.0f, 0.0f, 0.0f};
	float base[3] = {0.0f, 0.0f, 0.0f};

	/* Port guard, not in v0.6's words: an owned prop that no longer resolves is dropped at once (nothing to
	 * detach) so the row recreates the prop on this tick, instead of keeping a dead handle the machine never
	 * revisits. The car stays hidden meanwhile: the row is still on. */
	if ((s_funny.prop[0] | s_funny.prop[1]) && !funny_prop_valid(0, s_funny.prop)) {
		s_funny.prop[0] = s_funny.prop[1] = 0;
		s_funny.car[0] = s_funny.car[1] = 0;
		s_funny.state = 0;
	}

	/* 0x43e21, at the start: only a visible car is ours to hide; an invisible one is someone else's and the
	 * row releases and refuses it once (one fail sound per car). */
	if (toggle && in_car && !s_funny_hidden && !(s_refused.slot[0] == cur[0] && s_refused.slot[1] == cur[1])) {
		uint64_t vis[4] = {0, 0, 0, 0};
		fx_native(NM_N_CHECK, cur, 2, vis);
		if (!(vis[0] & 1u)) {
			funny_step(0, cur, none);
			s_refused.slot[0] = cur[0]; s_refused.slot[1] = cur[1];
			fx_sound_fail();
			return;
		}
		const uint64_t hide[3] = {cur[0], cur[1], 0};
		fx_native(NM_N_CAR_FLAG, hide, 3, out); /* 0x440fc */
		s_funny_hidden = 1;
		s_hidden_car = (FxEntity){{cur[0], cur[1]}};
	}
	if (in_car) funny_base((FxEntity){{cur[0], cur[1]}}, base);
	int same_car = in_car && cur[0] == s_hidden_car.slot[0] && cur[1] == s_hidden_car.slot[1];
	/* v0.6 0x43ecf: on foot the row keeps the prop on the disguised car (the height path only) */
	funny_step(toggle, in_car ? cur : (const uint64_t[2]){0, 0}, in_car ? base : none);
	/* 0x9af15 on every way out: toggle off or another car. No car keeps the disguise (v0.6 0x43ecf); the
	 * machine's own releases while the row stays on (wait run out) keep the car hidden and let the row ask
	 * again, like v0.6's words do. */
	if (s_funny_hidden && (!toggle || (in_car && !same_car))) funny_show_car();
	if (!toggle) {
		s_refused = (FxEntity){{0, 0}};
		s_funny_notified = 0;
		if (s_funny.state == NM_FUNNY_REPLY_STATE && !(s_funny.prop[0] | s_funny.prop[1])) s_funny.state = 0;
	}
}

#ifdef NEARBY_MORE_TEST
void nearby_more_funny_reset(void)
{
	__builtin_memset(&s_funny, 0, sizeof s_funny);
	s_funny_spawn_id = 0;
	s_funny_hidden = 0;
	s_funny_notified = 0;
	s_hidden_car = s_refused = (FxEntity){{0, 0}};
	s_funny_base_ok = 0;
}
int nearby_more_funny_hidden(void) { return s_funny_hidden; }
#endif
