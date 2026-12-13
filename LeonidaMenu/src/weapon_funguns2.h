#ifndef LEONIDA_WEAPON_FUNGUNS2_H
#define LEONIDA_WEAPON_FUNGUNS2_H

/* Weapon > Fun guns, tweede laag (kWeaponFunGuns, 13 rijen). Vult weapon_funguns.c aan met de
 * toestands- en voorwaardelogica uit v0.6 .text 0x39432..0x3b54d, 0x1974e, 0x4952b, 0x96341.
 * Woordadressen (0x15xxxx/0x159xxx/0x119xxx/0x128xxx) zijn menu-ELF-statewoorden; de poort geeft
 * ze door als parameters/struct-velden, de tick-koppeling hoort bij de aanroeper.
 * Alleen gelezen/getranscribeerd wat in de disassembly staat; zie funguns2_blocker() per rij. */
#include <stdint.h>
#include "fx.h"
#include "weapon_funguns.h"

/* rij 0 (0x1974e): 1 als de hit-tak mag lopen: (now - last) >= 13 */
int funguns2_hit_gate(uint32_t now, uint32_t last);
/* rij 0: GET_VEHICLE_PED_IS_IN(ped), 3 slots {ped0,ped1,0}; 1 als de ped GEEN voertuig heeft */
int funguns2_ped_on_foot(FxEntity ped);

/* rij 1 (0x39432): knop 9 (bextr 0x109) = vasthouden, alleen als feature aan, geen menu en menuwoord 0 */
int funguns2_held(int feature_on, int menu_open, uint32_t buttons, uint32_t menu_word);
/* rij 1: 1 = nieuwe druk (vorige 0, nu 1) */
int funguns2_pressed(int prev_held, int held);
/* rij 1: stored handle blijft alleen als de opgezochte handle gelijk is, anders 0 */
uint64_t funguns2_keep_target(uint64_t stored, uint64_t resolved);

/* rij 3/6 (0x39580..0x39620): doelsnelheid = (origin + dist*dir - entpos) * 8; length > 300 =>
 * loslaten (return 0); length > 45 => op 45 afgekapt. */
int funguns2_hold_velocity(FunGunsVec origin, FunGunsVec dir, float dist, FunGunsVec ent, FunGunsVec* out);
/* rij 3 (0x39c5c..0x39c83): 1 = hold-tak slaat over */
int funguns2_hold_skip(uint32_t buttons, uint32_t menu_word, int w1591a8);

/* rij 2 (0x3973b..0x397b2): kandidaat binnen 60 m (dist^2 <= 3600) in xy; x = (int16)*32 + float */
int funguns2_field_in_range(int16_t gx, float fx, int16_t gy, float fy, float cx, float cy);
/* rij 2: dubbele-id-filter, lijst van max 48 id's; 1 = toegevoegd */
int funguns2_field_add(uint32_t* list, uint32_t* count, uint32_t id);
/* rij 2: 0xfc3d0, index = (teller)%5 */
uint32_t funguns2_field_pick(uint32_t counter);

/* rij 4 (0x39fc6..0x3a0f6): keuze 1..9, anders 0; toestand 0x158960 volgt */
int funguns2_choice(int word);
enum { FG2_IDLE = 0, FG2_STREAM = 1, FG2_CREATED = 2, FG2_ACTIVE = 3 };
/* 0x3a522: spawn-done teller; >= 0x12d ticks (301) zonder resultaat = opgeven */
int funguns2_spawn_wait(uint32_t* counter, int spawn_done); /* 1 klaar, 0 wachten, -1 opgeven */
/* 0x3a033/0x3a076: 0x2ec0430(model,0) -> rax+edx, dan 0x1d07e80(&h,0,0x159210) met nulstaart.
 * Return 1 als eax != 0. handle[0]=rax, handle[1]=edx. */
int funguns2_spawn_create(uint64_t model, uint64_t handle[2], void* scratch);
void funguns2_spawn_release(uint64_t handle[2]); /* 0x3a0ac: 0x2eee7d0(&handle) */

/* rij 5 (0x3a94b, 0x3ab81, 0x96341) */
/* 0x3a94b..0x3aba4: have = word 0x158a28, state = word 0x158a30, stored = qwords 0x158a48/50.
 * 1 = nieuw doel (stored wordt bijgewerkt), 0 = zelfde, 2 = oude stored toepassen, 3 = niets */
int funguns2_aim_changed(int have, int state, uint64_t stored[2], const uint64_t cur[2]);
void funguns2_aim_apply(const uint64_t handle[2], const int8_t sb[2]); /* 0x3a9eb loop, 2x 4 slots {h0,h1,u16 tab,(s8)sb} */
void funguns2_aim_default(void); /* 0x96341: 0x6c7df70 {0,0}, 2 slots */
/* aantal regels in de 0x3abf6-lus: 3, of 2 als (flags&0x3c)!=0 */
int funguns2_aim_rows(uint32_t flags);

/* rij 7 */
float funguns2_hold_update(float dist, uint32_t buttons, int type, int feature_on);
/* rij 8 (0x4952b): masker na onderdrukking; wist 0x400 (en 0x800 via 0xfffff3ff) */
uint32_t funguns2_pad_suppress(uint32_t mask, int target_set, int w1591a4, uint32_t flags40, uint32_t menu_word, uint32_t esi);

/* rij 9..12 */
int funguns2_melee_gate(int w158920, int w158924);                         /* 0x3a439/0x3a442 */
int funguns2_melee_button(uint32_t buttons, uint32_t menu_word);           /* 0x3a44f..0x3a470 */
int funguns2_melee_rising(int prev, int now);                              /* 0x3a4cf */
void funguns2_melee_dir(FunGunsVec* d);                                    /* {0,1,0} (0x3a499) */
void funguns2_damage_dir(float ax, float ay, float bx, float by, float out[2]); /* 0x3b4c8 */
int funguns2_kill_gate(int w158928, int menu_set);                         /* 0x3a41d/0x3b456 */
void funguns2_kill(FxEntity target, FxEntity owner);                       /* 7 slots, zie weapon_funguns.c */

const char* funguns2_blocker(int row);

#endif
