#ifndef LEONIDA_SPAWN_MOVING_H
#define LEONIDA_SPAWN_MOVING_H

#include <stdint.h>

/* Een object spawnen dat meteen beweegt.
 *
 * De v0.6-menu doet dit via zijn wachtrij FUN_001649b1 (4 records van 0x88 op 0x246970) en een
 * consument die het object aanmaakt en daarna een snelheid zet. Die consument is spelcode
 * (.text 0x1649b1 in de eboot) en niet in deze port aanwezig. Wat wel bewezen is:
 *   - het aanmaken zelf: de Spooner-creator 0x1fd8210, al in gebruik door spooner_spawn.c;
 *   - de snelheid: SET_ENTITY_VELOCITY 0x6f61490 met 4 slots {ent0, ent1, xy, z}, op twee
 *     plaatsen in de v0.6-menu gemeten (0x3817d en 0x6c5de).
 * Deze module zet die twee achter elkaar: eerst het bewezen spawnpad, dan de snelheid op het
 * opgeleverde object. Geen spelcode nagebouwd, geen adres geraden.
 */

/* SET_ENTITY_VELOCITY, 4 slots. */
#define SPAWN_MOVING_H_SET_VELOCITY 0x6f61490u

/* De vier model-hashes die de v0.6-menukaart voor de meteoren gebruikt (.rodata 0xd3f60,
 * letterlijk uit de ELF gelezen: ab9eeac744f79577 e97bbdb0c79097b9 41aec20d3d88c533
 * 7418a232bfb4bedb, little endian). Welke van de vier bij welke variant hoort is zonder de
 * eboot niet te bewijzen; de port gebruikt de eerste en laat de keuze open. */
#define SPAWN_MOVING_METEOR_MODEL_0 UINT64_C(0x7795f744c7ea9eab)
#define SPAWN_MOVING_METEOR_MODEL_1 UINT64_C(0xb99790c7b0bd7be9)
#define SPAWN_MOVING_METEOR_MODEL_2 UINT64_C(0x33c5883d0dc2ae41)
#define SPAWN_MOVING_METEOR_MODEL_3 UINT64_C(0xdbbeb4bf32a21874)

/* Money rain-model, .text 0x340c0 van de v0.6-menu. */
#define SPAWN_MOVING_MONEY_MODEL UINT64_C(0xcc8b2ec5037e818d)

/* Money rain-constanten (.text 0x3400b..0x340dd). */
#define SPAWN_MOVING_MONEY_OFFSET  (-5.0f)  /* 0xd36e8, op x en y */
#define SPAWN_MOVING_MONEY_HEIGHT  12.0f    /* 0xd3a80, boven de speler */
#define SPAWN_MOVING_MONEY_CADENCE 45       /* frame % 45 == 0 */
#define SPAWN_MOVING_MONEY_CASH_MAX 10000   /* slider 0x11902c, standaard */
#define SPAWN_MOVING_MONEY_CASH_MIN 1000    /* 0x3e8 als de slider <= 0 staat */

/* Vraag een object aan dat na het spawnen de gegeven snelheid krijgt.
 * 1 = aangenomen, 0 = bezet of geen model. De snelheid wordt pas gezet als het object er is. */
int spawn_moving_request(uint64_t model, const float pos[3], const float vel[3]);

/* Eenmalig per scripttick, na spooner_spawn_tick(). */
void spawn_moving_tick(void);

/* Meteor: richting maal snelheid, zoals het v0.6-verzoek het doet. */
int spawn_moving_meteor(const float pos[3], const float dir[3], float speed);

/* Money rain: positie = speler + (r1, r2) + (-5, -5), z = speler.z + 12, snelheid (0,0,-1).
 * r1 en r2 zijn de twee trekkingen FUN_00164185(11) uit de v0.6-code; de aanroeper levert ze,
 * zodat dit pure rekenkunde blijft en host-testbaar is. */
int spawn_moving_money(const float player[3], float r1, float r2, int32_t cash);

/* Laatste status: 1 = snelheid gezet, 0 = nog niets, -1 = spawn mislukt of geen handle. */
int spawn_moving_last_status(void);

#endif
