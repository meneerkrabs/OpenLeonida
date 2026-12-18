#include "offsets.h"

/* The handlers use a packed 16-byte vector in two consecutive argument slots. */
typedef union TpVectorSlots {
	struct {
		float x, y, z, pad;
	} vector;
	uint64_t slots[2];
} TpVectorSlots;

// inlined into teleport_tick @ 0xa33a-0xade8
/* Fase-markers voor de zelftest: de loader schrijft elke wijziging van CTRL+0x120 weg ("menu mark N 0 0" in het log).
 * Een marker staat VOOR de native die hij noemt, of erna als hij "terug" heet: de laatste waarde voor een val wijst de
 * aanroep aan. Codes in tp_update (tp_start_floor en tp_finish staan in runtime.c: 1..4 en 26/27/30/31):
 *   20 binnen, 21 ped/voertuig gelezen, 22 fase 1 (scene-wacht) betreden
 *   23 grond gevonden / 29 grondmis (na GROUND_PROBE)
 *   35 voor SCENE_START, 24 geldige handle / 36 niet-nul afgewezen / 28 handle 0
 *   25 voor SCENE_LOAD, 32 SCENE_LOAD terug (de native wordt standaard overgeslagen: 32 volgt dan meteen op 25; met
 *   -DOL_SCENE_LOAD wordt hij aangeroepen)
 *   33 voor SCENE_READY, 34 SCENE_READY terug
 *   50 voor SET_POSITION (fase 1), 51 terug, 52 fase 1 klaar of verlopen -> tp_finish
 *   53/54 voor/na COLLISION_READY, 55/56 voor/na REQUEST_STREAMING, 57/58 voor/na SET_POSITION (wachtlus)
 *   59 wachtlus klaar of verlopen -> tp_finish (fallback)
 *   60 OL_SKIP_SCENE: scene-blok en wachtlus overgeslagen -> tp_finish
 * De loader pollt CTRL+0x120 ongeveer elke 100 ms, dus markers uit dezelfde tick vallen samen tot de laatste. Met
 * -DOL_MARK_SLOW=<us> (make MARKSLOW=<us>, alleen voor een testbuild) wacht de schrijver na elke marker >= 23 (de eerste
 * OL_MARK_SLOW_N keer, standaard 60; make MARKSLOWN=<n>), zodat de loader ze allemaal in volgorde ziet. */
static void tp2_mark(uint32_t code)
{
	if (!tp_pointer((uintptr_t)g_args, sizeof *g_args)) return;
	*(volatile uint32_t*)((char*)g_args + 0x120) = code;
#ifdef OL_MARK_SLOW
#ifndef OL_MARK_SLOW_N
#define OL_MARK_SLOW_N 60
#endif
	{
		static uint32_t left = OL_MARK_SLOW_N;
		if (code >= 23 && left && tp_span((uintptr_t)g_args->usleep, 1)) {
			--left;
			g_args->usleep(OL_MARK_SLOW);
		}
	}
#endif
}

