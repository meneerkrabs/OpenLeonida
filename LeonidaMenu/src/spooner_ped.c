#include "spooner_ped.h"
#include "spooner_menu.h"
#include "tables.h"
#include "items.h"

/* Leonida v0.6 ped spawner of Object Spooner (see spooner_ped.h). Every constant is quoted with the .text address of the
 * instruction that holds it in leonida06-menu.elf; tools/v06_port.py --verify reads the natives below. */

/* natives, dispatcher form `movl $imm,%edi; callq 0x5b9cf`: imm + 0x400000 */
#define H_PED_REQUEST_MODEL 0x70d1e10u  /* v0.6 0x65d4c: 2 slots {model, 0} */
#define H_PED_MODEL_LOADED 0x70d0cd0u   /* v0.6 0x6591f: 2 slots {model, 0}, out[0] & 1 (FUN_0015d01a) */
#define H_PED_RELEASE_MODEL 0x70d6590u  /* v0.6 0x65f07: 2 slots {model, 0} */
#define H_PED_IS_MODEL_A_PED 0x70d2250u /* v0.6 0x9147: 2 slots {model, 0}, out[0] & 1 */
#define H_PED_POLL_REQUEST 0x6fadd30u   /* v0.6 0x659be: 2 slots {token lo, token hi}, out[0] & 1 */

#include "spooner_ped_table.inc"

static uint8_t s_pad[1]; /* keeps the file non-empty when the table is compiled out */
static int s_state;               /* v0.6 0x147b40 */
static int s_group = -1;          /* 0x147b44, written by begin() as -1 (.text 0x65d63 stores 0xffffffff00000001 at 0x147b40) */
static int s_row = -1;            /* 0x147b48 (u16 in the ring row table) */
static int s_polls;               /* 0x147b4c */
static int s_made;                /* 0x147b50 */
static uint64_t s_model;          /* 0x147b58 */
static SpoonerPedToken s_token;   /* 0x147b60 (8) + 0x147b68 (4) */
static int s_pending;             /* 0x146e38: 1 = spawn at the player's front target */
static int s_ring_count;          /* 0x147b7c */
static uint64_t s_ring[SPOONER_PED_RING][2]; /* 0x120d30 */
static int16_t s_ring_row[SPOONER_PED_RING]; /* 0x14cfd0 */
static uint32_t s_animal_mask;    /* 0x146f20 */
static int s_cat;                 /* 0x1850c0 */
static int s_keyboard;            /* 0 idle, 1 queued, 2 owned by the script thread */
static uint8_t s_block[SPOONER_PED_BLOCK_BYTES] __attribute__((aligned(32))); /* v0.6 0x133b80 */

static uint64_t valid_pointer(uint64_t p)
{
	/* FUN_0015b09c (.text 0x5b09c..0x5b0c8): 0 unless 0x10000 <= p < 0x800000000000 and 8-byte aligned */
	return (p >= 0x10000 && p < UINT64_C(0x800000000000) && !(p & 7)) ? p : 0;
}

const SpoonerPedRow* spooner_ped_rows(void) { return k_rows; }
const SpoonerPedCategory* spooner_ped_categories(void) { return k_cats; }

/* ---- hashes and keys ---- */
uint32_t spooner_ped_hash(const char* text)
{
	/* .text 0x669bf: h = (h + lower(c)) * 0x401; h ^= h >> 6, seed 0. Finalisation .text 0x8f9c..0x8fad. */
	uint32_t h = 0;
	for (; *text; ++text) {
		uint32_t c = (uint8_t)*text;
		if (c - 0x41u < 0x1au) c += 0x20; /* leal -0x41(%rcx), cmpb $0x1a, cmovae */
		h += c;
		h *= 0x401u;
		h ^= h >> 6;
	}
	h *= 9u;       /* leal (%rax,%rax,8) */
	h ^= h >> 11;  /* shrl $0xb */
	h *= 0x8001u;  /* imull $0x8001 */
	return h;
}

int spooner_ped_find_row(const char* text)
{
	if (!text) return -1;
	uint32_t h = spooner_ped_hash(text);
	for (int i = 0; i < SPOONER_PED_ROWS; ++i)
		if (k_rows[i].name_hash == h) return i; /* first hit wins: cmpl %eax,(%r15) .text 0x8fc0 */
	return -1;
}

