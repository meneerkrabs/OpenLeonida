#ifndef FALLBACK_BOARD_H
#define FALLBACK_BOARD_H
/* Offline-testable choice of the existing Lazaretto-ship fallback target. */
typedef struct { float x, y, z; int deck; } fb_target;
void fb_choose(float px, float py, int have_player, fb_target *out);
#endif
