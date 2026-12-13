#include "spooner_remove2.h"

int sr2_blip_swept(const Sr2Blip *b, uint32_t index, const float origin[2],
		   const uint32_t *protect, unsigned n)
{
	int near = 1;
	if (origin) {
		float dy = b->y - origin[1], dx = b->x - origin[0];
		near = dx * dx + dy * dy < SR2_SWEEP_RADIUS_SQ;
	}
	if (b->dead || !b->active || index != (b->gen >> 8))
		return 0;
	if (b->type != SR2_BLIP_ALWAYS_TYPE &&
	    !(origin && near && b->type == SR2_BLIP_NEAR_TYPE))
		return 0;
	for (unsigned i = 0; i < n && i < SR2_PROTECT_ENTRIES; i++)
		if (protect[i] == b->gen)
			return 0;
	return 1;
}

void sr2_retire_typed(const Sr2Ops *o, Sr2Handle *h, unsigned type)
{
	if ((unsigned)o->entity_type(o->ctx, *h) == type && !o->is_local_ped(o->ctx, *h))
		o->del(o->ctx, *h);
	h->lo = h->hi = 0;
}

int sr2_retire_vehicle(const Sr2Ops *o, Sr2Handle *h)
{
	if (o->entity_type(o->ctx, *h) == (int)SR2_TYPE_VEHICLE) {
		if (o->player_in(o->ctx, *h))
			return 0;
		o->del(o->ctx, *h);
	}
	h->lo = h->hi = 0;
	return 1;
}

uint32_t sr2_retire_animals(const Sr2Ops *o, Sr2Handle slots[SR2_ANIMAL_SLOTS], uint32_t mask)
{
	for (unsigned i = 0; i < SR2_ANIMAL_SLOTS; i++)
		if ((mask >> i) & 1u)
			sr2_retire_typed(o, &slots[i], SR2_TYPE_PED);
	return mask;
}

void sr2_delete_everything(const Sr2Ops *o, Sr2Handle animals[SR2_ANIMAL_SLOTS], Sr2Handle veh[SR2_VEHICLE_SLOTS])
{
	sr2_retire_animals(o, animals, SR2_EVERYTHING_ANIMAL_MASK);
	for (unsigned i = 0; i < SR2_VEHICLE_SLOTS; i++)
		sr2_retire_vehicle(o, &veh[i]);
}

static const Sr2Row rows[3] = {
	{"Delete spawned animals",
	 "BLOCKED: no animal producer fills the 32 animal slots (ELF 0x120d30) and no handle->entity resolver (0x5bae8) exists in the port"},
	{"Remove leftover map icons (50 m)",
	 "BLOCKED: blip pool accessor 0xeb69488 and retire 0x66130 (0xdc3c898 listener walk, vtable+0xb0) not ported; protect table 0x14a0f0 has no owner"},
	{"Delete everything spawned",
	 "BLOCKED: ped/vehicle tables (0x120d30, 0x146cc0) have no producer; delete 0x2cca6b0 / 0x5e85c not ported"},
};

const Sr2Row *sr2_row(int i) { return (i >= 0 && i < 3) ? &rows[i] : (const Sr2Row *)0; }