static uint64_t rotl64(uint64_t x, unsigned r) { return (x << r) | (x >> (64 - r)); }
static uint64_t fmix64(uint64_t k)
{
	k ^= k >> 33; k *= UINT64_C(0xff51afd7ed558ccd);
	k ^= k >> 33; k *= UINT64_C(0xc4ceb9fe1a85ec53);
	k ^= k >> 33;
	return k;
}

uint64_t spooner_ped_name_key(const char* text)
{
	/* .text 0x667a6: the text is copied (lower-cased, '\\' -> '/') into a 95-byte buffer, then Murmur3 x64_128 with seed 0;
	 * the result is fmix(h1) + fmix(h2) (.text 0x6699d..0x669ad). The prefix is the empty string (.text 0x9125). */
	uint8_t data[96];
	unsigned n = 0;
	for (; text && text[n] && n < 95; ++n) {
		uint8_t c = (uint8_t)text[n];
		data[n] = c - 0x41u < 0x1au ? (uint8_t)(c + 0x20) : c == '\\' ? '/' : c;
	}
	const uint64_t c1 = UINT64_C(0x87c37b91114253d5), c2 = UINT64_C(0x4cf5ad432745937f);
	uint64_t h1 = 0, h2 = 0;
	unsigned blocks = n / 16;
	for (unsigned b = 0; b < blocks; ++b) {
		uint64_t k1 = 0, k2 = 0;
		for (unsigned j = 0; j < 8; ++j) {
			k1 |= (uint64_t)data[16 * b + j] << (8 * j);
			k2 |= (uint64_t)data[16 * b + 8 + j] << (8 * j);
		}
		k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1;
		h1 = rotl64(h1, 27); h1 += h2; h1 = h1 * 5 + 0x52dce729u;
		k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2;
		h2 = rotl64(h2, 31); h2 += h1; h2 = h2 * 5 + 0x38495ab5u;
	}
	unsigned rest = n & 15;
	const uint8_t* tail = data + 16 * blocks;
	uint64_t k1 = 0, k2 = 0;
	for (unsigned j = rest; j > 8; --j) k2 ^= (uint64_t)tail[j - 1] << (8 * (j - 9));
	if (rest > 8) { k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2; }
	for (unsigned j = rest < 8 ? rest : 8; j > 0; --j) k1 ^= (uint64_t)tail[j - 1] << (8 * (j - 1));
	if (rest) { k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1; }
	h1 ^= n; h2 ^= n;
	h1 += h2; h2 += h1;
	h1 = fmix64(h1); h2 = fmix64(h2);
	h1 += h2;
	return h1;
}

/* ---- the game's model registry: .text 0x5d082 ---- */
uint32_t spooner_ped_registry_id(uint64_t model)
{
	uint32_t count = fx_read32((uintptr_t)A_REGISTRY_COUNT);
	if (!count) return 0;
	uintptr_t bucket = (uintptr_t)A_REGISTRY_BASE + (uintptr_t)(model % count) * SPOONER_PED_REGISTRY_STRIDE;
	uint32_t n = fx_read32(bucket + 4);
	uint64_t keys = fx_read64(bucket + 8);
	uint64_t values = fx_read64(bucket + 0x18);
	if (!keys || !values) return 0;
	uint32_t excluded_n = fx_read32(bucket + 0x24);
	uint64_t excluded = fx_read64(bucket + 0x28);
	for (uint32_t i = 0; i < n; ++i) {
		if (fx_read64((uintptr_t)keys + 8u * i) != model) continue;
		uint32_t value = fx_read32((uintptr_t)values + 4u * i);
		if (excluded)
			for (uint32_t j = 0; j < excluded_n; ++j)
				if (!((fx_read32((uintptr_t)excluded + 4u * j) ^ value) & SPOONER_PED_ID_MASK)) return 0;
		value &= SPOONER_PED_ID_MASK;
		return value == SPOONER_PED_ID_MASK ? 0 : value;
	}
	return 0;
}

int spooner_ped_model_is_ped(uint64_t model)
{
	uint64_t args[2] = {model, 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_PED_IS_MODEL_A_PED, args, 2, out);
	return (int)(out[0] & 1);
}

