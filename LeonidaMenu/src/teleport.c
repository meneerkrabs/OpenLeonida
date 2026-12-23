#include "community_favorites_menu.h"
#include "community_presets_menu.h"
#include "bodyguard_effects.h"
#include "bodyguard_extra.h"
#include "bodyguard_more.h"
#include "playermodel_effects.h"
#include "self_effects.h"
#include "self_noclip.h"
#include "self_possess.h"
#include "weapon_give.h"
#include "walk_task.h"
#include "ship_link.h"
#include "ship_deck.h"
#include "esp_menu.h"
#include "teleport_rest_menu.h"
#include "vehsub_game.h"
#include "world_rest_menu.h"
#include "debug_menu.h"
#include "osk.h"
#include "xml_slots_menu.h"
#include "spooner_effects.h"
#include "spooner_spawn.h"
#include "spooner_browser.h"
#include "objectbrowser.h"
#include "spooner_trailer.h"
#include "map_loader.h"
#include "weapon_effects.h"
#include "weapon_gameplay.h"
#include "weapon_ballistics.h"
#include "camera_menu.h"
#include "fun_menu.h"
#include "consumables_effects.h"
#include "anim_effects.h"
#include "nearveh.h"
#include "pad.h"
#include "savedloc.h"
#include "maploc.h"
#include "globals.h"
#include "natives.h"
#include "runtime.h"
#include "tables.h"
#include "teleport.h"
#include "tp_move.h"
#include "menu_lifecycle.h"
#include "settings.h"
#include "settings_hotkeys_menu.h"
#include "wanted_menu.h"
#include "stats_menu.h"
#include "world_effects.h"
#include "viceonline_menu.h"
#include "ipl_menu.h"
#include "particles_menu.h"
#include "gamemods_menu.h"
#include "offsets.h"

typedef struct OutfitHandle {
	uint64_t id;
	uint32_t generation;
} OutfitHandle;

static uint64_t outfit_tick_z[2];

static uintptr_t outfit_appearance(const uint64_t* ped)
{
	uintptr_t object = ((uintptr_t (*)(const uint64_t*))(uintptr_t)GAME_ENTITY_FROM_HANDLE)(ped);
	if (!tp_pointer(object, 0x28)) return 0;
	uintptr_t info = *(uintptr_t*)(object + 0x20);
	return tp_pointer(info, 0x68) ? *(uintptr_t*)(info + 0x60) : 0;
}

