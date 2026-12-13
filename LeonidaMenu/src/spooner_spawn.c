/* Object Spooner: object spawn of Leonida v0.6, reconstructed from the spoon tick FUN_00164d83
 * (Ghidra address 0x164d83 = menu vaddr 0x64d83; .text addresses below are vaddr).
 *
 * Evidence files: /path/to/home/.hermes/cache/scratch/rea-parity/v06-decomp/functions/0x164d83.c and
 * llvm-objdump of leonida06-menu.elf. Game function 0x1fd8210 disassembled with tools/gamedis.py.
 * Game access only through fx.h plus the three additions in INTEGRATION.md (fx_call, fx_read64,
 * fx_read32); the host test stubs them. Never call 0x1fd8210 through fx_native: it is a plain
 * function, not a native. */
#include "spooner_spawn.h"
#include "offsets.h"

/* Added by the main agent to fx.h/fx.c (INTEGRATION.md). fx_call must zero the outgoing stack
 * argument area for the creator: 0x1fd8210 reads four by-value blocks at rbp+0x10/+0x30/+0x50/+0x70
 * and can call function pointers found in them; v0.6 zeroes 0x80 bytes at
 * .text 0x6585d..0x6586f before `callq *%rax`. */
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n);
uint64_t fx_read64(uintptr_t addr);
uint32_t fx_read32(uintptr_t addr);

#include "spooner_effects.h"
#include "spooner_menu.h" /* g_spoonerFreeze */

/* Game 0x1fd8526 retains arg5 in the queued operation (+0x518). Keep storage in BSS. */
_Static_assert(sizeof(SpoonerSpawnResult) == 16 && __builtin_offsetof(SpoonerSpawnResult, built) == 8,
               "Spooner result ABI");
static _Alignas(32) SpoonerSpawnRequest g_req;
static _Alignas(16) SpoonerSpawnAttach g_attach;
static _Alignas(16) SpoonerSpawnResult g_out;
static int g_quarantined; /* The 600-tick deadline is not a game cancellation. */
static FxEntity g_handle;
static uint32_t g_owner;

static uint64_t g_model;
static int g_state;
static int g_polls;      /* v0.6 slot+0x10 while waiting for the model */
static int g_retries;    /* v0.6 slot+0x10 while the create call is retried */
static int g_waits;      /* v0.6 slot+0x10 while waiting for the object */
static int g_requested;  /* v0.6 slot+0x0c: REQUEST_MODEL already sent */
static int g_status;     /* v0.6 slot+0x08: rax of the create call */
static int g_explicit; /* 0 = manual default, 1 = map transform, 2 = supplied origin with manual finish */
static float g_pos[3], g_rot[3];

static void put_u8(uint8_t* p, uint8_t v) { p[0] = v; }
static void put_u16(uint8_t* p, uint16_t v) { __builtin_memcpy(p, &v, 2); }
static void put_u32(uint8_t* p, uint32_t v) { __builtin_memcpy(p, &v, 4); }
static void put_u64(uint8_t* p, uint64_t v) { __builtin_memcpy(p, &v, 8); }
static void put_f32(uint8_t* p, float v) { __builtin_memcpy(p, &v, 4); }
static uint32_t f32_bits(float v) { uint32_t b; __builtin_memcpy(&b, &v, 4); return b; }

/* FUN_0015d01a returns result slot 0 bit 0. shapes.json counts only the consumed model slot. */
static int native_bool(uint64_t handler, uint64_t arg, uint64_t out[4])
{
	fx_native(handler, &arg, 1, out);
	return (int)(out[0] & 1u);
}

/* v0.6 .text 0x650cb..0x65103: the two-slot REQUEST_MODEL call through FUN_0015b9cf. */
static void request_model(void)
{
	fx_native(SPOONER_SPAWN_NAT_REQUEST_MODEL, &g_model, 1, 0);
	g_requested = 1;
}

/* v0.6 FUN_0016634a (.text 0x66350..0x6636f): release the model when one was requested, slot
 * state and flag back to zero. Terminal for every path except the hand-over, which calls it too
 * (`.text 0x64fe2: FUN_0015ce1b(...) ; .text 0x64fea: FUN_0016634a(puVar1)`). */
