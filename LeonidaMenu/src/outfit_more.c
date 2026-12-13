/* Outfit presets + Soft swap, second pass. Transcribed from leonida06-menu.elf (see outfit_more.h).
 *
 * EVIDENCE. Dispatcher 0x5b9cf adds 0x400000 to the handler; plain game calls and game data have no
 * bias. Every native define carries "v0.6 0x<site>" and is checked by tools/v06_port.py --verify.
 *
 *   0x5ef7e  model hash -> u32 model index: count u32 0xe961804, buckets at 0xe961810 stride 0x58
 *            (+0x00 key ptr, +0x0c n, +0x10 key array of u64, +0x20 value array of u32); bucket = hash % count.
 *   0x5efe7  (id, flag) -> info: n = id & 0x3fffff; pointers 0xeb58078 (bitmap) / 0xeb58058 (table), stride u32
 *            0xeb58060; with flag the bit n of the bitmap must be set; result must be aligned, 0x10000..2^47.
 *   0x5f096  info +0x68: 0xae2449ef -> 1, 0xe472b687 -> 0, other -> -1 (invalid pointer -> -1).
 *   0x5e79c  item table rodata 0xf3a20, 0x2850 bytes, stride 0x14; item +0x12 type, +0x13 flags.
 *   0x5e09d  pair list at obj +0x50, count +0x4c (>= 0x100 or null -> 0), key = first u32 of each pair.
 *   0x5dbfb  append pair; full when count >= cap (+0x48) or ptr null: new cap = count + 8, alloc 0x9d0100
 *            (size, 4), copy 2*count u32, free 0x7a4ca0(old).
 *   0x5dfbd  registry: info = 0x985520(*(entity+0x9c)); n = info+0x160 (<= 0xff); entry i = *(info+0x168+(i/3)*8)
 *            + (i%3)*0x28: {+0 ptr p, +8 ptr q}; out {q[0], q[1], p ? p[0x54] : 0, q[4]}.
 *   0x5d784  (handle, id, hash): value = registry[hash].d; pool = 0xb506570 + (id << 7); needs list(pool) to hold
 *            value, then REMOVE native 0x6fb1940 {id, value} and for every registry entry with d == value
 *            not yet in the list: APPLY native 0x6faf1d0 {id, b<<32|a}, if refused append (a, b).
 *   0x619be  open 0x6faefa0 (0 slots) -> u16 id; fill 0x6fb2990 (3 slots {h0, h1, id}); 0x5d533 appearance
 *            copy when fill bit 0; count must be 1..0xff else release 0x6faeea0 {id} and -1; else copy count u64
 *            to 0x13b340 and return the count.
 *   0x620d7  publishes the swap record to 0x92000008d0 + idx*16 as 0x5357320000000000 | (byte << 32) | u32 +0x20
 *            (inactive: both words 0; 0x92000008d8 + idx*16 carries +0x10 or 0).
 *   0x60c5e  stop restore (see om_swap_restore).  0x60235 stop: walk/voice(idx, 1), 0x60c5e, active = 0, 0x620d7,
 *            SWAP_ACTIVE native 0x70d6590 via wrapper 0x5d01a (2 slots).
 *   .text 0x10e2..0x1190 tick head.
 * Blocked: 0x5d533 + 0x5d967 + 0x5cdff + 0x5df33 + 0x5de49 + 0x5de07 + 0x5dcbf (snapshot appearance copy, writes
 * the 0x129250 table and calls 0x2ec0430), 0x61093/0x61114/0x61262/0x61306 (swap tick tail) and the swap start
 * path .text 0x230ea. */
#include "outfit_more.h"
#include "outfit_extra.h"
#include <stddef.h>

#define H_ITEM_APPLY 0x6faf1d0u   /* v0.6 0x5f937 */
#define H_ITEM_REMOVE 0x6fb1940u  /* v0.6 0x5ff52 */
#define H_SNAP_RELEASE 0x6faeea0u /* v0.6 0x5fccf */
#define H_SNAP_OPEN 0x6faefa0u    /* v0.6 0x619d6 */
#define H_SNAP_FILL 0x6fb2990u    /* v0.6 0x61a36 */
#define H_REQUEST_MODEL 0x70d1e10u /* v0.6 0x1164 */
#define H_SWAP_ACTIVE 0x70d6590u  /* v0.6 0x60283 */