/* ---- geometry: .text 0x7a1a..0x7a60 and 0x5c6b0 ---- */
static float fsqrt_(float x)
{
#if defined(__x86_64__)
	__asm__("sqrtss %1, %0" : "=x"(x) : "x"(x));
	return x;
#else
	return __builtin_sqrtf(x);
#endif
}

void spooner_ped_target(const float pos[3], const float dir[2], float out[3])
{
	out[0] = __builtin_fmaf(dir[0], SPOONER_PED_DISTANCE_M, pos[0]); /* vfmadd213ps: dir * 4 + pos */
	out[1] = __builtin_fmaf(dir[1], SPOONER_PED_DISTANCE_M, pos[1]);
	out[2] = pos[2] + SPOONER_PED_Z_OFFSET_M;                        /* vaddss 0xd39e4 */
}

static void put16(uint8_t* p, unsigned off, uint16_t v) { p[off] = (uint8_t)v; p[off + 1] = (uint8_t)(v >> 8); }
static void put32(uint8_t* p, unsigned off, uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[off + i] = (uint8_t)(v >> (8 * i)); }
static void put64(uint8_t* p, unsigned off, uint64_t v) { for (unsigned i = 0; i < 8; ++i) p[off + i] = (uint8_t)(v >> (8 * i)); }
static void putf(uint8_t* p, unsigned off, float f)
{
	union { float f; uint32_t u; } bits = {.f = f};
	put32(p, off, bits.u);
}

void spooner_ped_fill_block(uint8_t* p, uint32_t id, const float pos[3], uintptr_t local, const SpoonerPedToken* token)
{
	for (unsigned i = 0; i < SPOONER_PED_BLOCK_BYTES; ++i) p[i] = 0; /* .text 0x5d125: cmpq $0x400 zero loop */
	/* .text 0x5d13d..0x5d156: ymm +0x40 -> block +0x10, ymm +0x50 -> block +0x20 (the second store overlaps), so the
	 * block holds local + 0x40..0x70 at +0x10..+0x40 */
	for (unsigned i = 0; i < 6; ++i) put64(p, 0x10 + 8 * i, fx_read64(local + SPOONER_PED_LOCAL_COPY + 8 * i));
	putf(p, 0x40, pos[0]);              /* .text 0x5d171: vmovsd %xmm1, 0x133bc0 */
	putf(p, 0x44, pos[1]);
	putf(p, 0x48, pos[2]);              /* .text 0x5d179: vmovss %xmm0, 0x133bc8 */
	put32(p, 0x4c, 0);                  /* .text 0x5d181: andl $0, 0x133bcc */
	put32(p, 0x0c, id);                 /* .text 0x5d188: movl %edi, 0x133b8c */
	put32(p, 0x15c, 0x1ffff);           /* .text 0x5d1df: vmovups 0xd4450 -> 0x133cdc */
	put32(p, 0x160, 0);
	put32(p, 0x164, 0x1ffff);
	put32(p, 0x168, 0xffffffffu);
	put64(p, 0x78, UINT64_C(0xdffffffff));        /* .text 0x5d196/0x5d1b5 */
	put64(p, 0x54, token->lo);                    /* .text 0x5d1a3: movq (%rcx),%rdx -> 0x133bd4 */
	put32(p, 0x5c, token->hi);                    /* .text 0x5d1af: movl 8(%rcx),%ecx -> 0x133bdc */
	put32(p, 0xa4, 0x10);                         /* .text 0x5d1c4 */
	put32(p, 0x10c, 0x1ffff);                     /* .text 0x5d1ce */
	put64(p, 0x128, UINT64_C(0xffffffff0001ffff)); /* .text 0x5d167/0x5d1d8 */
	put16(p, 0x00, 1);                            /* .text 0x5d1e7: movw $1 */
	put32(p, 0x04, 7);                            /* .text 0x5d1f0: movl $7 */
	put16(p, 0x08, 6);                            /* .text 0x5d1fa: movw $6 */
	p[0x60] = 0;                                  /* .text 0x5d203: movb $0 */
	p[0x64] = 1;                                  /* .text 0x5d20a: movb %dl (1) */
	p[0x69] = 1;                                  /* .text 0x5d210 */
}