/* inlined into teleport_tick @ 0x6260-0x6639, 0x6c3f-0x6d3f */
static void outfit_tick(void)
{
	OutfitHandle* handle = (OutfitHandle*)(void*)g_mdl.outfit_request;
	int32_t* active = &g_mdl.outfit_active;
	int32_t* ticks = &g_mdl.outfit_timeout;
	if (!*active) {
		uint32_t request = (uint32_t)g_ofReq;
		if (!request) return;
		g_ofReq = 0;
		NativeResult ped = nat_result(NATIVE_PLAYER_PED_ID, NULL, 0);
		if (!tp_entity(ped.slot)) {
			sound(6);
			return;
		}
		(void)nat3(NATIVE_GET_ENTITY_COORDS, ped.slot[0], ped.slot[1], 1);
		if (!outfit_appearance(ped.slot)) {
			sound(6);
			return;
		}
		uintptr_t appearance = outfit_appearance(ped.slot);
		if (!tp_pointer(appearance, 1)) { sound(6); return; }
		*handle = ((OutfitHandle (*)(uintptr_t, uint32_t))(uintptr_t)GAME_APPEARANCE_CREATE)(appearance, request);
		if (!(uint32_t)handle->id) {
			sound(6);
			return;
		}
		((void (*)(OutfitHandle*, int, uint64_t*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
		           uint64_t, uint64_t, uint64_t, uint64_t))(uintptr_t)GAME_APPEARANCE_START)(
		    handle, 0, outfit_tick_z, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
		*active = 1;
		*ticks = 0;
		return;
	}

	uint64_t request_args[] = {handle->id, handle->generation};
	unsigned result = 6;
	if (!(nat_call(NATIVE_0xFCB8DFE9665755DB, request_args, 2) & 1)) {
		if (++*ticks < 301) return;
	} else {
		NativeResult ped = nat_result(NATIVE_PLAYER_PED_ID, NULL, 0);
		if (tp_entity(ped.slot)) {
			(void)nat3(NATIVE_GET_ENTITY_COORDS, ped.slot[0], ped.slot[1], 1);
			uint64_t args[] = {ped.slot[0], ped.slot[1], handle->id, handle->generation, 0};
			result = (nat_call(NATIVE_0x33E80177B03DA5B6, args, 5) & 1) ? 3 : 6;
		}
	}
	((void (*)(OutfitHandle*))(uintptr_t)GAME_APPEARANCE_RELEASE)(handle);
	*active = 0;
	sound(result);
}

/* inlined into teleport_tick @ 0xa194-0xa339 */
static void label_refresh(void)
{
	for (int i = 0; i < 64; ++i) {
		LabelEntry* entry = &g_lbl[i];
		uint32_t hash = entry->hash;
		if (!hash || entry->ready) continue;

		uint64_t context = UINT64_C(0xffffffff00000000);
		const unsigned char* src =
		    ((const unsigned char* (*)(uint64_t*, uint32_t))(uintptr_t)GAME_LABEL_LOOKUP)(&context, hash);
		int n = 0;
		if (src) {
			while (*src) {
				const char* escape = 0;
				int length = 0;
				if (*src == '&') {
					escape = "&amp;";
					length = 5;
				} else if (*src == '<') {
					escape = "&lt;";
					length = 4;
				} else if (*src == '>') {
					escape = "&gt;";
					length = 4;
				}
				if (escape) {
					if (n + length > 47) break;
					for (int j = 0; j < length; ++j) entry->text[n++] = escape[j];
				} else {
					if (n > 46) break;
					entry->text[n++] = (char)*src;
				}
				++src;
			}
			if (*src && n) {
				int last = n - 1;
				while (last >= 0 && (int8_t)entry->text[last] <= -65) --last;
				if (last >= 0 && (int8_t)entry->text[last] < 0) n = last;
			}
		}
		entry->text[n] = 0;
		if (entry->hash == hash) {
			entry->ready = 1;
			g_lblNew = 1;
		}
	}
}

typedef struct TeleportPool {
	uintptr_t entries;
	uint32_t stride, count;
	uintptr_t reserved[2], flags;
} TeleportPool;

static void tp_menu_floor(float x, float y, float z)
{
	if (!tp_start_floor(x, y, z)) tp_sound(6);
}

/* inlined into teleport_tick @ 0xade8-0xb44d */
static void warp_tick(void)
{
	if (!g_warp.active) {
		if (g_noShuffle) {
			NativeResult ped = nat_result(NATIVE_PLAYER_PED_ID, NULL, 0);
			if (!tp_entity(ped.slot)) return;
			uint64_t args[] = {ped.slot[0], ped.slot[1], 0};
			NativeResult vehicle = nat_result(NATIVE_GET_VEHICLE_PED_IS_IN, args, 3);
			int occupied = (vehicle.slot[0] | vehicle.slot[1]) != 0;
			if (occupied && !tp_entity(vehicle.slot)) return;
			(void)nat4(NATIVE_SET_PED_CONFIG_FLAG, ped.slot[0], ped.slot[1], 0x33, occupied);
			g_noShuffle = occupied;
		}
		return;
	}
	NativeResult ped = nat_result(NATIVE_PLAYER_PED_ID, NULL, 0);
	uintptr_t vehicle = g_warp.vehicle;
	int seat = g_warp.seat;
	if (!tp_entity(ped.slot) || !tp_entity(g_warp.vehicle_id) || !tp_pointer(vehicle, 0xa0) ||
	    seat < -1 || seat > 14) goto invalid_warp;
	uint32_t vehicle_id = *(uint32_t*)(vehicle + 0x9c);
	uintptr_t (*occupants)(uint32_t) = (void*)(uintptr_t)GAME_VEHICLE_SEATS;
	if (g_warp.attempts) {
		uintptr_t seats = occupants(vehicle_id);
		if (seats && !tp_pointer(seats, 0xc4)) goto invalid_warp;
		if (!seats || ((*(uint32_t*)(seats + 0x88 + (intptr_t)seat * 4) & 0x1ffff) == 0x1ffff)) {
			uint64_t args[] = {ped.slot[0], ped.slot[1], g_warp.vehicle_id[0], g_warp.vehicle_id[1],
			                   (uint64_t)(int64_t)seat};
			(void)nat_call(NATIVE_0x61E3F9C208A4F29D, args, 5);
			g_warp.attempts = 0;
		}
	}
	uintptr_t local_ped = *(uintptr_t*)(uintptr_t)GAME_LOCAL_PED_POINTER;
	uintptr_t seats = occupants(vehicle_id);
	if ((local_ped && !tp_pointer(local_ped, 0xa0)) || (seats && !tp_pointer(seats, 0xc4))) goto invalid_warp;
	uint32_t occupant = seats ? *(uint32_t*)(seats + 0x88 + (intptr_t)seat * 4) & 0x1ffff : 0x1ffff;
	if (!g_warp.attempts && g_warp.active == 15 && local_ped && occupant != 0x1ffff &&
	    occupant != (*(uint32_t*)(local_ped + 0x9c) & 0x1ffff)) {
		TeleportPool* pool = *(TeleportPool**)(uintptr_t)GAME_PED_POOL;
		if (tp_pointer((uintptr_t)pool, sizeof *pool) && occupant < pool->count &&
		    tp_pool(pool->entries, pool->stride, pool->count, pool->flags) &&
		    (*(uint32_t*)(pool->flags + (uintptr_t)occupant * 4) & 0x1ffff) == 0x1ffff) {
			_Alignas(16) uint64_t entity[4] = {0};
			((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)(
			    pool->entries + (uintptr_t)pool->stride * occupant, entity, 2);
			const float* forward = (const float*)(vehicle + 0x50);
			const float* position = (const float*)(vehicle + 0x70);
			const int16_t* cell = (const int16_t*)(vehicle + 0x7c);
			float xy_values[2] = {position[0] + cell[0] * 32.0f - forward[1] * 3.0f,
			                      position[1] + cell[1] * 32.0f + forward[0] * 3.0f};
			if (!tp_entity(entity) || !tp_position(xy_values[0], xy_values[1], position[2] + 1.0f)) goto invalid_warp;
			uint64_t xy;
			__builtin_memcpy(&xy, xy_values, sizeof(xy));
			uint64_t args[] = {entity[0], entity[1], xy, nat_float(position[2] + 1.0f), nat_float(1e9f), 0, 0, 0};
			(void)nat_call(NATIVE_0xA3DF0FC3F6E71CA9, args, 8);
		}
		g_warp.attempts = 1;
	} else if (!g_warp.attempts && local_ped) {
		seats = occupants(vehicle_id);
		if (seats && !tp_pointer(seats, 0xc4)) goto invalid_warp;
		occupant = seats ? *(uint32_t*)(seats + 0x88 + (intptr_t)seat * 4) & 0x1ffff : 0x1ffff;
		if (occupant == (*(uint32_t*)(local_ped + 0x9c) & 0x1ffff)) {
			g_warp.active = 0;
			return;
		}
	}
	if (++g_warp.active > 30) {
		g_warp.active = 0;
		g_warp.attempts = 0;
		tp_menu_floor(g_warp.x, g_warp.y, g_warp.z + 1.0f);
	}
	return;
invalid_warp:
	g_warp.active = g_warp.attempts = 0;
	tp_sound(6);
}

/* inlined into teleport_tick @ 0xb44e-0xc392 */
static void teleport_request(void)
{
#ifdef OL_SELF_TELEPORT
	/* Zelftest zonder RPC: de loader zet coördinaten op CTRL+0x134 en een vlag op CTRL+0x130.
	 * Zo is de teleport te beproeven ook als het bestandskanaal wegvalt. */
	if (tp_pointer((uintptr_t)g_args, sizeof *g_args)) {
		volatile uint32_t *trig = (volatile uint32_t *)((char *)g_args + 0x130);
		if (*trig) {
			const volatile float *c = (const volatile float *)((char *)g_args + 0x134);
			float x = c[0], y = c[1], z = c[2];
			*trig = 0;
			if (!tp_floor_target(x, y, z)) { tp_sound(6); return; }
			g_tpSaved[0] = x;
			g_tpSaved[1] = y;
			g_tpSaved[2] = z;
			g_tpHasSaved = true;
			g_tpReq = 7;
		}
	}
#endif
	int request = g_tpReq;
	if (!request) return;
	g_tpReq = 0;
	if (request == 7 && g_tpHasSaved && !tp_floor_target(g_tpSaved[0], g_tpSaved[1], g_tpSaved[2])) {
		tp_sound(6);
		return;
	}
	/* Markers voor de loader (CTRL+0x120): 10 = aangevraagd, 11 = ped gelezen, 12 = coords
	 * gelezen, 13 = tp_start_floor ingegaan. Zo wijst de laatste regel de crash aan. */
	if (tp_pointer((uintptr_t)g_args, sizeof *g_args)) *(volatile uint32_t*)((char*)g_args + 0x120) = 10;
	NativeResult ped = nat_result(NATIVE_PLAYER_PED_ID, NULL, 0);
	if (tp_pointer((uintptr_t)g_args, sizeof *g_args)) *(volatile uint32_t*)((char*)g_args + 0x120) = 11;
	if (!tp_entity(ped.slot)) {
		tp_sound(6);
		return;
	}
	uint64_t coord_args[] = {ped.slot[0], ped.slot[1], 1};
	NativeVector3 pos = nat_vec3(NATIVE_GET_ENTITY_COORDS, coord_args, 3);
	if (tp_pointer((uintptr_t)g_args, sizeof *g_args)) *(volatile uint32_t*)((char*)g_args + 0x120) = 12;
	switch (request) {
	case 6:
		if (!tp_floor_target(pos.x, pos.y, pos.z)) break;
		g_tpSaved[0] = pos.x;
		g_tpSaved[1] = pos.y;
		g_tpSaved[2] = pos.z;
		g_tpHasSaved = true;
		tp_sound(3);
		return;
	case 7:
		if (g_tpHasSaved) {
			tp_menu_floor(g_tpSaved[0], g_tpSaved[1], g_tpSaved[2]);
			return;
		}
		break;
	case 8: {
		uintptr_t player = *(uintptr_t*)(uintptr_t)GAME_LOCAL_PED_POINTER;
		if (!tp_pointer(player, 0x58) || !tp_floor_target(pos.x, pos.y, pos.z)) break;
		const float* forward = (const float*)(player + 0x50);
		float length;
		float square = forward[0] * forward[0] + forward[1] * forward[1];
		__asm__("sqrtss %1, %0" : "=x"(length) : "x"(square));
		if (length < 0.01f) break;
		float dx = forward[0] / length, dy = forward[1] / length;
		float start_xy[2] = {pos.x, pos.y};
		float end_xy[2];
		/* Leonida v0.6 "Forward distance (m)" slider; 25 m when untouched */
		if (!tp_forward_target(start_xy, forward, (float)tp_clamp_distance(g_tpFwdDist), end_xy)) break;
		if (!tp_floor_target(end_xy[0], end_xy[1], pos.z)) break;
		uint64_t start, end;
		__builtin_memcpy(&start, start_xy, sizeof(start));
		__builtin_memcpy(&end, end_xy, sizeof(end));
		uint64_t cast_args[] = {start, nat_float(pos.z + 0.5f), end, nat_float(pos.z + 0.5f), 19, 0, 0, 0};
		uint64_t ray = nat_call(NATIVE_0x5CE1AA79C886F927, cast_args, 8);
		if (!ray || tp_sentinel(ray)) break;
		_Alignas(16) int hit = 0;
		_Alignas(16) float hit_pos[8] = {0}, normal[8] = {0}, entity[8] = {0};
		uint64_t result_args[] = {ray, (uintptr_t)&hit, (uintptr_t)hit_pos, (uintptr_t)normal, (uintptr_t)entity, 0};
		if ((uint32_t)nat_call(NATIVE_0xAEF704E212175383, result_args, 6) == 2 && hit) {
			if (!tp_position(hit_pos[0], hit_pos[1], hit_pos[2])) break;
			float ax = hit_pos[0] - pos.x, ay = hit_pos[1] - pos.y;
			float dist, squared = ax * ax + ay * ay;
			__asm__("sqrtss %1, %0" : "=x"(dist) : "x"(squared));
			dist -= 1.0f;
			if (dist < 1.0f) break;
			end_xy[0] = pos.x + dist * dx;
			end_xy[1] = pos.y + dist * dy;
		}
		tp_menu_floor(end_xy[0], end_xy[1], pos.z);
		return;
	}
	/* Leonida v0.6 "Movement & height": straight up by the picked altitude, or the fixed 4 km */
	case 100:
		tp_menu_floor(pos.x, pos.y, pos.z + (float)tp_up_height(g_tpUpAlt));
		return;
	case 101:
		tp_menu_floor(pos.x, pos.y, pos.z + (float)tp_space_height());
		return;
	/* Saved locations: "Save current location" asks for name and author, then writes the file */
	case 106:
		if (!tp_floor_target(pos.x, pos.y, pos.z)) break;
		if (!debug_search_busy() && !viceonline_osk_busy() && !bodyguard_extra_keyboard_busy() &&
		    !spooner_browser_keyboard_busy())
			savedloc_save_begin(pos.x, pos.y, pos.z);
		else tp_sound(3);
		return;
	/* Teleport > Map locations: the icon chosen with action 207 */
	case 104: {
		MaplocHit h;
		if (maploc_get(g_maplocIdx, &h)) {
			if (!tp_start_street(h.x, h.y)) tp_sound(6);
			return;
		}
		break;
	}
	/* Teleport > Saved locations: the row chosen with action 202 */
	case 102: {
		SavedLoc loc;
		if (savedloc_get(g_tpSavedIdx, &loc)) {
			tp_menu_floor(loc.x, loc.y, loc.z);
			return;
		}
		break;
	}
	/* Teleport > Nearby vehicles: the row chosen with action 204 */
	case 103: {
		const NearVeh* v = nearveh_row(g_nvIdx);
		if (!v || !tp_pointer(v->object, 0xa0) || *(uint8_t*)(v->object + 0x30) != 2) break;
		int seat = (int)free_seat(v->object, g_tpSeat == 1, 0);
		if (seat == -99) break;
		warp_seat(v->x, v->y, ped.slot, v->object, seat);
		return;
	}
	case 9: {
		uint64_t args[] = {ped.slot[0], ped.slot[1], 0};
		NativeResult current = nat_result(NATIVE_GET_VEHICLE_PED_IS_IN, args, 3);
		if ((current.slot[0] | current.slot[1]) && !tp_entity(current.slot)) break;
		uintptr_t current_object =
		    (current.slot[0] | current.slot[1])
		        ? ((uintptr_t (*)(const uint64_t*))(uintptr_t)GAME_ENTITY_FROM_HANDLE)(current.slot)
		        : 0;
		TeleportPool* pool = *(TeleportPool**)(uintptr_t)GAME_VEHICLE_POOL;
		uintptr_t (*occupants)(uint32_t) = (void*)(uintptr_t)GAME_VEHICLE_SEATS;
		uintptr_t best_vehicle = 0;
		int best_seat = -1;
		int32_t type = g_tpNearestType;
		float best_x = 0, best_y = 0, best_distance = 1e18f;
		if (tp_pointer((uintptr_t)pool, sizeof *pool) && tp_pool(pool->entries, pool->stride, pool->count, pool->flags)) {
			for (uint32_t i = 0; i < pool->count; ++i) {
				if ((*(uint32_t*)(pool->flags + (uintptr_t)i * 4) & 0x1ffff) != 0x1ffff) continue;
				uintptr_t object = pool->entries + (uintptr_t)pool->stride * i;
				if (object == current_object || *(uint8_t*)(object + 0x30) != 2) continue;
				const float* p = (const float*)(object + 0x70);
				const int16_t* cell = (const int16_t*)(object + 0x7c);
				float x = p[0] + cell[0] * 32.0f, y = p[1] + cell[1] * 32.0f;
				if (!tp_position(x, y, p[2])) continue;
				float dx = x - pos.x, dy = y - pos.y;
				float distance = dx * dx + dy * dy;
				/* Leonida v0.6 "Nearest: not closer than (m)": skip vehicles inside the ring */
				if (!tp_nearest_distance_ok(distance, g_tpNearestMin)) continue;
				if (distance >= best_distance) continue;
				/* v0.6 0x29224 -> FUN_0015c7e7 -> FUN_0015ee07, before seat selection.
				 * Existing vehsub model seam reads object+0x20 -> info+0x60 (v0.6 0x5ee07). */
				uint64_t model = type ? vehsub_game_vehicle_model(object) : 0;
				if (!teleport_rest_nearest_matches(type, model)) continue;
				uint32_t vehicle_id = *(uint32_t*)(object + 0x9c);
				uintptr_t layout = ((uintptr_t (*)(uint32_t))(uintptr_t)GAME_VEHICLE_LAYOUT)(vehicle_id);
				uint32_t seat_count = 0;
				if (tp_pointer(layout, 0x678)) {
					uintptr_t seats_data = *(uintptr_t*)(layout + 0x670);
					if (!seats_data) seats_data = *(uintptr_t*)(layout + 0x668);
					if (tp_pointer(seats_data, 0x83e)) seat_count = *(uint8_t*)(seats_data + 0x83d);
				}
				if (!seat_count) continue;
				if (g_tpSeat != 1) {
					best_distance = distance;
					best_vehicle = object;
					best_seat = -1;
					best_x = x;
					best_y = y;
					continue;
				}
				uintptr_t seats = occupants(vehicle_id);
				if (!tp_pointer(seats, 0x88) || (*(uint32_t*)(seats + 0x84) & 0x1ffff) == 0x1ffff || seat_count < 2) continue;
				uint32_t limit = seat_count - 2;
				if (limit >= 14) limit = 14;
				for (uint32_t s = 0; s <= limit; ++s) {
					seats = occupants(vehicle_id);
					if (seats && !tp_pointer(seats, 0xc4)) break;
					if (!seats || (*(uint32_t*)(seats + 0x88 + (intptr_t)s * 4) & 0x1ffff) == 0x1ffff) {
						best_distance = distance;
						best_vehicle = object;
						best_seat = (int)s;
						best_x = x;
						best_y = y;
						break;
					}
				}
			}
		}
		if (best_vehicle) {
			warp_seat(best_x, best_y, ped.slot, best_vehicle, best_seat);
			return;
		}
		break;
	}
	case 10:
	case 15: {
		float location[3] = {0};
		uintptr_t vehicle = 0;
		if (request == 10) {
			if (!hero_vehicle((uint64_t*)(void*)location, (uint64_t*)&vehicle)) break;
		} else {
			if (g_tpPlace < 0 || g_tpPlace >= 16) break;
			/* The original fetches the preview state twice (0xbb64, 0xbd17), so each
			   site carries its own copy of the magic check and 0x550 clear. */
			int32_t count = preview_get()->count;
			if (count > 16 || g_tpPlace >= count) break;
			uint8_t* record = (uint8_t*)preview_get() + 0x10 + (intptr_t)g_tpPlace * 0x28;
			__builtin_memcpy(location, record + 0x0c, sizeof(location));
			if (pv_alive((intptr_t)record))
				__builtin_memcpy(&vehicle, record + 0x20, sizeof(vehicle));
			else
				vehicle = (uintptr_t)vehicle_at(location);
		}
		if (!tp_position(location[0], location[1], location[2]) || (vehicle && !tp_pointer(vehicle, 0xa0))) break;
		if (!vehicle || *(uint8_t*)(vehicle + 0x30) != 2) {
			tp_menu_floor(location[0], location[1], location[2] + 1.0f);
			return;
		}
		int seat = (int)free_seat(vehicle, g_tpSeat == 1, 0);
		if (seat != -99) {
			warp_seat(location[0], location[1], ped.slot, vehicle, seat);
			return;
		}
		break;
	}
	case 11: {
		uintptr_t waypoint = *(uintptr_t*)(uintptr_t)GAME_WAYPOINT_BLIP;
		if (tp_pointer(waypoint, 0x14b) && !*(uint8_t*)(waypoint + 0x14a)) {
			const float* p = (const float*)(waypoint + 0xd0);
			if (!tp_start_street(p[0], p[1])) tp_sound(6);
			return;
		}
		break;
	}
	case 12: {
		float p[4];
		if (objective_pos((uint32_t*)(void*)p)) {
			if (!tp_start_street(p[0], p[1])) tp_sound(6);
			return;
		}
		break;
	}
	case 13:
		if (g_tpPlace >= 0 && g_tpPlace < 1563) {
			if (!tp_start_place(&kPlaces[g_tpPlace])) tp_sound(6);
			return;
		}
		break;
	case 14:
		if (g_tpPlace >= 0 && g_tpPlace < 566) {
			if (!tp_start_place(&kSecrets[g_tpPlace])) tp_sound(6);
			return;
		}
		break;
	default: return;
	}
	tp_sound(6);
}

#include "teleport_wd.inc"
#include "teleport_wv.inc"
#include "teleport_bs.inc"
static int s_bgModel = -1; /* script-thread spawn mailbox of the Bodyguard module */
static int s_bodyguardMoreBound; /* guard roster handed to bodyguard_more.c once */
static int s_bgSpawnPending;
#include "teleport_model.inc"
#include "bodyguard_teleport_hooks.inc"
#include "teleport_state.inc"
#include "spawn_moving.h"

// Teleport > Nearby vehicles: scanned while the page is open (every 32 frames) or after "Rescan"
static void nearveh_refresh(void)
{
	if (!g_nvRescan && !(g_page == 48 && !(g_frame & 31))) return;
	NativeResult ped = nat_result(NATIVE_PLAYER_PED_ID, NULL, 0);
	if (!tp_entity(ped.slot)) return;
	uint64_t coord_args[] = {ped.slot[0], ped.slot[1], 1};
	NativeVector3 pos = nat_vec3(NATIVE_GET_ENTITY_COORDS, coord_args, 3);
	uint64_t args[] = {ped.slot[0], ped.slot[1], 0};
	NativeResult current = nat_result(NATIVE_GET_VEHICLE_PED_IS_IN, args, 3);
	if ((current.slot[0] | current.slot[1]) && !tp_entity(current.slot)) return;
	uintptr_t current_object =
	    (current.slot[0] | current.slot[1]) ? ((uintptr_t (*)(const uint64_t*))(uintptr_t)GAME_ENTITY_FROM_HANDLE)(current.slot) : 0;
	NearVeh list[NEARVEH_MAX];
	int n = nearveh_scan(*(OlVehPool**)(uintptr_t)GAME_VEHICLE_POOL, (const void*)current_object, pos.x, pos.y, g_tpNearestMin, list, NEARVEH_MAX);
	nearveh_publish(list, n);
	g_nvRescan = false;
	if (g_page == 48) {
		int last = nearveh_count() - 1;
		go(g_page, g_sel < last ? g_sel : last);
		++g_rev;
	}
}

static int pm_return_model(void)
{
	return playermodel_return(&g_mdl);
}

// 0x6260
void teleport_tick(void)
{
#ifdef OL_MIN_TICK
	/* Bisect: alleen RPC en teleport. Zo is te meten of de volle keten (outfit, world data,
	 * model, bodyguard, nearveh, savedloc, settings) het spel kost of dat het iets anders is. */
	tp_update();
	teleport_request();
	ol_menu_tick_completed();
	return;
#endif
	outfit_tick();
	wd_tick();
	wv_scan();
	bs_scan();
	model_tick();
	bodyguard_extra_keyboard(!g_ui_active && !savedloc_osk_busy() && !debug_search_busy() &&
	                         !viceonline_osk_busy() && !g_pmFx.typing && !spooner_browser_keyboard_busy(),
	                         ol_osk_open, ol_osk_poll);
	bodyguard_extra_tick();
	bodyguard_effects_tick(); /* same script tick, before the Model Changer can overwrite the result */
#ifndef OL_NO_NEW_TICKS
	if (!s_bodyguardMoreBound) { /* v0.6 gives the guard slot roster to the weapon-grant row once */
		bodyguard_more_bind_guards(bodyguard_effects_guard_list);
		s_bodyguardMoreBound = 1;
	}
	bodyguard_more_tick(); /* convoy upkeep, pet/chauffeur jobs, typed prompts, guard grant */
#endif
	preview_refresh();
	label_refresh();
	tp_update();
	warp_tick();
	/* Leonida v0.6 "Auto teleport to waypoint": one teleport per newly set waypoint */
	if (g_tpAutoWp && tp_auto_waypoint(*(uintptr_t*)(uintptr_t)GAME_WAYPOINT_BLIP, &g_tpAutoSeen)) g_tpReq = 11;
	/* the saved-locations folder is listed once the menu is up */
	/* (the settings read goes out on the same tick and holds the mailbox: retry until the listing is posted) */
	if (!g_savedLocStarted && ol_menu_ready() && savedloc_reload()) g_savedLocStarted = 1;
	nearveh_refresh();
	maploc_tick();
	savedloc_tick();
	debug_search_tick(g_open, !g_ui_active && !savedloc_osk_busy() && !viceonline_osk_busy() &&
	                  !bodyguard_extra_keyboard_busy() && !spooner_browser_keyboard_busy(), g_page, ol_osk_open, ol_osk_poll);
	debug_menu_tick();
	settings_hotkeys_menu_tick(); /* the R3 + button events the pad hook queued: fx calls belong to this tick */
	settings_tick();
	teleport_request();
	teleport_rest_menu_tick();
	ol_menu_tick_completed();
	community_favorites_menu_tick();
	community_presets_menu_tick();
	xml_slots_menu_tick();
	/* Self rows: toggles and sliders act here, every tick, menu open or closed. Self is the
	 * single writer of the time scale (shared Self/Fun preset); the visible-menu ESP
	 * option (25 %) wins while the menu is open, the preset returns after closing. */
	const int weaponBlocked = g_open || g_ui_active || savedloc_osk_busy() || viceonline_osk_busy() ||
	                         bodyguard_extra_keyboard_busy() || debug_search_busy() || g_pmFx.typing ||
	                         weapon_give_keyboard_busy() || spooner_browser_keyboard_busy();
	self_possess_hold_tick(g_padButtons, weaponBlocked);
	self_effects_set_weapon_slow(weapon_gameplay_tick((uint32_t)g_scriptFrame, weaponBlocked,
		g_cameraNightVision || g_funDrunkMode || g_fxReq));
	weapon_ballistics_tick((uint32_t)g_scriptFrame, weaponBlocked);
	self_effects_set_menu_slow(g_espMenuTime == 1 && g_open && !g_ui_active);
	self_effects_tick();
	/* Self -> Movement: no clip (positie elke tick gezet) en walk through walls (collisie uit).
	 * De native-paren zijn op de console gemeten op 2026-12-12; zie de kop van self_noclip.c. */
	self_noclip_tick();
	self_superman_pose_tick(); /* v0.6 Abilities Superman: the pose on the flying ped of the fallback above */
	ship_link_tick();
	ship_deck_tick();   /* proef: draagplatform met de speler erop */   /* meethaak: objecten aan een voertuig hangen (scratch-aanvraag) */
	/* self_noclip_tick(): row and module exist, but the measured build crashed the game when it ran (see
	 * COORDINATION.md, 2026-12-09 10:2x). Keep the call out until the native pair is proven one by one. */
	int wanted_visible = g_open && g_page == WANTED_MENU_PAGE;
	int stats_visible = g_open && g_page == STATS_MENU_PAGE;
	wanted_menu_set_visible(wanted_visible);
	stats_menu_set_visible(stats_visible);
	wanted_menu_tick();
	stats_menu_tick();
	world_effects_tick();
	int wanted_dirty = wanted_menu_take_dirty();
	int stats_dirty = stats_menu_take_dirty();
	if ((wanted_visible && wanted_dirty) || (stats_visible && stats_dirty)) ++g_scrollRev;
	playermodel_effects_bind_return(pm_return_model);
	playermodel_effects_tick();
	world_rest_menu_tick();
	ipl_menu_tick();
	particles_menu_tick();
	gamemods_menu_tick();
	spooner_spawn_tick(); /* script tick, before the Spooner freeze/roster effects */
	spawn_moving_tick(); /* zet de snelheid op een object dat net gespawnd is (meteor, money rain) */
	map_loader_tick();  /* same thread, adjacent: the loader shares the creator and its file answers */
	objectbrowser_effects_tick();
	spooner_browser_keyboard_tick(!g_ui_active && !savedloc_osk_busy() && !debug_search_busy() &&
	                              !viceonline_osk_busy() && !g_pmFx.typing && !bodyguard_extra_keyboard_busy(),
	                              ol_osk_open, ol_osk_poll);
	spooner_browser_tick();
	spooner_trailer_tick();
	spooner_effects_tick();
	weapon_effects_tick();
	consumables_effects_tick();
	anim_effects_tick();
	viceonline_set_osk_blocked(g_ui_active || savedloc_osk_busy() || debug_search_busy() ||
	                         g_pmFx.typing || bodyguard_extra_keyboard_busy() || spooner_browser_keyboard_busy());
	viceonline_set_teleport_busy(g_ui_active || g_tp.active || g_warp.active);
	viceonline_menu_tick();
	{
		static uint32_t viceonline_rev;
		if (viceonline_rev != g_voTextRev) {
			viceonline_rev = g_voTextRev;
			if (viceonline_menu_page(g_page)) ++g_rev;
		}
		float target[3];
		if (viceonline_take_teleport(target)) tp_menu_floor(target[0], target[1], target[2]);
	}
}

/* MCP action: queue a floor teleport, driven to completion by teleport_tick. Runs in the script tick. */
int ol_action_teleport(float x, float y, float z)
{
	if (!tp_floor_target(x, y, z) || !ol_menu_ready()) return 0;
	tp2_mark(40);          /* RPC-handler bereikt; daarna 1..4 uit tp_start_floor */
	bool accepted = tp_start_floor(x, y, z);
	tp2_mark(41);          /* tp_start_floor teruggekeerd */
	return accepted;
}

int ol_action_walk(float x, float y, float z, float speed)
{
	if (!ol_menu_ready()) return 0;
	return walk_to(x, y, z, speed);
}
