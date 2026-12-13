/* Weapon > Inventory, game side. See weapon_inventory2.h.
 *
 * EVIDENCE (leonida06-menu.elf; runtime handler = dispatcher imm + 0x400000, wrappers
 * menu 0x5b9cf/0x5c160: edi imm, rsi args, edx slots, rcx out). Per row:
 *  1 queued grant   .text 0x18977 (action 3) only sets word 0x1582fc; consumer
 *                   FUN_0013831f give-all loop 0x258b08..0x258b24: 8 table entries/pass,
 *                   interval 0x3c ticks (4 while idx<0x6f), skip idx 0x68..0x6e, give =
 *                   0x6d7ebc0 (8 slots) after FUN_0016e234/0016e25d; callback = word reset.
 *  2 move           .text 0x189ed (action 5): 0x158300=1, 0x158304=esi(0x1582b0). Not
 *                   entity handles/transforms: a weapon-table index (valid 0x40..0x67)
 *                   put back to storage via FUN_0016e52f(item,ped,0,-1) (0x13831f 0x258300).
 *  3 owned-set      .text 0x18f01 (action 4): second press within 0x5a ticks sets
 *                   0x158308 (remove-all), else stamps 0x1193f4. Consumer removes with
 *                   0x834a90(ped+400,ammo) (ammo cleanup 0x390fc, stride 0x1c, field +0xc).
 *  4 restore        .text 0x18f58 (action 7): 0x15830c=1; source = bitset of row 7 below.
 *  5 carry slots    .text 0x38512/0x38534: flag 0x1585ac / ptr 0x1585b0; ped-info +0x3c4,
 *                   +0x3c8 forced to 0x40, old pair kept at 0x1585b8, restored when both
 *                   still 0x40 (0x3858a..0x385aa).
 *  6 scan stride    .text 0x18eb9 / 0x18ee4: 0x7181b10 3 slots {ped0,ped1,1}; 0x717ebc0
 *                   8 slots {ped0,ped1,hash,1,0,0,1,0} (ymm rodata 0xd3cc0). Pool scan:
 *                   pointers stride 8, owner id +0x58, weapon table stride 0x1c, flag
 *                   byte +0x19 & 0x13 skips.
 *  7 owned bitset   FUN_0013e60e cat 3 sub 6: 0x6f table entries tested by FUN_00160ce9
 *                   into 0x10 bytes at 0x2825d0, identity FUN_0015cdff = *(*(FUN_0015bae8
 *                   +0x20)+0x60) in 0x2825e8; empty save rolls back; sub 7 needs same id.
 *  8 missing weapon FUN_00160d4f via FUN_00160d3b (called from FUN_00195f54 restore loop,
 *                   gate 12 ticks / 6 at 60 fps): INERT, see wi_blocker.
 *  HUD (row Weapon Menu, .text 0x20c4d) is the WiHud transaction below. */
#include "weapon_inventory2.h"

#define H_EQUIP_SCAN 0x7181b10u /* v0.6 0x18eab, 3 slots; tsv _0x9827464987FCF387 */
#define H_GIVE 0x717ebc0u /* v0.6 0x18ed6, 8 slots; tsv _0xAB6883F352096D4D */
#define H_QUEUE_PROBE 0x717eb00u /* v0.6 0x1895d, 2 slots; tsv _0x543FAA0BF5D54848 */
#define H_CARRY_NOTE 0x717cbc0u /* v0.6 0x18fe9, 3 slots {ped0,ped1,0x1582e0}; tsv _0xB97496400434A90C */
#define K_CARRY_SLOT 0x40u      /* .text 0x385f0: both slots forced to 64 */
#define K_CARRY_OFF 0x3c4u
#define K_CONFIRM_TICKS 0x59u   /* .text 0x18f1b: ja after > 0x59 */
#define K_PROXY_ID 0x8171d92u   /* FUN_00160d4f context id */
#define K_PROXY_MAGIC 0xa72fa80u

int wi_hud_claim(WiHud *h, uint32_t *w, uint32_t id, uint32_t value)
{
	if (!w) return 0;
	h->widget = w; h->id = id; h->value = value;
	h->saved254 = w[0x254 / 4]; h->saved258 = w[0x258 / 4];
	w[0x254 / 4] = value; w[0x258 / 4] = value;
	return 1;
}