/* ---- typed name: .text 0x8f8f..0x91c7 ---- */
int spooner_ped_resolve(const char* text, uint64_t* model, int* row)
{
	int r = spooner_ped_find_row(text);
	if (r >= 0) {
		*model = k_rows[r].model;
		*row = r;
		return SPOONER_PED_NAME_ROW;
	}
	uint64_t key = spooner_ped_name_key(text);              /* .text 0x912f */
	if (!spooner_ped_registry_id(key)) return SPOONER_PED_NAME_NOT_PED;   /* .text 0x913f: "not a ped model" */
	if (!spooner_ped_model_is_ped(key)) return SPOONER_PED_NAME_NOT_PED;  /* .text 0x9147..0x9182 */
	*model = key;
	*row = -1;                                               /* .text 0x9192: pushq $-1 */
	return SPOONER_PED_NAME_REGISTRY;
}

/* ---- the machine ---- */
int spooner_ped_state(void) { return s_state; }
int spooner_ped_pending(void) { return s_pending; }
int spooner_ped_made(void) { return s_made; }
int spooner_ped_poll_count(void) { return s_polls; }
uint64_t spooner_ped_model(void) { return s_model; }

void spooner_ped_cancel(void)
{
	/* .text 0x65eb4..0x65f21 */
	if (s_state >= 2) spooner_ped_game_release(&s_token);             /* cmpl $2, jl; 0x65ef4 */
	if (s_model) {                                                     /* .text 0x65f02 */
		uint64_t args[2] = {s_model, 0};
		fx_native(H_PED_RELEASE_MODEL, args, 2, 0);
	}
	s_state = SPOONER_PED_IDLE;
	s_model = 0;
}

int spooner_ped_begin(uint64_t model, int row)
{
	/* .text 0x65d1c..0x65d87 */
	spooner_ped_cancel();
	uint64_t args[2] = {model, 0};
	fx_native(H_PED_REQUEST_MODEL, args, 2, 0);
	s_model = model;
	s_row = row;
	s_group = -1;
	s_state = SPOONER_PED_MODEL_WAIT;
	s_polls = 0;
	s_made = 0;
	return 1;
}

int spooner_ped_request_row(int arg)
{
	/* .text 0x8f35..0x8f67: leal -0x200000(%rdx), cmpl $0x67f, ja */
	uint32_t row = (uint32_t)(arg - SPOONER_PED_ROW_ARG_BASE);
	if (row > 0x67f) return 0;
	s_pending = 1;                              /* .text 0x8f50: movl $1, 0x146e38 */
	return spooner_ped_begin(k_rows[row].model, (int)row);
}

int spooner_ped_request_name(const char* text)
{
	uint64_t model = 0;
	int row = -1;
	if (!text || !*text || spooner_ped_resolve(text, &model, &row) == SPOONER_PED_NAME_NOT_PED) {
		fx_sound_fail();                          /* .text 0x932a / 0x943a..0x9458: sound 6 */
		return 0;
	}
	s_pending = 1;                                /* .text 0x9188 / 0x91bd */
	return spooner_ped_begin(model, row);
}

void spooner_ped_reset(void)
{
	s_state = 0; s_group = -1; s_row = -1; s_polls = 0; s_made = 0; s_model = 0; s_pending = 0;
	s_token.lo = 0; s_token.hi = 0; s_ring_count = 0; s_animal_mask = 0; s_cat = 0; s_keyboard = 0;
	for (int i = 0; i < SPOONER_PED_RING; ++i) { s_ring[i][0] = s_ring[i][1] = 0; s_ring_row[i] = 0; }
	(void)s_pad; (void)s_group; (void)s_row;
}

