/* kWeaponInventory helpers, see inventory_more.h.
 *
 * EVIDENCE (leonida06-menu.elf; runtime handler = dispatcher imm + 0x400000, plain calls/reads carry no bias):
 *  .text 0x6e234  FUN_0016e234(idx): lea -0x3b; cmp $-5; ja -> 5   i.e. idx 0x37..0x3a grant 5, else
 *                 tail jmp 0x6e3e6(table[idx*0x1c], 0xfa).
 *  .text 0x6e3e6  FUN_0016e3e6(hash,want): asset 0x1ed7be0 -> +0x28 -> (+0x110 u16 != 0) -> +0x108 -> *p -> +0x28 ->
 *                 +0x1c item id; info = 0x65f22; max = 0x42b0080(info,id,0) (-1: unlimited); have =
 *                 0x834a90(info+0x190,id); result = want clipped to max-have, 0 when that is <= 0.
 *  .text 0x6e25d  FUN_0016e25d(idx,amount): zeroes 0x88 + 0x70 byte scratch, +0x64 hash, +0x70 0xbc9403c8,
 *                 +0x74 amount, +0x78 0xa1212100, calls 0x3d14bf0(out,info+0x190,s1,s2); ok = out != 0 && out != *0xdb96260.
 *  .text 0x60ce9  native 0x6d791b0, 5 slots {ped0,ped1,hash,0,0}, out bit 0.
 *  .text 0x6e37a  native 0x6d88ca0, 4 slots {ped0,ped1,&words,0x3b8f078a}; words = args[4]/args[5] split hi,lo.
 *  .text 0x38512  carry slots; .text 0x60d4f proxy stage (fields +0x18..+0x28 of the context). */
#include "inventory_more.h"

#define H_HAS_WEAPON 0x71791b0u  /* v0.6 0x60d1c: 0x6d791b0, 5 slots {ped0,ped1,hash,0,0} */
#define H_NOTE 0x7188ca0u        /* v0.6 0x6e3d6: 0x6d88ca0, 4 slots {ped0,ped1,&words,tag} */
#define G_ASSET_LOOKUP 0x1ed7be0u /* .text 0x6e3f4 */
#define G_OBJ_FROM_ID 0x1edff60u  /* .text 0x65f3b */
#define G_MAX_AMOUNT 0x42b0080u   /* .text 0x6e4d7 */
#define G_HAVE 0x834a90u          /* .text 0x6e4ef */
#define G_GIVE 0x3d14bf0u         /* .text 0x6e2c8 */
#define G_LOCAL_PED 0xe0dbcb0ull  /* .text 0x65f26 */
#define G_INVALID_TXN 0xdb96260ull /* .text 0x6e315 */
#define G_CTX_ARRAY 0xc71ee78ull  /* .text 0x60d60 */
#define G_CTX_COUNT 0xc71ee80ull  /* .text 0x60d76, u16 */
#define K_CTX_ID 0x8171d92u       /* .text 0x60d9e */
#define K_CTX_MAGIC 0xa72fa80u    /* .text 0x60dc9 */
#define K_GRANT_MAX 0xfau         /* .text 0x6e24c */
#define K_NOTE_TAG 0x3b8f078aull  /* .text 0x6e3c7 */
#define K_GIVE_A 0xbc9403c8u      /* .text 0x6e2ec */
#define K_GIVE_B 0xa1212100u      /* .text 0x6e2f6 */

