#ifndef FALLBACK_BOARD_H
#define FALLBACK_BOARD_H
/* Offline-testable choice and two-stage plan for the existing Lazaretto-ship
 * fallback.  Stage 0 idle, 1 pier requested, 2 deck requested. */
typedef struct { float x, y, z; int deck; } fb_target;
typedef struct { int stage; unsigned ticks; fb_target target; } fb_plan;
void fb_choose(float px, float py, int have_player, fb_target *out);
int  fb_request(fb_plan *p, float px, float py, float pz, int have_player, fb_target *out);
int  fb_tick(fb_plan *p, float px, float py, int have_player, fb_target *out);
void fb_reset(fb_plan *p);
#endif