static void machine_tick(void)
{
	/* .text 0x658f7..0x65a5e */
	if (s_state == SPOONER_PED_TOKEN_WAIT) {                           /* .text 0x65997 */
		uint64_t args[2] = {s_token.lo, s_token.hi}, out[4] = {0, 0, 0, 0};
		fx_native(H_PED_POLL_REQUEST, args, 2, out);
		if (out[0] & 1) {
			s_state = SPOONER_PED_READY;                               /* .text 0x659ef */
		} else {
			++s_polls;                                                 /* .text 0x659d3..0x659e8 */
			if ((uint32_t)s_polls >= SPOONER_PED_POLL_MAX) spooner_ped_cancel();
		}
		return;
	}
	if (s_state != SPOONER_PED_MODEL_WAIT) return;                     /* .text 0x6590f */
	uint64_t margs[2] = {s_model, 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_PED_MODEL_LOADED, margs, 2, out);
	if (!(out[0] & 1)) {                                               /* .text 0x65929 */
		++s_polls;                                                     /* .text 0x65a00 */
		if ((uint32_t)s_polls >= SPOONER_PED_POLL_MAX) { spooner_ped_cancel(); return; }
		if ((uint16_t)s_polls % SPOONER_PED_REREQUEST_EVERY == 0) {    /* .text 0x65a20: divw */
			uint64_t rargs[2] = {s_model, 0};
			fx_native(H_PED_REQUEST_MODEL, rargs, 2, 0);               /* .text 0x65a50 */
		}
		return;
	}
	s_token = spooner_ped_game_prepare(s_model);                       /* .text 0x65938..0x65948 */
	if (!(uint32_t)s_token.lo) { spooner_ped_cancel(); return; }       /* .text 0x6594e: testl %eax,%eax */
	spooner_ped_game_start(&s_token);                                  /* .text 0x65968..0x65982 */
	s_state = SPOONER_PED_TOKEN_WAIT;                                  /* .text 0x65984 */
	s_polls = 0;                                                       /* .text 0x6598e */
}

int spooner_ped_remove(const uint64_t handle[2])
{
	/* .text 0x64b78..0x64ba3 (type 3 = ped) with FUN_0015e85c (0x5e85c): an entity is only removed when the pool entry
	 * exists, byte +0x30 is the type, it is not the local ped, and the budget call 0x4226d0 on id +0x9c allows it.
	 * The side state v0.6 also clears here (0x146940, the tracked entity of the Tether feature) is not part of this tree. */
	_Alignas(16) uint64_t slots[2] = {handle[0], handle[1]};
	if (!(slots[0] | slots[1])) return 0;
	uint64_t arg = (uint64_t)(uintptr_t)slots;
	uintptr_t object = (uintptr_t)fx_call(A_ENTITY_FROM_HANDLE, &arg, 1);  /* .text 0x64b7b: FUN_0015bae8 */
	if (!object) return 0;                                                 /* .text 0x64b83 */
	if ((uint8_t)fx_read32(object + 0x30) != 3) return 0;                  /* .text 0x64b88: movzbl 0x30(%rax), cmpl %eax,%r14d */
	if (object == (uintptr_t)fx_read64(A_LOCAL_PED)) return 0;             /* .text 0x64b91..0x64b9e */
	uint64_t id = fx_read32(object + 0x9c);                                /* .text 0x5e870 */
	if (!fx_call(UINT64_C(0x004226d0), &id, 1)) return 0;                  /* .text 0x5e876: movl $0x4226d0,%eax */
	uint64_t obj = object;
	fx_call(UINT64_C(0x020748c0), &obj, 1);                                /* .text 0x5e882: movl $0x20748c0,%eax */
	return 1;
}

/* ---- the ring of spawned peds: .text 0x66527 ---- */
int spooner_ped_ring_push(const uint64_t handle[2], int row, int animal)
{
	unsigned slot = (unsigned)s_ring_count & 0x1f;                     /* .text 0x66545 */
	++s_ring_count;                                                    /* .text 0x66549 */
	spooner_ped_remove(s_ring[slot]);                                  /* .text 0x665b8/0x66605: FUN_00164b40(slot, 3) */
	s_ring[slot][0] = handle[0];
	s_ring[slot][1] = handle[1];
	s_ring_row[slot] = (int16_t)row;                                   /* .text 0x65e48: movw %cx, (%rsi,%rdx,2) */
	if (animal) s_animal_mask |= 1u << slot;                           /* .text 0x65e57 */
	else s_animal_mask &= ~(1u << slot);                               /* .text 0x65e90 */
	return (int)slot;
}

