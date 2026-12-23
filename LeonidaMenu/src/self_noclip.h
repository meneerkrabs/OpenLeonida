#ifndef LEONIDA_SELF_NOCLIP_H
#define LEONIDA_SELF_NOCLIP_H
/* No clip (v0.6 p206, "No clip / No clip (L1/R1 down/up, L3 fast) / No clip speed"). v0.6's own free-move mode is
 * not in the decompilation as a reusable routine, so this port keeps the ped frozen and moves it by coordinates each
 * script tick: D-pad for the horizontal plane, cross/circle for up and down, L3 for the fast multiplier, and entity
 * collision off while the mode is on so walls do not stop the move. All game calls sit in self_noclip_tick(); the
 * arithmetic is in self_noclip_step() so it can be tested on the host. */
#include <stdint.h>

typedef struct { float x, y, z; } NcVec;

/* One step. heading is the ped's heading in radians (0 = +Y, clockwise as the game counts it). fwd/back/left/right/
 * up/down are 0 or 1 from the held buttons, fast is 0 or 1, speed in m/s, dt in seconds. Returns 1 when it moved. */
int self_noclip_step(NcVec *p, float heading, int fwd, int back, int left, int right, int up, int down, int fast,
                     float speed, float dt);

/* Once per script tick, after self_effects_tick(): freeze and collision-off on the rising edge of g_selfNoClip,
 * move while it is on, undo both when it goes off. Safe when there is no player ped. */
void self_noclip_tick(void);

/* State of the last tick: 0 = off, 1 = on and frozen, -1 = wanted but there was no ped (retried next tick). */
int self_noclip_state(void);

/* Once per script tick, right after self_noclip_tick(): the v0.6 Superman pose (abilities_more.c
 * am_superman_pose) on the ped the Superman fallback is flying, released on that same ped when the
 * mode ends, the ped changes or the player enters a vehicle. Nothing to do in the other modes. */
void self_superman_pose_tick(void);

#ifdef SELF_NOCLIP_TEST
int self_superman_pose_state(void); /* 0 idle, 1 dictionary requested, 2 clip playing */
#endif

#endif