const uint32_t kWiHash[0x6f] = {
	0x63701876u, 0x29eb8ae0u, 0xb46f4efeu, 0x362c337eu, 0x5875b5dcu, 0x58a6daa2u,
	0x9fcad864u, 0xa0f6d6a7u, 0x63900e61u, 0xb0942fb7u, 0x796a1f2au, 0xa96d4140u,
	0x40c2bfb8u, 0x78f78badu, 0x5ea6e528u, 0x3b209582u, 0x42a2194au, 0x9b877501u,
	0xedda1bf8u, 0x241c85a2u, 0x817f229bu, 0x73c0e6bdu, 0xf238661cu, 0x2e40179cu,
	0xa4c51aaeu, 0x218cbd7du, 0x8a47693cu, 0x62315124u, 0x6ee185acu, 0xdd26fa33u,
	0x3a7f4de1u, 0xf6a49c8cu, 0xd20c3144u, 0x298d4e30u, 0x1cdd313eu, 0x01b42dd9u,
	0x5dd5e66du, 0xb371b958u, 0xe685e32fu, 0xacbf3e81u, 0xcf339c0du, 0x77080f3eu,
	0x5694b416u, 0xf6f083a9u, 0x2f824957u, 0x13a8dc79u, 0x3db03763u, 0xc4e9d4edu,
	0xd1882243u, 0xf2fb85f4u, 0x9c7767feu, 0x7115d13au, 0x1fef3cbdu, 0x5ddf8e20u,
	0x9a605b86u, 0x82ace2d4u, 0xc24e18bfu, 0x517ab3f0u, 0x25eae03cu, 0xa13bcf8eu,
	0x7f0243feu, 0xe33bf980u, 0xcecd88abu, 0xf591e1d5u, 0xa856495au, 0x29e48687u,
	0x304358edu, 0xe9578d10u, 0x8d6185fcu, 0x98e79c22u, 0xf59f9d17u, 0xd5b28de0u,
	0x92b24a47u, 0x4969611cu, 0xd39bacd9u, 0xec26da4au, 0xbb98e9a9u, 0x1f1a340cu,
	0x6b992eeeu, 0xed6e6008u, 0x72e7b75cu, 0x2edafb4bu, 0xdc972f17u, 0x25dcbaccu,
	0xfb1f3128u, 0x027df103u, 0x44b3e022u, 0xa17b7528u, 0x3def9f33u, 0xc64cc482u,
	0x8a545ec9u, 0x6531e559u, 0x665a20b5u, 0x0208ac5fu, 0xb77a8708u, 0x300aea9fu,
	0x2b14d923u, 0x9bfbea47u, 0x74fbf8d2u, 0x1d1eabbbu, 0x7b806aceu, 0xc35c9bf1u,
	0x6d3c24f6u, 0x48281305u, 0x9b1c613cu, 0xa6023444u, 0xccca787du, 0xeba4bbdeu,
	0xa2fb1caeu, 0xa120af7bu, 0xd17e2826u,
};
const uint32_t kWiHasHash[0x6f] = {
	0x6ad6a697u, 0x120dd084u, 0x218d1b9bu, 0x56942dedu, 0x25df60b3u, 0x086fe8e8u,
	0xf54dc2eau, 0xf98c69fcu, 0x0b5a2363u, 0x4d962bb7u, 0x2e6b942du, 0x985d9d85u,
	0xee6e6e53u, 0x24de69e6u, 0x974ce4e8u, 0xb457ddecu, 0xefca4c63u, 0x10a512dcu,
	0x475fc6ebu, 0x09c23e69u, 0x742ab553u, 0x14374787u, 0x097f53adu, 0x09bac92du,
	0x43530bb0u, 0x2bcfb20au, 0xa50658fcu, 0xa99deb62u, 0x3e1d1cf3u, 0x38bcf7b8u,
	0xe6ff6be3u, 0x13063edeu, 0xb5717120u, 0xae11dba5u, 0x98ae91c3u, 0x0ae05fb7u,
	0xba1880bau, 0xc8f6b31du, 0x5f99671cu, 0x57f5acd1u, 0x06d4222du, 0x43a642c7u,
	0xf454b5bau, 0xb5f1f0bfu, 0x85c04711u, 0x41614431u, 0xae75aedbu, 0x09e378feu,
	0x636719b7u, 0xbe776f6au, 0x85e99abeu, 0x087c514fu, 0x48f1a820u, 0xb66cd0a9u,
	0xe079f2a8u, 0xe3de6b57u, 0x400f8bb1u, 0x3dc9a051u, 0xed91b978u, 0xc0d07de1u,
	0x20751c7cu, 0x66e5cbb0u, 0xa6dc2f7fu, 0xa8dd9075u, 0x2d41f098u, 0x2ed3826au,
	0xcc57d712u, 0xad58b854u, 0x02dafeafu, 0x4f7b3770u, 0x70c76554u, 0xcfca330bu,
	0x90dfafceu, 0x213d04f1u, 0xf49ee9d4u, 0x3ebd451cu, 0xe374e2b9u, 0x712ac488u,
	0xd3b62165u, 0x75828886u, 0x3cef87eeu, 0x10139f89u, 0x82b1c22au, 0x523c8dc6u,
	0x9213a203u, 0x16e9b2a8u, 0x53dc197fu, 0x2e6b55b2u, 0x1229c973u, 0xf9c11f71u,
	0x656e540bu, 0x133a5789u, 0x4c2b9285u, 0x4831bc23u, 0x6842f488u, 0x563a56b8u,
	0x92681488u, 0xfc7f22adu, 0x1d95e4b8u, 0xb0311fd8u, 0xde99368bu, 0xd63a3bbcu,
	0x9867643bu, 0xf91bf1a8u, 0x3387f7c9u, 0x3f50746fu, 0x8603b6c8u, 0xc508a0cau,
	0x3ad86e4du, 0xcd0575a9u, 0x4b701a1cu,
};

