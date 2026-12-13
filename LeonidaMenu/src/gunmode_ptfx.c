/* Particle-effect request of the v0.6 Weapon Menu. See gunmode_ptfx.h.
 *
 * EVIDENCE. leonida06-menu.elf, FUN_0019d04b, .text 0x9d04b..0x9d10e (decompile: functions/0x19d04b.c). The
 * natives go through FUN_0015d01a / FUN_0019cbe9 with the game image offset in edi; the handlers below are
 * offset + 0x400000, the convention of tools/game/native_handlers.tsv.
 *
 * FUN_0019d04b(edi = dict, esi = ptfx, rdx = &pos, xmm0 = rotA, xmm1 = rotB, xmm2 = scale):
 *   0x9d06e  0x6cd25f0 with {dict, 0} (2 slots passed, handler reads 1, result bit 0 through FUN_0015d01a)
 *           bit clear: 0x9d0e9 (frame & 0xf) == 0 -> 0x9d0fe 0x6cd2140 with {dict, 0}; then return
 *           bit set:   0x9d096 0x6b4f880 with {dict, 0}, then 0x9d0dd 0x6b4f730 with 11 slots
 *   0x9d07b..0x9d0da, the 11 slots: {ptfx, pos.x|pos.y, pos.z|0, rotA|0, rotB|0, scale|0, 0, 0, 0, 0, 0}
 *   (parity/v06/actions/shapes.json: the handler of 0x6f4f730 reads slots 0..8; the 11 v0.6 passes are kept.)
 *
 * Asset table of Impact FX, .data.rel.ro 0x1022d0, indexed by the row value at .text 0x97d1b..0x97d43
 * (edi = word 0, esi = word 1 of entry `choice`):
 *   1 Firework, 2 Flashbang, 3 RPG blast, 4 Sparks, 5 Electric, 6 Embers, 7 Blood burst, 8 Glass,
 *   9 Dust, 10 Sand, 11 Water. Entry 1 is the effect of the "Firework muzzle" row (.text 0x97d6c). */
#include "gunmode_ptfx.h"

#define H_PTFX_LOADED  0x70d25f0u /* hash 0x6EC70A299A448D0D; v0.6 0x9d06e; {dict, 0}, result bit 0 */
#define H_PTFX_USE     0x6f4f880u /* hash 0x3DCB22ED5EF24F80; v0.6 0x9d096; {dict, 0} */
#define H_PTFX_START   0x6f4f730u /* hash 0xAEF262DAD70A4BA1; v0.6 0x9d0dd; 11 slots, no result */
#define H_PTFX_REQUEST 0x70d2140u /* hash 0x43F2B1700D4DCAC4; v0.6 0x9d0fe; {dict, 0} */

#define K_REQUEST_PERIOD 16u /* 0x9d0e9: a missing dictionary is requested on (frame & 0xf) == 0 only */
#define K_IMPACT_SCALE 1.0f   /* .rodata 0xd3650: the scale of the Impact FX call (.text 0x97d22) */

const GunmodePtfxAsset kGunmodeImpactFx[GUNMODE_IMPACT_COUNT] = {
	{0x00000000u, 0x00000000u}, /* 0 Off: never read, .text 0x97d02 rejects values <= 0 */
	{0x4f527c3cu, 0x52c2791fu}, /* 1 Firework */
	{0x4f527c3cu, 0x11326bbcu}, /* 2 Flashbang */
	{0x4f527c3cu, 0xd5929c8du}, /* 3 RPG blast */
	{0x48f634adu, 0xa0dba305u}, /* 4 Sparks */
	{0x48f634adu, 0xce43d22eu}, /* 5 Electric */
	{0xb6383a18u, 0xacc42462u}, /* 6 Embers */
	{0xc27bfea1u, 0x638405bfu}, /* 7 Blood burst */
	{0xc0fe6b9au, 0x2a14da01u}, /* 8 Glass */
	{0xc27bfea1u, 0x186898dcu}, /* 9 Dust */
	{0xc27bfea1u, 0x4b3fe1c7u}, /* 10 Sand */
	{0xc0fe6b9au, 0x03d2c5f7u}, /* 11 Water */
};

#ifdef GUNMODE_PTFX_TEST
static int s_started;
void gunmode_ptfx_reset(void) { s_started = 0; }
int gunmode_ptfx_started(void) { return s_started; }
#define COUNT_START() (s_started = s_started + 1)
#else
#define COUNT_START() ((void)0)
#endif

int gunmode_ptfx_fire(uint32_t dict, uint32_t ptfx, FxVec3 pos, float rotA, float rotB, float scale,
                      uint32_t frame)
{
	const uint64_t asset[2] = {dict, 0};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_PTFX_LOADED, asset, 2, out);
	if (!(out[0] & 1u)) {
		if (frame % K_REQUEST_PERIOD == 0) fx_native(H_PTFX_REQUEST, asset, 2, 0);
		return 0;
	}
	fx_native(H_PTFX_USE, asset, 2, 0);
	const uint64_t args[11] = {ptfx,
		                          fx_xy(pos.x, pos.y),
		                          fx_float(pos.z),
		                          fx_float(rotA),
		                          fx_float(rotB),
		                          fx_float(scale),
		                          0,
		                          0,
		                          0,
		                          0,
		                          0};
	fx_native(H_PTFX_START, args, 11, 0);
	COUNT_START(); /* test counter only; nothing in the menu build */
	return 1;
}

int gunmode_ptfx_impact(int32_t choice, FxVec3 pos, uint32_t frame)
{
	if (choice <= 0 || (uint32_t)choice >= GUNMODE_IMPACT_COUNT) return 0; /* .text 0x97d02..0x97d12 */
	return gunmode_ptfx_fire(kGunmodeImpactFx[choice].dict, kGunmodeImpactFx[choice].ptfx, pos, 0.0f, 0.0f,
	                         K_IMPACT_SCALE, frame);
}