static void release_model(void)
{
	if (g_requested && g_model) fx_native(SPOONER_SPAWN_NAT_RELEASE_MODEL, &g_model, 1, 0);
	g_requested = 0;
}

static void finish(int next_state)
{
	release_model();
	g_model = 0;
	g_state = next_state;
}

static void fail(void)
{
	g_handle.slot[0] = g_handle.slot[1] = 0;
	fx_sound_fail();
	finish(SPOONER_SPAWN_IDLE);
}

static int game_pointer(uintptr_t p)
{
	/* FUN_0015b09c and the inline pool walk reject unaligned/non-user pointers. */
	return p >= 0x10000 && p < UINT64_C(0x800000000000) && !(p & 7);
}

/* v0.6 FUN_0015c6b0 (.text 0x5c6b0): the local ped's 2D forward at +0x50, normalised; a vector
 * shorter than DAT_001d3858 (0.01) keeps the caller's default, which the spoon tick sets to
 * (0.0, 1.0) with `movabsq $0x3f80000000000000` (.text 0x64ac6 / 0x656e1 path local_58[0]). */
static void player_forward(float dir[2])
{
	dir[0] = 0.0f; dir[1] = 1.0f;
	uintptr_t ped = (uintptr_t)fx_read64((uintptr_t)GAME_LOCAL_PED_POINTER); /* FUN_0015b09c(0xe0dbcb0) */
	if (!game_pointer(ped)) return;
	float v[2];
	uint64_t raw = fx_read64(ped + SPOONER_SPAWN_PED_FORWARD);
	__builtin_memcpy(v, &raw, 8);
	float length;
	float square = v[0] * v[0] + v[1] * v[1];
#if defined(__x86_64__)
	__asm__("sqrtss %1, %0" : "=x"(length) : "x"(square));
#else
	length = __builtin_sqrtf(square); /* host harness only */
#endif
	if (!(length >= SPOONER_SPAWN_FORWARD_MIN && length <= __FLT_MAX__)) return;
	dir[0] = v[0] / length;
	dir[1] = v[1] / length;
}

void spooner_spawn_build_request(SpoonerSpawnRequest* req, uint64_t model, const float dir[2], const float pos[3],
                                 uint32_t owner_id)
{
	/* .text 0x65718..0x65740: six `vmovdqa %ymm0` -> 0xc0 zero bytes. */
	for (int i = 0; i < SPOONER_SPAWN_REQUEST_BYTES; ++i) req->b[i] = 0;
	/* .text 0x65769: vextractps $0x1,%xmm1 -> +0x10 = dir.y  (xmm1 = (dir.x, dir.y)) */
	put_f32(req->b + 0x10, dir[1]);
	/* .text 0x65710/0x65773: vxorps with DAT_001d3800 (-0.0) -> +0x14 = -dir.x */
	put_u32(req->b + 0x14, f32_bits(dir[0]) ^ 0x80000000u);
	/* .text 0x65783: vmovsd %xmm1 -> +0x20 = (dir.x, dir.y) */
	put_f32(req->b + 0x20, dir[0]);
	put_f32(req->b + 0x24, dir[1]);
	/* .text 0x6577b/0x65797: vmovsd DAT_001d4590 = (0.0f, 1.0f) -> +0x34, +0x38 */
	put_f32(req->b + 0x34, 0.0f);
	put_f32(req->b + 0x38, 1.0f);
	/* .text 0x6575b..0x6579f: vbroadcastss z, vmovlps (x,y), vshufps $0x24 -> +0x40 = (x, y, z, x) */
	put_f32(req->b + 0x40, pos[0]);
	put_f32(req->b + 0x44, pos[1]);
	put_f32(req->b + 0x48, pos[2]);
	put_f32(req->b + 0x4c, pos[0]);
	/* .text 0x657a7: movb $0x2 -> +0x50 */
	put_u8(req->b + 0x50, 2);
	/* .text 0x656ff/0x657ae: movabsq $0xffffffff003fffff -> +0x54 ; .text 0x657ba: movl $0x3fffff -> +0x5c */
	put_u64(req->b + 0x54, UINT64_C(0xffffffff003fffff));
	put_u32(req->b + 0x5c, 0x3fffff);
	/* .text 0x657c4: movq %r15 (slot+0x18 = model hash) -> +0x60 */
	put_u64(req->b + 0x60, model);
	/* .text 0x657cb: movq $0x1ffff -> +0x68 ; .text 0x657d6: movl $0x5 -> +0x70 */
	put_u64(req->b + 0x68, 0x1ffff);
	put_u32(req->b + 0x70, 5);
	/* .text 0x657e0: movl $0x3f800000 (1.0f) -> +0x78 ; .text 0x6580f: movl owner id -> +0x7c */
	put_f32(req->b + 0x78, 1.0f);
	put_u32(req->b + 0x7c, owner_id);
	/* .text 0x657f5/0x65815: vpcmpeqd %xmm0,%xmm0 ; vmovdqu -> 16 bytes 0xff at +0x88 */
	for (int i = 0x88; i < 0x98; ++i) req->b[i] = 0xff;
	/* .text 0x65821/0x65836: movabsq $0xdffffffff -> +0x98 */
	put_u64(req->b + 0x98, UINT64_C(0x0000000dffffffff));
	/* .text 0x65846: movw $0x821, 0x14cd21 -> +0xa1 (NOT +0xa0: the decompiler misaligned this one) */
	put_u16(req->b + 0xa1, 0x821);
	/* .text 0x6584f: movw $0x1, 0x14cd38 -> +0xb8 = 1, +0xb9 = 0 */
	put_u8(req->b + 0xb8, 1);
	put_u8(req->b + 0xb9, 0);
}

