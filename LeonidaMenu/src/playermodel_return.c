#include "playermodel_effects.h"
#include "globals.h"

/* v0.6 action 50/2: 0xabd47 -> 0x2c112 -> 0x30608 -> FUN_0016a328(arg 2).
 * It validates and uses the remembered ped at 0x6a3c0..0x6a403, passes both
 * handle slots to CHANGE_PLAYER_PED (0x6a614..0x6a63a), and clears the saved
 * handle on success (0x6a658..0x6a679). The open Model Changer's equivalent
 * saved/owned pair comes from runtime.c become(); no guessed respawn fallback. */
int playermodel_return(ModelState* m)
{
	if (!m || m->state || m->outfit_active || g_mdlReq) return 0;
	const uint64_t* saved = m->saved_ped_id;
	if (!(saved[0] | saved[1])) return 0;
	FxEntity current;
	if (!fx_player(&current) || current.slot[0] != m->previous_ped_id[0] ||
	    current.slot[1] != m->previous_ped_id[1] ||
	    (current.slot[0] == saved[0] && current.slot[1] == saved[1])) return 0;
	uint64_t out[4];
	const uint64_t vehicle_args[] = {current.slot[0], current.slot[1], 0};
	/* Same guard as teleport_model.inc model_tick, native_handlers.tsv:5942. */
	fx_native(0x6eeeb50, vehicle_args, 3, out);
	if (out[0] | out[1]) return 0;
	fx_native(0x6f5b4f0, saved, 2, out); /* IS_ENTITY_A_PED, native_handlers.tsv:5453. */
	if (!(out[0] & 1)) return 0;
	const uint64_t change[] = {0, saved[0], saved[1], 0, 0, 0};
	fx_native(0x707c7a0, change, 6, out); /* v0.6 0x6a635, native_handlers.tsv:287. */
	if (!(out[0] & 1)) return 0;
	m->saved_ped_id[0] = m->saved_ped_id[1] = 0;
	return 1;
}
