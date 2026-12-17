/* PS5 side of the Vehicle subpage game seam (vehsub_game.h). Only two game functions are called, both already
 * called by the open menu in hook_vehicle.inc: GAME_ENTITY_FROM_HANDLE (veh_resolve) and
 * GAME_VEHICLE_DATA_LOOKUP (veh_item_tick). The field offsets are the ones v0.6 reads at the cited sites. */
#include "vehsub_game.h"
#include "offsets.h"
#include "tp_safety.h"
#include "tables.h" /* kVeh */

/* hook_vehicle.inc veh_resolve: ((intptr_t (*)(Entity*))(uintptr_t)GAME_ENTITY_FROM_HANDLE)(e); v0.6 FUN_0015bae8. */
uintptr_t vehsub_game_vehicle_object(FxEntity veh)
{
	if (!fx_valid(veh)) return 0;
	return ((uintptr_t (*)(FxEntity*))(uintptr_t)GAME_ENTITY_FROM_HANDLE)(&veh);
}

/* hook_vehicle.inc veh_item_tick: entity ? ((intptr_t (*)(uint32_t))(uintptr_t)GAME_VEHICLE_DATA_LOOKUP)(*(uint32_t*)(entity + 0x9c)) : 0;
 * v0.6 .text 0x1551e: mov edi, dword ptr [rax + 0x9c]; mov eax, 0xa9cb50; call rax. */
uintptr_t vehsub_game_vehicle_data(uintptr_t object)
{
	return object ? ((uintptr_t (*)(uint32_t))(uintptr_t)GAME_VEHICLE_DATA_LOOKUP)(*(uint32_t*)(object + 0x9c)) : 0;
}

/* FUN_0016403a(data, category): for i in 0..*(uint32_t*)(data + 0x304) (capped at 0x400): item = *(void**)(*(data + 0x308) + 8 * i);
 * cat = item ? *(void**)(item + 0x10) : 0; if ((cat ? *(uint32_t*)(cat + 0xc) : 0) == category) return item. The token
 * is the dword at item + 0x1c (.text 0x15590 after the call at 0x1557d). Same walk as hook_vehicle.inc veh_item_tick
 * (g_vcCat >= 0 branch) and scan.c vc_rows. */
int32_t vehsub_game_category_token(uintptr_t data, uint32_t category)
{
	if (!data) return 0;
	uint32_t n = *(uint32_t*)(data + 0x304);
	uint8_t** items = *(uint8_t***)(data + 0x308);
	if (!items || !n || n >= 0x400) return 0;
	for (uint32_t i = 0; i < n; ++i) {
		uint8_t* item = items[i];
		if (!item) continue;
		uint8_t* cat = *(uint8_t**)(item + 0x10);
		if ((cat ? *(uint32_t*)(cat + 0xc) : 0) == category) return *(int32_t*)(item + 0x1c);
	}
	return 0;
}

/* v0.6 .text 0x4545f: info = *(void**)(object + 0x20) (0x4523e), model = *(uint64_t*)(info + 0x60); the same field
 * hook_vehicle.inc veh_spawn_tick compares (`*(uint64_t*)(info + 0x60) != state.model`). */
uint64_t vehsub_game_vehicle_model(uintptr_t object)
{
	if (!tp_pointer(object, 0x28)) return 0;
	uintptr_t info = *(uintptr_t*)(object + 0x20);
	return tp_pointer(info, 0x68) ? *(uint64_t*)(info + 0x60) : 0;
}

/* FUN_0015ee07: finds the model's row in the vehicle table (v0.6 .rodata 0xf1e30 = kVeh, 16-byte rows) and
 * decodes the flag byte at +0xd (kVeh[].u_0c >> 8): bit 4 -> 3 (aircraft), bit 8 -> 4 (boat). */
int vehsub_game_vehicle_is_aircraft(uintptr_t object)
{
	uint64_t model = vehsub_game_vehicle_model(object);
	if (!model) return 0;
	for (unsigned i = 0; i < sizeof kVeh / sizeof kVeh[0]; ++i) {
		if (((uint64_t)kVeh[i].u_00 | ((uint64_t)kVeh[i].u_04 << 32)) != model) continue;
		return (kVeh[i].u_0c >> 8) & 4;
	}
	return 0;
}

/* v0.6 .text 0x42152: mov al, byte ptr [r12 + 0xfa] with r12 the vehicle object. */
int vehsub_game_vehicle_class(uintptr_t object)
{
	return tp_pointer(object, 0xfb) ? *(uint8_t*)(object + 0xfa) : -1;
}