int spooner_ped_ring_slot(int slot, uint64_t handle[2], int* row, int* animal)
{
	if (slot < 0 || slot >= SPOONER_PED_RING) return 0;
	handle[0] = s_ring[slot][0];
	handle[1] = s_ring[slot][1];
	if (row) *row = s_ring_row[slot];
	if (animal) *animal = (int)((s_animal_mask >> slot) & 1u);
	return (handle[0] | handle[1]) != 0;
}

int spooner_ped_ring_live(void)
{
	int n = 0;
	for (int i = 0; i < SPOONER_PED_RING; ++i) n += (s_ring[i][0] | s_ring[i][1]) != 0;
	return n;
}
uint32_t spooner_ped_ring_animal_mask(void) { return s_animal_mask; }

static uintptr_t entity_object(const uint64_t handle[2])
{
	/* FUN_0015bae8 (.text 0x5bae8): zero handle -> 0, else 0xaccc70 with the ADDRESS of the two slots */
	_Alignas(16) uint64_t slots[2] = {handle[0], handle[1]};
	if (!(slots[0] | slots[1])) return 0;
	uint64_t arg = (uint64_t)(uintptr_t)slots;
	return (uintptr_t)fx_call(A_ENTITY_FROM_HANDLE, &arg, 1);
}

static void sweep(void)
{
	/* .text 0x7b2b..0x7bb3 for the ped ring: a slot whose entity is gone is cleared together with its animal bit */
	for (int i = 0; i < SPOONER_PED_RING; ++i) {
		if (!(s_ring[i][0] | s_ring[i][1])) continue;
		if (entity_object(s_ring[i])) continue;
		s_ring[i][0] = s_ring[i][1] = 0;
		s_animal_mask &= ~(1u << i);
	}
}

/* ---- create: .text 0x65d88..0x65e8b ---- */
static int pool_room(void)
{
	/* FUN_0015c1d8 (.text 0x5c1d8): both pools exist and keep 0x200 free entries */
	uint64_t a = valid_pointer(fx_read64((uintptr_t)A_POOL_ROOM_A));
	uint64_t b = valid_pointer(fx_read64((uintptr_t)A_POOL_ROOM_B));
	if (!a || !b) return 0;
	if (fx_read32((uintptr_t)a + 0x10) + 0x200u >= fx_read32((uintptr_t)a + 0xc)) return 0;
	return fx_read32((uintptr_t)b + 0x10) + 0x200u < fx_read32((uintptr_t)b + 0xc);
}

static void entity_handle(uintptr_t object, uint64_t out[2])
{
	/* FUN_0015ce1b (.text 0x5ce1b..0x5ce75) */
	_Alignas(16) uint64_t handle[2] = {0, 0};
	out[0] = out[1] = 0;
	if (!object || !fx_read64(object + SPOONER_PED_OBJECT_HANDLE_FIELD)) return;
	uint64_t args[3] = {(uint64_t)object, (uint64_t)(uintptr_t)handle, 0};
	fx_call(A_HANDLE_FROM_ENTITY, args, 3);                                  /* mode 0: look it up */
	if (!(handle[0] | handle[1])) {
		if (!pool_room()) return;                                             /* .text 0x5ce5a */
		args[2] = 2;
		fx_call(A_HANDLE_FROM_ENTITY, args, 3);                              /* mode 2: create */
	}
	out[0] = handle[0];
	out[1] = handle[1];
}

static int create(const float pos[3], int animal)
{
	if (s_state != SPOONER_PED_READY) return 0;                          /* .text 0x65dab: cmpl $3 */
	uint64_t local = valid_pointer(fx_read64((uintptr_t)A_LOCAL_PED));    /* .text 0x65d9c FUN_0015b09c(0xe0dbcb0) */
	uint32_t id = spooner_ped_registry_id(s_model);                      /* .text 0x65dc8 */
	if (!id || !local) return 0;                                         /* .text 0x65ddd */
	spooner_ped_fill_block(s_block, id, pos, (uintptr_t)local, &s_token);
	uintptr_t ped = spooner_ped_game_build(s_block);                     /* .text 0x5d219 */
	if (!ped) return 0;                                                  /* .text 0x65df7 */
	uint64_t handle[2];
	entity_handle(ped, handle);                                          /* .text 0x65e13 */
	spooner_ped_ring_push(handle, s_row, animal);                        /* .text 0x65e2e */
	++s_made;                                                            /* .text 0x65eac */
	return 1;
}