uintptr_t spooner_spawn_resolve(uint32_t object_id)
{
	/* .text 0x64e3f..0x64e50: pool header = *(0xeb99500 + ((id >> 17) & 0x1f) * 8) */
	uintptr_t hdr = (uintptr_t)fx_read64(SPOONER_SPAWN_POOL_TABLE + ((object_id >> 17) & 0x1f) * 8);
	if (!game_pointer(hdr)) return 0;
	/* .text 0x64e6e: entries base = *(hdr + 0x00); 0x64e88: flags array = *(hdr + 0x20). */
	uintptr_t base = (uintptr_t)fx_read64(hdr + 0x00);
	uintptr_t flags_arr = (uintptr_t)fx_read64(hdr + 0x20);
	uint32_t index = object_id & 0x1ffffu;
	/* .text 0x64eac: index < *(hdr + 0x0c) (count). 0x64eb1: movl (%r8,%rdi,4),%r8d. */
	if (!game_pointer(base) || !game_pointer(flags_arr) || index >= fx_read32(hdr + 0x0c)) return 0;
	/* (flags[index] >> 17) & 0x3ff == id >> 22 (generation) */
	uint32_t flags = fx_read32(flags_arr + (uintptr_t)index * 4);
	if (((flags >> 17) & 0x3ffu) != (object_id >> 22)) return 0;
	/* .text 0x64ec8..0x64ed6: (flags & *(hdr + 0x28)) == *(hdr + 0x28) (live mask) */
	uint32_t mask = fx_read32(hdr + 0x28);
	if ((flags & mask) != mask) return 0;
	/* .text 0x64ed8..0x64ee2: entity = base + *(hdr + 0x08) (stride) * index */
	return base + (uintptr_t)fx_read32(hdr + 0x08) * index;
}

static int begin_request(uint64_t model_hash, const float *pos, const float *rot)
{
	if (!model_hash || g_state != SPOONER_SPAWN_IDLE || g_quarantined) return 0;
	g_explicit = pos ? (rot ? 1 : 2) : 0;
	if (pos) for (int i = 0; i < 3; ++i) g_pos[i] = pos[i];
	if (rot) for (int i = 0; i < 3; ++i) g_rot[i] = rot[i];
	/* FUN_001649b1 (.text 0x64a06..0x64a46): zero the slot, state 1, store the model at +0x18. */
	g_model = model_hash;
	g_polls = g_retries = g_waits = 0;
	g_requested = 0;
	g_status = 0;
	g_out = (SpoonerSpawnResult){0};
	g_handle.slot[0] = g_handle.slot[1] = 0;
	g_state = SPOONER_SPAWN_MODEL_REQUEST;
	return 1;
}

int spooner_spawn_request(uint64_t model_hash) { return begin_request(model_hash, 0, 0); }