#define G_MODEL_COUNT 0xe961804u  /* site .text 0x5ef7e */
#define G_MODEL_BUCKETS 0xe961810u /* site .text 0x5ef96 */
#define G_INFO_BITMAP 0xeb58078u  /* site .text 0x5f000 */
#define G_INFO_TABLE 0xeb58058u   /* site .text 0x5f010 */
#define G_INFO_STRIDE 0xeb58060u  /* site .text 0x5f04d */
#define G_ID_TABLE 0xb50c730u     /* site .text 0x6109d */
#define G_FN_ALLOC 0x9d0100u      /* site .text 0x5dc46 */
#define G_FN_FREE 0x7a4ca0u       /* site .text 0x5dc7a */
#define G_FN_PED_INFO 0x985520u   /* site .text 0x5dfd6 */
#define G_SNAP_POOL 0xb506570u    /* site .text 0x5d7dd */
#define G_SWAP_PUBLISH 0x92000008d0ull /* site .text 0x62141 */
#define K_ID_MASK 0x3fffffu       /* site .text 0x5effa */
#define K_CLASS_A 0xae2449efu     /* site .text 0x5f0ce */
#define K_CLASS_B 0xe472b687u     /* site .text 0x5f0c4 */
#define K_PUBLISH_TAG 0x5357320000000000ull /* site .text 0x62117 */
#define K_REREQUEST 0x96u         /* site .text 0x1154 */

OmReg g_omReg[OM_REG_CAP];
uint64_t g_omItems[OM_ITEM_BUF_CAP];
uint32_t g_omSnapId;
uintptr_t g_omSnapPool;

static int ptr_ok(uint64_t p) { return p >= 0x10000ull && p < 0x800000000000ull && (p & 7u) == 0; }

_Static_assert(offsetof(OmSwapRec, hash) == 8 && offsetof(OmSwapRec, restore) == 0x10 && offsetof(OmSwapRec, index_save) == 0x20 &&
               offsetof(OmSwapRec, index_want) == 0x24 && offsetof(OmSwapRec, request_t) == 0x28 && offsetof(OmSwapRec, info) == 0x40,
               "swap record layout (0x60c5e, 0x10e2)");

/* ---- resolvers ---- */
uintptr_t om_model_index(uint64_t hash)
{
	uint32_t n = fx_read32(G_MODEL_COUNT);
	if (!n) return 0;
	uint64_t b = (hash % n) * 0x58u;
	uint64_t keys = fx_read64((uintptr_t)(G_MODEL_BUCKETS + b));
	uint64_t vals = fx_read64((uintptr_t)(G_MODEL_BUCKETS + 0x10 + b));
	if (!keys || !vals) return 0;
	uint32_t cnt = fx_read32((uintptr_t)(G_MODEL_BUCKETS - 4 + b));
	for (uint64_t i = 0; i != (uint64_t)cnt; i++)
		if (fx_read64((uintptr_t)(keys + i * 8)) == hash) return (uintptr_t)(vals + i * 4);
	return 0;
}

uintptr_t om_info_of(uint32_t id, int flag)
{
	uint32_t n = id & K_ID_MASK;
	uint64_t bm = fx_read64(G_INFO_BITMAP), tab = fx_read64(G_INFO_TABLE);
	if (!ptr_ok(bm)) bm = 0;
	if (!ptr_ok(tab)) tab = 0;
	if (n == K_ID_MASK || !tab) return 0;
	if (flag) {
		if (!bm) return 0;
		uint32_t byte = fx_read32((uintptr_t)(bm + (n >> 3))) & 0xffu;
		if (!((byte >> (id & 7u)) & 1u)) return 0;
	}
	uint64_t v = fx_read64((uintptr_t)(tab + (uint64_t)fx_read32(G_INFO_STRIDE) * n));
	return (v & 7u) || v < 0x10000ull || v >= 0x800000000000ull ? 0 : (uintptr_t)v;
}