int wi_hud_restore(WiHud *h, uint32_t *cur)
{
	int ok = 0;
	if (h->widget && cur == h->widget && cur[0x254 / 4] == h->value) {
		cur[0x254 / 4] = h->saved254; cur[0x258 / 4] = h->saved258; ok = 1;
	}
	h->widget = 0; h->value = 0;
	return ok;
}

void wi_owned_set(WiOwned *o, unsigned i) { if (i < WI_N_WEAPONS) o->bits[i >> 5] |= 1u << (i & 31); }
int wi_owned_test(const WiOwned *o, unsigned i) { return i < WI_N_WEAPONS && (o->bits[i >> 5] >> (i & 31) & 1u); }

unsigned wi_owned_count(const WiOwned *o)
{
	unsigned n = 0, i;
	for (i = 0; i < WI_N_WEAPONS; i++) n += wi_owned_test(o, i);
	return n;
}

unsigned wi_owned_save(WiOwned *o, const uint8_t has[WI_N_WEAPONS], uint64_t identity)
{
	WiOwned t = {{0, 0, 0, 0}, identity};
	unsigned i;
	for (i = 0; i < WI_N_WEAPONS; i++) if (has[i]) wi_owned_set(&t, i);
	if (!wi_owned_count(&t)) return 0;
	*o = t;
	return wi_owned_count(o);
}

int wi_owned_can_restore(const WiOwned *o, uint64_t id)
{
	return (o->bits[0] | o->bits[1] | o->bits[2] | o->bits[3]) && o->identity == id;
}

int wi_carry_apply(WiCarry *c, uint32_t *info)
{
	uint32_t *p;
	if (!info) return 0;
	p = info + K_CARRY_OFF / 4;
	c->info = info; c->saved[0] = p[0]; c->saved[1] = p[1];
	p[0] = K_CARRY_SLOT; p[1] = K_CARRY_SLOT;
	return 1;
}

int wi_carry_restore(WiCarry *c, uint32_t *info)
{
	uint32_t *p = info ? info + K_CARRY_OFF / 4 : 0;
	int ok = p && info == c->info && p[0] == K_CARRY_SLOT && p[1] == K_CARRY_SLOT;
	if (ok) { p[0] = c->saved[0]; p[1] = c->saved[1]; }
	c->info = 0;
	return ok;
}

int wi_remove_all_confirm(uint32_t now, uint32_t *first, int *pending)
{
	if (now - *first <= K_CONFIRM_TICKS) { *pending = 1; *first = now - (K_CONFIRM_TICKS + 1); return 1; }
	*first = now;
	return 0;
}

int wi_removable(unsigned i)
{ /* 0x13831f remove-all skip ranges: 0x37..0x3a and 0x67..0x6e */
	return i < WI_N_WEAPONS && !(i >= 0x37 && i <= 0x3a) && !(i >= 0x67 && i <= 0x6e);
}

void wi_equip_scan_args(uint64_t o[3], const uint64_t ped[2]) { o[0] = ped[0]; o[1] = ped[1]; o[2] = 1; }

void wi_give_args(uint64_t o[8], const uint64_t ped[2], uint32_t hash)
{
	o[0] = ped[0]; o[1] = ped[1]; o[2] = hash; o[3] = 1; o[4] = 0; o[5] = 0; o[6] = 1; o[7] = 0;
}

const char *wi_blocker(int row)
{
	switch (row) {
	case 1: return "queued grant: consumer needs FUN_0016e234/0016e25d (grant+owned check) and FUN_00160ce9 undecoded as ported calls";
	case 2: return "move: needs FUN_0016e52f/0016e328 (put-back, category) ported; index lane is not an entity handle";
	case 3: return "owned-set: needs 0x834a90 indirect (ped+400) and FUN_0016e37a ported";
	case 4: return "restore: needs FUN_00160e3a (proxy dispatch) and FUN_00165f22 ped-info lookup";
	case 5: return "carry slots: needs FUN_00165f22 (ped-info pointer) at runtime";
	case 6: return "scan stride: tsv has no name for 0x7181b10; pool base (ped+0xf0) not mapped to fx";
	case 7: return "bitset: needs FUN_00160ce9 has-weapon and FUN_0015bae8 for identity";
	case 8: return "missing weapon: FUN_00160d4f needs script-context array (0xc71ee78/0xc71ee80, ids 0x8171d92, magic 0xa72fa80) and FUN_00160e3a";
	default: return 0;
	}
}
