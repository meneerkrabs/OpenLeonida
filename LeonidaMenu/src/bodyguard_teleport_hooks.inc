/* Insert after teleport_model.inc. Its script-thread mailbox variables are declared before that include.
 * Once accepted, a guard request cannot be replaced by a Model Changer selection. */

int ol_model_spawn_request(int model_index)
{
	if (model_index < 0 || model_index >= (int)(sizeof kModels / sizeof kModels[0])) return -1;
	if (g_mdl.state || g_mdlReq || s_bgSpawnPending) return 0;
	s_bgModel = model_index;
	s_bgSpawnPending = 1;
	return 1;
}

int ol_model_spawn_take(FxEntity* out)
{
	if (!s_bgSpawnPending) return -1;
	if (s_bgModel >= 0 || g_mdl.state) return 0;
	s_bgSpawnPending = 0;
	if (!g_mdlRes.entity || !(g_mdlRes.entity_id[0] | g_mdlRes.entity_id[1])) return -1;
	out->slot[0] = g_mdlRes.entity_id[0];
	out->slot[1] = g_mdlRes.entity_id[1];
	return 1;
}

/* v0.6 FUN_0012c0fe 0x2fd22 and FUN_0016a6a8 0x6a72d: current-script gate. */
int ol_bodyguard_group_ready(void)
{
	return ((uintptr_t (*)(void))(uintptr_t)UINT64_C(0x02cd14d0))() != 0;
}

/* v0.6 FUN_00161d96 (0x61d96): task table and headroom gate. */
int ol_bodyguard_task_room(void)
{
	uintptr_t pool = *(uintptr_t*)(uintptr_t)UINT64_C(0x0dc27100);
	if (!pool || (pool & 7) || pool < 0x10000 || pool >> 47) return 0;
	return (uint64_t)*(uint32_t*)(pool + 0x10) + 400u < *(uint32_t*)(pool + 0xc);
}

/* Insert after teleport_model.inc, which owns model_entity_pointer.
 * v0.6 FUN_0016a2e7 + FUN_0015e85c (0x5e85c): resolve, type-check and remove a ped object. */
int ol_bodyguard_ped_remove(FxEntity ped)
{
	Entity entity = {{ped.slot[0], ped.slot[1]}};
	uintptr_t object = model_entity_pointer(&entity);
	if (!object || *(uint8_t*)(object + 0x30) != 3) return 0;
	if (object == *(uintptr_t*)(uintptr_t)GAME_LOCAL_PED_POINTER) return 0;
	if (!((uintptr_t (*)(uint32_t))(uintptr_t)UINT64_C(0x004226d0))(*(uint32_t*)(object + 0x9c))) return 0;
	((void (*)(uintptr_t))(uintptr_t)UINT64_C(0x020748c0))(object);
	return 1;
}