int om_info_class(uintptr_t info)
{
	if (!ptr_ok(info)) return -1;
	uint32_t c = fx_read32(info + 0x68);
	if (c == K_CLASS_A) return 1;
	return c == K_CLASS_B ? 0 : -1;
}

uintptr_t om_info_of_hash(uint64_t hash)
{
	uintptr_t p = om_model_index(hash);
	return p ? om_info_of(fx_read32(p), 0) : 0;
}

/* ---- item table ---- */
#include "outfit_more_items.inc"

const uint32_t* om_item_find(uint32_t id)
{
	if (!id) return 0;
	for (int i = 0; i < OM_ITEM_COUNT; i++) if (kOmItems[i][0] == id) return kOmItems[i];
	return 0;
}
uint32_t om_item_type(const uint32_t* e) { return (e[4] >> 16) & 0xffu; }
uint32_t om_item_flags(const uint32_t* e) { return (e[4] >> 24) & 0xffu; }

/* ---- pair list ---- */
int om_list_contains(uintptr_t obj, uint32_t key)
{
	uint64_t p = fx_read64(obj + 0x50);
	uint32_t n = fx_read32(obj + 0x4c);
	if (!p || n >= 0x100) return 0;
	for (uint32_t i = 0; i < n; i++) if (fx_read32((uintptr_t)(p + (uint64_t)i * 8)) == key) return 1;
	return 0;
}

int om_list_append(uintptr_t obj, uint32_t a, uint32_t b)
{
	uint32_t n = fx_read32(obj + 0x4c);
	uint64_t p = fx_read64(obj + 0x50);
	if (n >= fx_read32(obj + 0x48) || !p) {
		uint64_t ar[2] = {(uint64_t)(n + 8u) * 8u, 4}, np = fx_call(G_FN_ALLOC, ar, 2);
		if (!np) return 0;
		if (p) {
			for (uint32_t i = 0; i < n * 2u; i++) fx_write32((uintptr_t)(np + i * 4u), fx_read32((uintptr_t)(p + i * 4u)));
			uint64_t fr[1] = {p};
			fx_call(G_FN_FREE, fr, 1);
		}
		fx_write32(obj + 0x50, (uint32_t)np); fx_write32(obj + 0x54, (uint32_t)(np >> 32));
		fx_write32(obj + 0x48, n + 8u);
		p = np;
	}
	fx_write32((uintptr_t)(p + (uint64_t)n * 8), a);
	fx_write32((uintptr_t)(p + (uint64_t)n * 8 + 4), b);
	fx_write32(obj + 0x4c, n + 1u);
	return 1;
}

/* ---- registry ---- */
int om_registry_collect(const uint64_t handle[2])
{
	uintptr_t ob = fx_entity_from_handle(handle);
	uint64_t info = 0;
	uint32_t n = 0;
	if (ob) { uint64_t a[1] = {fx_read32(ob + 0x9c)}; info = fx_call(G_FN_PED_INFO, a, 1); }
	if (info) n = fx_read32((uintptr_t)info + 0x160);
	int out = 0;
	for (uint32_t i = 0; info && n <= 0xff && i < n && out < 0x100; i++) {
		uint64_t row = fx_read64((uintptr_t)(info + 0x168 + (i / 3) * 8));
		if (!row) continue;
		uint64_t q = fx_read64((uintptr_t)(row + (i % 3) * 0x28 + 8));
		if (!q) continue;
		uint64_t p = fx_read64((uintptr_t)(row + (i % 3) * 0x28));
		g_omReg[out].a = fx_read32((uintptr_t)q);
		g_omReg[out].b = fx_read32((uintptr_t)q + 4);
		g_omReg[out].c = p ? fx_read32((uintptr_t)p + 0x54) : 0;
		g_omReg[out].d = fx_read32((uintptr_t)q + 0x10);
		out++;
	}
	return out;
}