static int player_front(float out[3])
{
	FxEntity player;
	FxVec3 at;
	if (!fx_player(&player) || !fx_coords(player, &at)) return 0;        /* FUN_0015c598 (.text 0x5c598) */
	float dir[2] = {0.0f, 1.0f};
	/* FUN_0015c6b0 (.text 0x5c6b0): local ped + 0x50 = forward xy, normalised, refused when shorter than 0.01. The
	 * caller (.text 0x7a1a..0x7a46) never tests the result and would read an unset stack buffer; the port keeps (0, 1). */
	uint64_t local = valid_pointer(fx_read64((uintptr_t)A_LOCAL_PED));
	if (local) {
		uint64_t raw = fx_read64((uintptr_t)local + SPOONER_PED_LOCAL_FORWARD);
		union { uint64_t u; float f[2]; } fwd = {.u = raw};
		float len = fsqrt_(__builtin_fmaf(fwd.f[0], fwd.f[0], fwd.f[1] * fwd.f[1]));
		if (!(SPOONER_PED_FORWARD_MIN > len)) { dir[0] = fwd.f[0] / len; dir[1] = fwd.f[1] / len; }
	}
	float pos[3] = {at.x, at.y, at.z};
	spooner_ped_target(pos, dir, out);
	out[2] += 0.9f; /* .text 0x894a: vaddss 0xd3658 before the create call */
	return 1;
}

void spooner_ped_tick(uint32_t frame)
{
	if (frame % SPOONER_PED_SWEEP_EVERY == 0) sweep();                   /* .text 0x79d9..0x79de */
	machine_tick();                                                      /* .text 0x8907 */
	if (s_pending && s_state == SPOONER_PED_READY) {                     /* .text 0x890c..0x892b */
		float at[3];
		int ok = player_front(at) && create(at, 0);                      /* .text 0x8957: esi = 0 */
		if (ok) fx_sound_ok(); else fx_sound_fail();                     /* .text 0x8963: 3 or 6 */
		s_pending = 0;                                                   /* .text 0x896c */
	} else if (s_pending && s_state == SPOONER_PED_IDLE) {               /* .text 0x8975..0x898d */
		s_pending = 0;
		fx_sound_fail();
	}
}

/* ---- keyboard ---- */
int spooner_ped_keyboard_busy(void) { return __atomic_load_n(&s_keyboard, __ATOMIC_ACQUIRE) == 2; }