static void tp_update(void)
{
	if (g_tp.active != 1) return;
	tp2_mark(20);
	bool bad_scene = g_tp.phase == 1 && (!g_tp.scene_handle || g_tp.scene_handle == -1 ||
	                                   !tp_coord(g_tp.ground_z) || !tp_coord(g_tp.ground_z + 1.0f));
	if (bad_scene || !tp_position(g_tp.target_x, g_tp.target_y, g_tp.stream_z) ||
	    !tp_coord(g_tp.probe_z) || !__builtin_isfinite(g_tp.heading)) {
		g_tp.active = 0;
		return;
	}

	NativeResult ped = nat_result(NATIVE_PLAYER_PED_ID, NULL, 0);
	if (!tp_entity(ped.slot)) {
		g_tp.active = 0;
		return;
	}
	uint64_t ped_args[3] = {ped.slot[0], ped.slot[1], 1};
	(void)nat_vec3(NATIVE_GET_ENTITY_COORDS, ped_args, 3);
	ped_args[2] = 0;
	NativeResult vehicle = nat_result(NATIVE_GET_VEHICLE_PED_IS_IN, ped_args, 3);
	_Alignas(16) uint64_t entity[2] = {ped.slot[0], ped.slot[1]};
	if (vehicle.slot[0] | vehicle.slot[1]) {
		if (!tp_entity(vehicle.slot)) {
			g_tp.active = 0;
			return;
		}
		entity[0] = vehicle.slot[0];
		entity[1] = vehicle.slot[1];
	}
	int in_vehicle = (entity[0] != ped.slot[0] || entity[1] != ped.slot[1]);
	tp2_mark(21);

	if (g_tp.phase == 1) {
		tp2_mark(22);
		tp2_mark(33);
		uint64_t ready = nat1(GAME_SCENE_READY, (uint32_t)g_tp.scene_handle);
		tp2_mark(34);
		if ((!ready || tp_sentinel(ready)) && (uint32_t)++g_tp.phase_frames < 151) {
			TpVectorSlots pos = {.vector = {g_tp.target_x, g_tp.target_y, g_tp.stream_z, 0}};
			uint64_t args[8] = {entity[0], entity[1], pos.slots[0], pos.slots[1], nat_float(g_tp.heading), 0, 0, 0};
			tp2_mark(50);
			nat_call(GAME_ENTITY_SET_POSITION, args, 8);
			tp2_mark(51);
			return;
		}
		tp2_mark(52);
		tp_finish(g_tp.target_x, g_tp.target_y, g_tp.ground_z + 1.0f, entity, in_vehicle);
		return;
	}

	_Alignas(16) float ground = __builtin_nanf("");
	TpVectorSlots probe = {.vector = {g_tp.target_x, g_tp.target_y, g_tp.probe_z, 0}};
	uint64_t probe_args[4] = {probe.slots[0], probe.slots[1], 1, (uintptr_t)&ground};
	uint32_t found = (uint32_t)nat_call(GAME_GROUND_PROBE, probe_args, 4);
	if (found == UINT32_MAX || !tp_coord(ground) || !tp_coord(ground + 1.0f)) found = 0;
	tp2_mark(found ? 23u : 29u);
	if (found) {
		if (found == 1 && in_vehicle) {
			uintptr_t object = ((uintptr_t (*)(uint64_t*))(uintptr_t)GAME_ENTITY_FROM_HANDLE)(entity);
			if (!tp_pointer(object, 0xfb)) {
				g_tp.active = 0;
				return;
			}
			if (*(uint8_t*)(object + 0x30) != 2 || (uint8_t)(*(uint8_t*)(object + 0xfa) - 9) >= 2) {
				TpVectorSlots at = {.vector = {g_tp.target_x, g_tp.target_y, ground, 0}};
				const float missing = __builtin_nanf("");
				_Alignas(16) TpVectorSlots node = {.vector = {missing, missing, missing, 0}};
				_Alignas(16) float heading = missing;
				uint64_t args[7] = {
				    at.slots[0], at.slots[1], (uintptr_t)&node, (uintptr_t)&heading, 1, nat_float(3.0f), 0};
				uint64_t status = nat_call(GAME_VEHICLE_NODE, args, 7);
				if (status) {
					if (tp_sentinel(status) || !tp_position(node.vector.x, node.vector.y, node.vector.z) ||
					    !tp_coord(node.vector.z + 3.0f) || !tp_coord(heading)) {
						tp2_mark(29);
						goto ground_miss;
					}
					g_tp.target_x = node.vector.x;
					g_tp.target_y = node.vector.y;
					g_tp.probe_z = node.vector.z + 3.0f;
					g_tp.heading = heading * 0.01745329f;
					return;
				}
			}
		}
		g_tp.ground_z = ground;
#ifdef OL_SKIP_SCENE
		/* Testbuild (make SKIPSCENE=1): geen scene-blok (SCENE_START/LOAD) en geen wachtlus; direct naar tp_finish, om te
		 * meten of tp_finish zelf veilig is. De scene-code hieronder blijft staan maar wordt niet bereikt. */
		tp2_mark(60);
		tp_finish(g_tp.target_x, g_tp.target_y, ground + 1.0f, entity, in_vehicle);
		return;
#endif
		TpVectorSlots landing = {.vector = {g_tp.target_x, g_tp.target_y, ground + 1.0f, 0}};
		tp2_mark(35);
		uint64_t raw = nat_call(GAME_SCENE_START, landing.slots, 2);
		g_tp.scene_handle = raw < UINT32_MAX ? (int32_t)raw : 0;
		if (raw && !g_tp.scene_handle) tp2_mark(36);
		tp2_mark(g_tp.scene_handle ? 24u : 28u);
		if (g_tp.scene_handle) {
			tp2_mark(25);
			/* STANDAARD: SCENE_LOAD wordt overgeslagen. Met de native viel het spel in 5 van 5 consoleruns weg (laatste marker 25 of 41);
			 * zonder komt de speler aan, drijft hij niet en leeft het spel >= 19 min (docs/console-bisect-teleport-20261217.md,
			 * variant S). SCENE_START, de READY-wachtlus en alle markers blijven: alleen deze ene aanroep vervalt. Alleen voor een
			 * bisect weer aan te zetten met -DOL_SCENE_LOAD (make SCENELOAD=1). */
#ifdef OL_SCENE_LOAD
			nat1(GAME_SCENE_LOAD, (uint32_t)g_tp.scene_handle);
#endif
			tp2_mark(32);
			g_tp.phase = 1;
			g_tp.phase_frames = 0;
		} else {
			tp_finish(g_tp.target_x, g_tp.target_y, ground + 1.0f, entity, in_vehicle);
		}
		return;
	}

ground_miss:
#ifdef OL_SKIP_SCENE
	/* Testbuild: grondmis -> ook geen wachtlus, direct naar tp_finish op de gevraagde positie. */
	tp2_mark(60);
	tp_finish(g_tp.fallback_x, g_tp.fallback_y, g_tp.fallback_z, entity, in_vehicle);
	return;
#endif
	if ((uint32_t)++g_tp.phase_frames >= 901) {
		tp2_mark(59);
		tp_finish(g_tp.fallback_x, g_tp.fallback_y, g_tp.fallback_z, entity, in_vehicle);
		tp_sound(6);
		return;
	}
	TpVectorSlots stream = {.vector = {g_tp.target_x, g_tp.target_y, g_tp.stream_z, 0}};
	tp2_mark(53);
	uint64_t collision = nat_call(GAME_COLLISION_READY, stream.slots, 2);
	tp2_mark(54);
	if (collision && !tp_sentinel(collision))
		++g_tp.collision_ready_frames;
	else
		g_tp.collision_ready_frames = 0;
	if (g_tp.collision_ready_frames >= 16) {
		if (g_tp.probe_z >= 999.0f) {
			tp2_mark(59);
			tp_finish(g_tp.fallback_x, g_tp.fallback_y, g_tp.fallback_z, entity, in_vehicle);
			tp_sound(6);
			return;
		}
		g_tp.probe_z = 1000.0f;
		g_tp.collision_ready_frames = 0;
	}
	tp2_mark(55);
	nat_call(GAME_REQUEST_STREAMING, stream.slots, 2);
	tp2_mark(56);
	uint64_t args[8] = {entity[0], entity[1], stream.slots[0], stream.slots[1], nat_float(g_tp.heading), 0, 0, 0};
	tp2_mark(57);
	nat_call(GAME_ENTITY_SET_POSITION, args, 8);
	tp2_mark(58);
}