int om_tattoo_remove(const uint64_t handle[2], uint32_t id, uint32_t hash)
{
	int n = om_registry_collect(handle), done = 0;
	uint32_t value = 0;
	for (int i = 0; i < n && !value; i++) value = g_omReg[i].a == hash ? g_omReg[i].d : 0;
	if (!value) return 0;
	uintptr_t pool = (uintptr_t)G_SNAP_POOL + ((uintptr_t)(id & 0xffffu) << 7);
	if (om_list_contains(pool, hash)) return 0;
	if (!om_list_contains(pool, value)) return 0;
	uint64_t out[4] = {0, 0, 0, 0}, a[2] = {id, value};
	fx_native(H_ITEM_REMOVE, a, 2, out);
	if (!(out[0] & 1)) return 0;
	for (int i = 0; i < n; i++) {
		if (g_omReg[i].d != value) continue;
		if (om_list_contains(pool, g_omReg[i].a)) continue;
		uint64_t b[2] = {id, ((uint64_t)g_omReg[i].b << 32) | g_omReg[i].a};
		out[0] = 0;
		fx_native(H_ITEM_APPLY, b, 2, out);
		if (!(out[0] & 1) && !om_list_append(pool, g_omReg[i].a, g_omReg[i].b)) break;
		done++;
	}
	return done;
}

/* ---- snapshot ---- */
int om_snapshot_open(const uint64_t handle[2], OmAppearanceCopy copy)
{
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_SNAP_OPEN, 0, 0, out);
	g_omSnapId = (uint32_t)out[0];
	if ((uint16_t)out[0] == 0xffffu) return -1;
	uint32_t id = (uint32_t)(out[0] & 0xffffu);
	g_omSnapPool = (uintptr_t)G_SNAP_POOL + ((uintptr_t)id << 7);
	uint64_t a[3] = {handle[0], handle[1], id}, fo[4] = {0, 0, 0, 0};
	fx_native(H_SNAP_FILL, a, 3, fo);
	int fill = (int)(fo[0] & 1), fail = 1;
	if (fill) { if (copy) copy(handle, g_omSnapId); fail = 0; }
	uint64_t ptr = fx_read64(g_omSnapPool + 0x50);
	uint32_t cnt = fx_read32(g_omSnapPool + 0x4c);
	if (!ptr || fail || cnt == 0 || cnt >= 0x100) {
		uint64_t r[1] = {g_omSnapId}, ro[4] = {0, 0, 0, 0};
		fx_native(H_SNAP_RELEASE, r, 1, ro);
		return -1;
	}
	for (uint32_t i = 0; i < cnt; i++) g_omItems[i] = fx_read64((uintptr_t)(ptr + (uint64_t)i * 8));
	return (int)cnt;
}

uint64_t om_id_table_lookup(uint32_t id, uint32_t* out_c)
{
	uint64_t obj = fx_read64(G_ID_TABLE); /* 0x5b09c: *(ptr) must be a valid pointer */
	if (!ptr_ok(obj)) return 0;
	uint32_t n = fx_read32((uintptr_t)obj);
	uint64_t base = fx_read64((uintptr_t)obj + 8);
	if (!id || !base || n == 0) return 0;
	uint32_t i = id, left = n;
	while (left--) {
		uint32_t slot = i & (n - 1u);
		uintptr_t e = (uintptr_t)(base + (uint64_t)slot * 0x18);
		uint32_t k = fx_read32(e);
		if (!k) return 0;
		if (k == id) { if (out_c) *out_c = fx_read32(e + 0xc); return fx_read64(e + 0x10); }
		i++;
	}
	return 0;
}

uint32_t om_reg_find_378(const uint64_t handle[2])
{
	uintptr_t ob = fx_entity_from_handle(handle);
	if (!ob) return 0;
	uint64_t a[1] = {fx_read32(ob + 0x9c)}, info = fx_call(G_FN_PED_INFO, a, 1);
	uint32_t n = info ? fx_read32((uintptr_t)info + 0x160) : 0;
	if (info && n > 0xff) return 0;
	for (uint32_t i = 0; info && i < n; i++) {
		uint64_t row = fx_read64((uintptr_t)(info + 0x168 + (i / 3) * 8));
		if (!row) continue;
		uint64_t p = fx_read64((uintptr_t)(row + (i % 3) * 0x28)), q = fx_read64((uintptr_t)(row + (i % 3) * 0x28 + 8));
		if (p && q && fx_read32((uintptr_t)p + 0x54) == 0x378ad10cu) return fx_read32((uintptr_t)q);
	}
	return 0;
}