int spooner_spawn_request_at(uint64_t model_hash, const float pos[3], const float rot[3])
{
	if (!pos || !rot) return 0;
	for (int i = 0; i < 3; ++i)
		if (!(pos[i] >= -__FLT_MAX__ && pos[i] <= __FLT_MAX__ &&
		      rot[i] >= -__FLT_MAX__ && rot[i] <= __FLT_MAX__)) return 0;
	return begin_request(model_hash, pos, rot);
}

int spooner_spawn_request_loose_at(uint64_t model_hash, const float pos[3])
{
	if (!pos) return 0;
	for (int i = 0; i < 3; ++i)
		if (!(pos[i] >= -__FLT_MAX__ && pos[i] <= __FLT_MAX__)) return 0;
	/* v0.6 .text 0x11ce0..0x11cf8: supplied XYZ, bag arg 0; normal object finish. */
	return begin_request(model_hash, pos, 0);
}

/* v0.6 state 3 with the model loaded (.text 0x65046..0x658e0). Returns 1 when the request was
 * accepted (state -> wait for the object), 0 when it must be retried, -1 on a terminal failure. */
static int send_create(void)
{
	/* .text 0x6505a..0x650a4: four nearest existing objects of this model within DAT_001d39c0
	 * (3.0 m) are collected as exclusions; they only affect that search, not the request bytes. */

	/* v0.6 .text 0x656e1..0x65783 takes the player's forward for BOTH map and manual
	 * entries. Only the xyz source changes. The basis is not the XML Euler rotation. */
	float dir[2];
	player_forward(dir);
	g_owner = 0;
	/* .text 0x657b5: `movl $0x561a70,%eax ; lea 0x14cd50,%rdi ; callq *%rax`, then .text 0x657ef
	 * reads the dword at 0x14cd50 (the function writes its answer through rdi). */
	uint64_t owner_arg[1] = {(uintptr_t)&g_owner};
	fx_call(SPOONER_SPAWN_FN_OWNER_ID, owner_arg, 1);

	/* .text 0x6535b/0x65360: `movl $0xdb000c0,%edi ; callq 0x5b09c` -> the manager (rbx);
	 * .text 0x6537b..0x65381: `movl 0x18(%rbx),%eax ; cmpl 0x1c(%rbx),%eax ; jne 0x656e1`:
	 * equal means the queue is full, status 0xfffffffe at .text 0x65387 and the counted retry. */
	uintptr_t mgr = (uintptr_t)fx_read64(SPOONER_SPAWN_MANAGER_GLOBAL);
	uint64_t q = game_pointer(mgr) ? fx_read64(mgr + 0x18) : 0;
	if ((uint32_t)q == (uint32_t)(q >> 32)) return g_status = SPOONER_SPAWN_STATUS_QUEUE_FULL, 0;

	/* v0.6 map tick FUN_00129b92 -> FUN_001649b1 queues world xyz; create copies it to +0x40.
	 * Only the ordinary request uses the player-relative variant from FUN_00195f54. */
	float relative[3];
	const float *at = g_pos;
	if (!g_explicit) {
		FxEntity ped;
		FxVec3 pos;
		if (!fx_player(&ped) || !fx_coords(ped, &pos)) return g_status = SPOONER_SPAWN_STATUS_QUEUE_FULL, 0;
		relative[0] = dir[0] * SPOONER_SPAWN_DISTANCE_M + pos.x;
		relative[1] = dir[1] * SPOONER_SPAWN_DISTANCE_M + pos.y;
		relative[2] = pos.z + SPOONER_SPAWN_Z_OFFSET_M;
		at = relative;
	}

	/* .text 0x6582b/0x65830: zero arg5, then seed its ticket dword to -1. */
	g_attach.w[0] = g_attach.w[1] = 0;
	g_out = (SpoonerSpawnResult){.ticket = UINT32_MAX};
	spooner_spawn_build_request(&g_req, g_model, dir, at, g_owner);

	/* .text 0x657f9..0x65877:
	 *   movq %rbx,%rdi            ; rdi = manager
	 *   lea 0x14cc80,%rsi         ; rsi = request (0xc0 bytes)
	 *   xorl %edx,%edx            ; edx = 0
	 *   lea 0x14cd40,%rcx         ; rcx = 16-byte all-zero input
	 *   movq %r14,%r8              ; r8 = &slot+0x58, persistent output
	 *   movl $0x1fd8210,%eax ; callq *%rax
	 * .text 0x65883/0x65888: EAX -> slot+0x5c and slot+0x08. */
	uint64_t args[5] = {mgr, (uintptr_t)&g_req, 0, (uintptr_t)&g_attach, (uintptr_t)&g_out};
	g_status = (int)(uint32_t)fx_call(SPOONER_SPAWN_FN_CREATE, args, 5);
	g_out.ticket = (uint32_t)g_status;
	/* .text 0x6588d: `testl %eax,%eax ; js` -> negative is an error, 0xffffffff is final. */
	if (g_status < 0) {
		if (g_status == SPOONER_SPAWN_STATUS_REJECTED) return -1; /* LAB_001653c9: fail sound, release */
		return 0;                                                /* LAB_001653a9: counted retry */
	}
	/* .text 0x65891: `movl $0x2,(%r12)` = state "sent", retry counter back to zero. */
	g_retries = 0;
	g_waits = 0;
	g_state = SPOONER_SPAWN_WAIT_OBJECT;
	return 1;
}