int spooner_ped_type_action(void)
{
	int idle = 0;
	return __atomic_compare_exchange_n(&s_keyboard, &idle, 1, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

static void trim(char* text)
{
	/* .text 0x8422..0x844f: skip leading spaces, drop trailing spaces */
	char* start = text;
	while (*start == ' ') ++start;
	char* end = start;
	while (*end) ++end;
	while (end > start && end[-1] == ' ') *--end = 0;
	if (start != text) for (char* d = text; (*d++ = *start++) != 0;) {}
}

void spooner_ped_keyboard_tick(int available, int (*open)(const char*, const char*), int (*poll)(char*, unsigned))
{
	if (spooner_ped_keyboard_busy()) {
		char text[SPOONER_PED_TEXT_MAX + 1] = {0};
		int result = poll(text, sizeof text);
		if (!result) return;
		__atomic_store_n(&s_keyboard, 0, __ATOMIC_RELEASE);
		if (result != 1) return;                 /* closed without text: v0.6 .text 0x8013 plays sound 6 for a refused open only */
		text[SPOONER_PED_TEXT_MAX] = 0;
		trim(text);
		spooner_ped_request_name(text);          /* an empty text plays sound 6 inside (.text 0x8455 -> 0x932a) */
	} else {
		int queued = 1;
		if (__atomic_compare_exchange_n(&s_keyboard, &queued, 2, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) &&
		    (!available || !open || !poll || !open(SPOONER_PED_KEYBOARD_TITLE, 0))) {
			__atomic_store_n(&s_keyboard, 0, __ATOMIC_RELEASE);
			fx_sound_fail();                     /* .text 0x8013..0x8016: sound 6 */
		}
	}
}

/* ---- pages ---- */
int spooner_ped_page(int page) { return page == SPOONER_PED_PAGE_CATEGORIES || page == SPOONER_PED_PAGE_LIST; }

const char* spooner_ped_title(int page)
{
	if (page == SPOONER_PED_PAGE_CATEGORIES) return SPOONER_PED_TITLE; /* .text 0xb755b */
	if (page == SPOONER_PED_PAGE_LIST) {                               /* .text 0xb7567 */
		int cat = __atomic_load_n(&s_cat, __ATOMIC_ACQUIRE);
		return k_cats[cat >= 0 && cat < SPOONER_PED_CATEGORY_COUNT ? cat : 0].name;
	}
	return 0;
}

int spooner_ped_enter(int page, int arg)
{
	if (page == SPOONER_PED_PAGE_LIST)                                 /* .text 0x4aceb: r8d < 0x11 ? r8d : 0 */
		__atomic_store_n(&s_cat, (uint32_t)arg < SPOONER_PED_CATEGORY_COUNT ? arg : 0, __ATOMIC_RELEASE);
	return spooner_ped_page(page);
}

int spooner_ped_count(int page)
{
	if (page == SPOONER_PED_PAGE_CATEGORIES) return SPOONER_PED_CATEGORY_COUNT; /* .text 0xa54ff: pushq $0x11 */
	if (page == SPOONER_PED_PAGE_LIST) {                                         /* .text 0xa5503 */
		int cat = __atomic_load_n(&s_cat, __ATOMIC_ACQUIRE);
		return k_cats[cat >= 0 && cat < SPOONER_PED_CATEGORY_COUNT ? cat : 0].count;
	}
	return 0;
}

static char* put_text(char* out, const char* s) { while (*s) *out++ = *s++; *out = 0; return out; }

int spooner_ped_item(int page, int row, MenuItem* item, char* label)
{
	if (row < 0 || row >= spooner_ped_count(page)) return 0;
	if (page == SPOONER_PED_PAGE_CATEGORIES) {
		/* .text 0xa154d..0xa17ec: type 1, page 75, "<name> (<count>)" */
		char* end = put_text(label, k_cats[row].name);
		end = put_text(end, " (");
		char digits[8];
		int n = 0, c = k_cats[row].count;
		do { digits[n++] = (char)('0' + c % 10); c /= 10; } while (c);
		while (n) *end++ = digits[--n];
		put_text(end, ")");
		*item = (MenuItem){.type = 1, .page = SPOONER_PED_PAGE_LIST, .arg = row, .label = label};
		return 1;
	}
	int cat = __atomic_load_n(&s_cat, __ATOMIC_ACQUIRE);
	if (cat < 0 || cat >= SPOONER_PED_CATEGORY_COUNT) cat = 0;
	int index = k_cats[cat].first + row;
	/* .text 0xa17ad..0xa17ec: action 0x37, arg 0x200000 + first + row, label from the row's own name */
	put_text(label, game_name(kModels[index].label_hash, kModelText + kModels[index].text_offset));
	*item = (MenuItem){.type = 0, .action = SPOONER_MENU_ACTION_TYPE_NAME, .arg = SPOONER_PED_ROW_ARG_BASE + index,
	                   .label = label};
	return 1;
}

int spooner_ped_action(int page, uint8_t action, int arg)
{
	if (action != SPOONER_MENU_ACTION_TYPE_NAME) return 0;
	if (page == SPOONER_PED_PAGE_LIST) return spooner_ped_request_row(arg);
	if (page == SPOONER_MENU_PAGE_SPAWN && arg == SPOONER_PED_ARG_TYPE_NAME) return spooner_ped_type_action();
	return 0;
}

void spooner_ped_route(int parent, MenuItem* item)
{
	if (parent == SPOONER_MENU_PAGE_SPAWN && item->type == 0 && item->action == SPOONER_MENU_ACTION_UNAVAILABLE &&
	    item->arg == 74) {
		item->type = 1;
		item->page = SPOONER_PED_PAGE_CATEGORIES;
		item->action = 0;
		item->arg = 0;
	}
}