uint32_t om_xorshift(uint32_t* s, uint32_t mod)
{
	uint32_t x = *s;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	*s = x;
	return mod ? x % mod : 0;
}

/* ---- swap records ---- */
void om_swap_publish(int idx, const OmSwapRec* r, uint8_t wv_byte)
{
	uintptr_t lo = (uintptr_t)(G_SWAP_PUBLISH + (uint64_t)idx * 16), hi = lo + 8;
	uint64_t a, b;
	if (!r || !r->active) { a = 0; b = 0; }
	else { a = K_PUBLISH_TAG | ((uint64_t)wv_byte << 32) | r->index_save; b = r->restore; }
	fx_write32(lo, (uint32_t)a); fx_write32(lo + 4, (uint32_t)(a >> 32));
	fx_write32(hi, (uint32_t)b); fx_write32(hi + 4, (uint32_t)(b >> 32));
}

int om_swap_restore(const OmSwapRec* r)
{
	uintptr_t p = om_model_index(r->hash);
	if (p) fx_write32(p, r->index_save);
	if (r->info && fx_read64(r->info + 0x60) == r->hash && om_info_class(r->info) < 0) {
		fx_write32(r->info + 0x60, (uint32_t)r->restore); fx_write32(r->info + 0x64, (uint32_t)(r->restore >> 32));
		return 1;
	}
	return 0;
}

int om_swap_stop(OmSwapRec* r, int idx, const void* wv_table, uint64_t* active_out)
{
	if (!r->active) return 0;
	oe_walkvoice_copy((const OeWalkVoiceRec*)wv_table, idx, 1, r->info);
	om_swap_restore(r);
	r->active = 0;
	om_swap_publish(idx, r, 0);
	uint64_t v = oe_swap_active(r->restore);
	if (active_out) *active_out = v;
	return 1;
}

int om_swap_tick_head(OmSwapRec* r, int idx, uint32_t now, const void* wv_table, int keep)
{
	int fl = 0;
	if (!r->active) return 0;
	uintptr_t p = om_model_index(r->hash);
	if (p && fx_read32(p) != r->index_want && om_info_of(r->index_want, 1)) { fx_write32(p, r->index_want); fl |= 1; }
	if (r->info && fx_read64(r->info + 0x60) != r->hash) {
		fx_write32(r->info + 0x60, (uint32_t)r->hash); fx_write32(r->info + 0x64, (uint32_t)(r->hash >> 32)); fl |= 2;
	}
	if (r->info) oe_walkvoice_copy((const OeWalkVoiceRec*)wv_table, idx, keep, r->info);
	if (now - r->request_t >= K_REREQUEST) { r->request_t = now; oe_request_model(r->restore); fl |= 4; }
	return fl;
}

const char* om_row_status(int row)
{
	switch (row) {
	case OM_ROW_WALKVOICE: return "swap start path .text 0x230ea (0x61093/0x61114/0x61262 info copy)";
	case OM_ROW_SWAP_LUCIA: case OM_ROW_SWAP_JASON: return "swap start .text 0x230ea; tick tail 0x61306";
	case OM_ROW_SAVE: case OM_ROW_UNDO: return "0x6055d slot copy + 0x5d533 appearance copy";
	case OM_ROW_LOAD: return "0x664e completion + 0x5f39c engine";
	case OM_ROW_NAKED: case OM_ROW_RANDOM: case OM_ROW_TATTOOS:
	case OM_ROW_RANDOM_NEAREST: case OM_ROW_TATTOOS_NEAREST: return "0x5f39c engine: 0x5d533/0x5d967 snapshot copy";
	default: return "unknown row";
	}
}
