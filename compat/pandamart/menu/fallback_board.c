#include "fallback_board.h"
#include <stddef.h>
#define FB_PIER_X 262.0f
#define FB_PIER_Y (-320.0f)
#define FB_PIER_Z 6.0f
#define FB_DECK_X 256.5f
#define FB_DECK_Y (-247.7f)
#define FB_DECK_Z 36.8f
void fb_choose(float px, float py, int have_player, fb_target *out) {
    if (!out) return;
    int near = 0;
    if (have_player) {
        float dx = px - FB_DECK_X, dy = py - FB_DECK_Y;
        near = (dx * dx + dy * dy) < 900.0f;
    }
    if (near) { out->x = FB_DECK_X; out->y = FB_DECK_Y; out->z = FB_DECK_Z; out->deck = 1; }
    else { out->x = FB_PIER_X; out->y = FB_PIER_Y; out->z = FB_PIER_Z; out->deck = 0; }
}