static int ptr_ok(uint64_t p) { return p >= 0x10000u && p < 0x800000000000ull && !(p & 7u); } /* 0x65f4b shape */

int wim_index_of_hash(uint32_t hash)
{
	for (unsigned i = 0; i < WIM_N; i++) if (kWiHash[i] == hash) return (int)i;
	return -1;
}

uintptr_t wim_ped_info(void)
{
	const uint64_t ctx = fx_read64(G_LOCAL_PED);
	if (!ptr_ok(ctx)) return 0;
	const uint64_t id[1] = {fx_read32((uintptr_t)ctx + 0x9c)};
	const uint64_t obj = fx_call(G_OBJ_FROM_ID, id, 1);
	if (!ptr_ok(obj)) return 0;
	const uint64_t info = fx_read64((uintptr_t)obj + 0x18);
	return ptr_ok(info) ? (uintptr_t)info : 0;
}

int wim_has_weapon(FxEntity ped, uint32_t hash)
{
	const uint64_t a[5] = {ped.slot[0], ped.slot[1], hash, 0, 0};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_HAS_WEAPON, a, 5, out);
	return (int)(out[0] & 1u);
}

uint32_t wim_ammo_room(uint32_t hash, uint32_t want)
{
	const uint64_t l[1] = {hash};
	uint64_t p = fx_call(G_ASSET_LOOKUP, l, 1);
	if (!ptr_ok(p)) p = 0; else p = fx_read64((uintptr_t)p + 0x28);
	if (!ptr_ok(p)) return 0;
	if ((uint16_t)fx_read32((uintptr_t)p + 0x110) == 0) return 0;
	p = fx_read64((uintptr_t)p + 0x108);
	if (!ptr_ok(p)) return 0;
	p = fx_read64((uintptr_t)p);
	if (!ptr_ok(p)) return 0;
	p = fx_read64((uintptr_t)p + 0x28);
	if (!ptr_ok(p)) return 0;
	const uint32_t id = fx_read32((uintptr_t)p + 0x1c);
	if (!id) return 0;
	const uintptr_t info = wim_ped_info();
	if (!info) return 0;
	if (!ptr_ok(fx_read64(info + 0x198))) return 0;
	const uint64_t m[3] = {info, id, 0};
	const int64_t max = (int64_t)fx_call(G_MAX_AMOUNT, m, 3);
	int64_t room, w = want;
	if (max == -1) room = want;
	else {
		const uint64_t h[2] = {info + 0x190, id};
		room = max - (int64_t)(int32_t)fx_call(G_HAVE, h, 2);
		if (room < w) w = room;
	}
	return room > 0 ? (uint32_t)w : 0;
}

uint32_t wim_grant_amount(int idx)
{
	if (idx < 0 || idx >= (int)WIM_N) return 5;
	if (idx >= 0x37 && idx <= 0x3a) return 5;
	return wim_ammo_room(kWiHash[idx], K_GRANT_MAX);
}

int wim_give(int idx, uint32_t amount)
{
	static _Alignas(32) uint8_t s1[0x88], s2[0x70];
	static uint32_t out;
	if (idx < 0 || idx >= (int)WIM_N) return 0;
	const uintptr_t info = wim_ped_info();
	if (!info) return 0;
	for (unsigned i = 0; i < sizeof s1; i++) s1[i] = 0;
	for (unsigned i = 0; i < sizeof s2; i++) s2[i] = 0;
	out = 0;
	*(uint32_t *)(s1 + 0x64) = kWiHash[idx];
	*(uint32_t *)(s1 + 0x70) = K_GIVE_A;
	*(uint32_t *)(s1 + 0x74) = amount;
	*(uint32_t *)(s1 + 0x78) = K_GIVE_B;
	const uint64_t a[4] = {(uint64_t)(uintptr_t)&out, info + 0x190, (uint64_t)(uintptr_t)s1, (uint64_t)(uintptr_t)s2};
	fx_call(G_GIVE, a, 4);
	const uint32_t bad = fx_read32((uintptr_t)G_INVALID_TXN);
	return out != 0 && out != bad;
}

