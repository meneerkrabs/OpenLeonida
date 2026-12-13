/* Object spawnen met een snelheid. Zie spawn_moving.h voor de herkomst van elk getal. */
#include "spawn_moving.h"

#include "fx.h"
#include "offsets.h"
#include "spooner_spawn.h"

/* Toestand van de ene lopende aanvraag (de Spooner-machine doet er toch maar een per keer). */
static uint32_t s_obj_before;
static float s_vel[3];
static int s_pending;
static int s_status;

int spawn_moving_request(uint64_t model, const float pos[3], const float vel[3])
{
	if (!model || !pos || !vel) return 0;
	if (s_pending) return 0;
	if (!spooner_spawn_request_loose_at(model, pos)) return 0;
	s_obj_before = spooner_spawn_object_id();
	s_vel[0] = vel[0];
	s_vel[1] = vel[1];
	s_vel[2] = vel[2];
	s_pending = 1;
	s_status = 0;
	return 1;
}

void spawn_moving_tick(void)
{
	if (!s_pending) return;
	/* Wachten tot de Spooner-machine klaar is en er een nieuw object ligt. */
	if (spooner_spawn_state() != SPOONER_SPAWN_IDLE) return;
	uint32_t id = spooner_spawn_object_id();
	if (id == 0 || id == s_obj_before) {
		s_pending = 0;
		s_status = -1;
		return;
	}
	uint64_t handle[2] = {0, 0};
	spooner_spawn_handle(handle);
	if (!(handle[0] | handle[1])) {
		s_pending = 0;
		s_status = -1;
		return;
	}
	/* 0x3817d / 0x6c5de: SET_ENTITY_VELOCITY met 4 slots {ent0, ent1, xy, z}. */
	uint64_t args[4] = {handle[0], handle[1], fx_xy(s_vel[0], s_vel[1]), fx_float(s_vel[2])};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(SPAWN_MOVING_H_SET_VELOCITY, args, 4, out);
	s_pending = 0;
	s_status = 1;
}

int spawn_moving_meteor(const float pos[3], const float dir[3], float speed)
{
	if (!pos || !dir) return 0;
	float vel[3] = {dir[0] * speed, dir[1] * speed, dir[2] * speed};
	return spawn_moving_request(SPAWN_MOVING_METEOR_MODEL_0, pos, vel);
}

int spawn_moving_money(const float player[3], float r1, float r2, int32_t cash)
{
	if (!player) return 0;
	if (cash <= 0) cash = SPAWN_MOVING_MONEY_CASH_MIN;
	if (cash > SPAWN_MOVING_MONEY_CASH_MAX) cash = SPAWN_MOVING_MONEY_CASH_MAX;
	float pos[3] = {
		player[0] + r1 + SPAWN_MOVING_MONEY_OFFSET,
		player[1] + r2 + SPAWN_MOVING_MONEY_OFFSET,
		player[2] + SPAWN_MOVING_MONEY_HEIGHT,
	};
	float vel[3] = {0.0f, 0.0f, -1.0f}; /* 0xbf800000 in het v0.6-verzoek */
	return spawn_moving_request(SPAWN_MOVING_MONEY_MODEL, pos, vel);
}

int spawn_moving_last_status(void) { return s_status; }