static void apply_explicit_transform(void)
{
	/* FUN_00129b92 .text 0x2a200..0x2a222: for a resolved, unattached entry, reapply xyz then rotation.
	 * 0x65a5f packs the handle, xyz, flags 1/0, and a zero tail; shapes.json: handler 0x6b69ae0 reads 8. */
	uint64_t position[8] = {g_handle.slot[0], g_handle.slot[1], fx_xy(g_pos[0], g_pos[1]),
	                        fx_float(g_pos[2]), 1, 0, 0, 0};
	fx_native(0x6f69ae0, position, 8, 0);
	/* FUN_00166e3d .text 0x66e45..0x66e86, via FUN_00165a5f. rodata 0xd3a9c = 0x3c8efa35.
	 * tsv line 25 SET_ENTITY_ROTATION (runtime 0x6f61090); shapes.json: six slots; order 2, BOOL 1. */
	const float d2r = 0x1.1df46ap-6f;
	uint64_t rotation[6] = {g_handle.slot[0], g_handle.slot[1],
	                        fx_xy(g_rot[0] * d2r, g_rot[1] * d2r), fx_float(g_rot[2] * d2r), 2, 1};
	fx_native(0x6f61090, rotation, 6, 0);
}

/* FUN_0015c1d8 .text 0x5c1de..0x5c224: two valid pool pointers, each with
 * unsigned (used + 0x200) < capacity before requesting a fresh handle. */
static int handle_pool_room(void)
{
	uintptr_t a = (uintptr_t)fx_read64(0xeb58108);
	uintptr_t b = (uintptr_t)fx_read64(0xea3a6c0);
	return game_pointer(a) && game_pointer(b) &&
	       fx_read32(a + 0x10) + 0x200u < fx_read32(a + 0x0c) &&
	       fx_read32(b + 0x10) + 0x200u < fx_read32(b + 0x0c);
}