uint32_t wim_owner_id(uintptr_t obj)
{
	const uint64_t p = fx_read64(obj + 0x38);
	return ptr_ok(p) ? fx_read32((uintptr_t)p + 8) : 0;
}

void wim_note(FxEntity ped, const uint64_t args[8])
{
	static uint32_t w[4];
	w[0] = (uint32_t)(args[4] >> 32); w[1] = (uint32_t)args[4];
	w[2] = (uint32_t)(args[5] >> 32); w[3] = (uint32_t)args[5];
	const uint64_t a[4] = {ped.slot[0], ped.slot[1], (uint64_t)(uintptr_t)w, K_NOTE_TAG};
	fx_native(H_NOTE, a, 4, 0);
}

int wim_carry_forced(uintptr_t info)
{
	return ptr_ok(info) && fx_read32(info + 0x3c4) == 0x40 && fx_read32(info + 0x3c8) == 0x40;
}

void wim_carry_apply(uintptr_t info, uint32_t saved[2])
{
	for (unsigned off = 0x3c4; off != 0x3cc; off += 4) {
		const uint32_t cur = fx_read32(info + off);
		if (cur == 0x40) continue;
		saved[(off - 0x3c4) / 4] = cur;
		fx_write32(info + off, 0x40);
	}
}

int wim_carry_restore(uintptr_t info, const uint32_t saved[2])
{
	if (!wim_carry_forced(info)) return 0;
	fx_write32(info + 0x3c4, saved[0]); fx_write32(info + 0x3c8, saved[1]);
	return 1;
}

uintptr_t wim_proxy_find(void)
{
	const uint64_t base = fx_read64(G_CTX_ARRAY);
	uint32_t n = base ? (uint16_t)fx_read32((uintptr_t)G_CTX_COUNT) : 0;
	uint64_t hit = 0;
	if (n > 0xfff) return 0;
	for (uint32_t i = 0; i < n && !hit; i++) {
		const uintptr_t e = (uintptr_t)base + 0x10 + (uintptr_t)i * 0x18;
		if (fx_read32(e - 0x10) == K_CTX_ID && (uint16_t)fx_read32(e) == 1) hit = fx_read64((uintptr_t)fx_read64(e - 8));
	}
	return hit && fx_read64((uintptr_t)hit) == K_CTX_MAGIC ? (uintptr_t)hit : 0;
}

int wim_proxy_stage(uintptr_t ctx, int idx, uint32_t a, uint32_t b, uint32_t saved[5])
{
	if (!ctx || idx < 0 || idx >= (int)WIM_N) return 0;
	for (int i = 0; i < 5; i++) saved[i] = fx_read32(ctx + 0x18 + i * 4);
	fx_write32(ctx + 0x18, kWiHash[idx]); fx_write32(ctx + 0x1c, a);
	fx_write32(ctx + 0x20, 0); fx_write32(ctx + 0x24, b); fx_write32(ctx + 0x28, 0);
	return 1;
}

void wim_proxy_restore(uintptr_t ctx, const uint32_t saved[5])
{
	for (int i = 0; i < 5; i++) fx_write32(ctx + 0x18 + i * 4, saved[i]);
}

const char *wim_missing(int row)
{
	switch (row) {
	case 2: return "put-back FUN_0016e52f (.text 0x6e52f, native chain 0x6be23e0/0x6be3b90/0x6be8eb0/0x6be1f00/0x6be3da0 and 0x30/0x28-byte descriptors at 0x158db8..) not transcribed";
	case 4: case 8: return "proxy dispatch FUN_00160e3a (.text 0x60e3a, game 0x1edc2b0 with 9 arguments, scratch 0x1397c0/0x139860/0x139900/0x1399a0) not transcribed; staging is wim_proxy_stage";
	default: return "";
	}
}