/* v0.6 state 2 (.text 0x64e25..0x652c7). */
static void wait_object(void)
{
	if (__atomic_load_n(&g_out.built, __ATOMIC_ACQUIRE)) {
		/* .text 0x64e3a..0x64ee2: object id -> entity object pointer. Never erase the async flag. */
		uint32_t id = __atomic_load_n(&g_out.object_id, __ATOMIC_RELAXED);
		uintptr_t obj = id ? spooner_spawn_resolve(id) : 0;
		if (game_pointer(obj) && fx_read64(obj + 0x20)) {
			/* FUN_0015ce1b .text 0x5ce2f..0x5ce75: flag 0 first; only a zero
			 * handle and available pool space allow the flag-2 fallback. */
			uint64_t a[3] = {obj, (uintptr_t)&g_handle, 0};
			g_handle.slot[0] = g_handle.slot[1] = 0;
			fx_call((uintptr_t)GAME_HANDLE_FROM_ENTITY, a, 3);
			if (!(g_handle.slot[0] | g_handle.slot[1]) && handle_pool_room()) {
				a[2] = 2;
				fx_call((uintptr_t)GAME_HANDLE_FROM_ENTITY, a, 3);
			}
			if (fx_valid(g_handle)) {
				/* v0.6 .text 0x64fe2..0x64fea: release immediately after conversion,
				 * before publishing the handle or the map finish pass. */
				release_model();
				int adopted;
				if (g_explicit == 1) {
					adopted = spooner_effects_adopt(g_handle, SPOONER_KIND_OBJECT);
				} else {
					/* v0.6 FUN_00164d83 .text 0x651ac via 0x64a6c: _0x11DF055CA757AF15,
					 * 4 slots [H0,H1,0,0], ground/physics operation; ignore BOOL result. */
					const uint64_t args[4] = {g_handle.slot[0], g_handle.slot[1], 0, 0};
					fx_native(0x701cdb0, args, 4, 0);
					int frozen = g_spoonerFreeze != 0;
					if (frozen) {
						/* v0.6 .text 0x651b1..0x651d4 via 0x64a6c: only when toggle on,
						 * bag 0, 3 slots [H0,H1,1]. No manual position or rotation native. */
						const uint64_t freeze[3] = {g_handle.slot[0], g_handle.slot[1], 1};
						fx_native(0x6f641e0, freeze, 3, 0);
					}
					adopted = spooner_effects_adopt_manual(g_handle, frozen);
				}
				if (adopted) {
					if (g_explicit == 1) apply_explicit_transform();
					fx_sound_ok();
				} else {
					g_handle.slot[0] = g_handle.slot[1] = 0;
					fx_sound_fail(); /* roster refused; do not claim success or delete on its behalf */
				}
				finish(SPOONER_SPAWN_IDLE);
				return;
			}
		}
	}
	/* .text 0x6563a: 601 ticks -> fail/release, not cancel. Never recycle uncertain storage. */
	if (++g_waits > SPOONER_SPAWN_APPEAR_TICKS) {
		g_quarantined = 1;
		fail();
	}
}

void spooner_spawn_tick(void)
{
	uint64_t out[4] = {0, 0, 0, 0};
	switch (g_state) {
	case SPOONER_SPAWN_IDLE:
		break;
	case SPOONER_SPAWN_MODEL_REQUEST:
		/* .text 0x650a6..0x650c5: a model the game does not know -> "spo no model %x", sound 6,
		 * release (FUN_0016634a). FUN_0015d082 (v0.6's own table) is not ported; the native
		 * check 0x70d1c90 is the second half of that condition. */
		if (!native_bool(SPOONER_SPAWN_NAT_MODEL_VALID, g_model, out)) { fail(); break; }
		request_model();
		g_state = SPOONER_SPAWN_MODEL_WAIT;
		break;
	case SPOONER_SPAWN_MODEL_WAIT:
		/* .text 0x6502f: `movl $0x6cd0cd0,%edi ; callq 0x5d01a` with the model: loaded? */
		if (native_bool(SPOONER_SPAWN_NAT_MODEL_LOADED, g_model, out)) {
			g_state = SPOONER_SPAWN_SEND;
			break;
		}
		/* .text 0x652d0..0x65437: counter++, `movb $0x1e,%cl ; divb` (every 30th poll) -> REQUEST_MODEL
		 * again at .text 0x65411, `cmpl $0xb5` at .text 0x652dc = give up. */
		++g_polls;
		if (g_polls >= SPOONER_SPAWN_MODEL_POLLS) { fail(); break; } /* "spo model %x never loaded" */
		if (g_polls % SPOONER_SPAWN_REREQUEST_EVERY == 0) request_model();
		break;
	case SPOONER_SPAWN_SEND: {
		int r = send_create();
		if (r < 0) { fail(); break; }                 /* "spo request failed: -1" */
		if (r == 0 && ++g_retries >= SPOONER_SPAWN_RETRY_MAX) fail(); /* .text 0x6539c: counter < 0x12d */
		break;
	}
	case SPOONER_SPAWN_WAIT_OBJECT:
		wait_object();
		break;
	default:
		g_state = SPOONER_SPAWN_IDLE;
		break;
	}
}

int spooner_spawn_state(void) { return g_state; }
int spooner_spawn_last_status(void) { return g_status; }

/* Entity handle of the last adopted object (two 64-bit slots; 0,0 when there is none). */
uint32_t spooner_spawn_object_id(void)
{
	return __atomic_load_n(&g_out.object_id, __ATOMIC_RELAXED);
}

void spooner_spawn_handle(uint64_t out[2])
{
	if(!out) return;
	out[0] = g_handle.slot[0]; out[1] = g_handle.slot[1];
}
