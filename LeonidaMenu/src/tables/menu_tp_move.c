/* Teleport > Movement & height: the six rows of Leonida v0.6 page 89. Hand written, same MenuItem layout as the generated tables. */
#include "tables.h"
#include "globals.h"

const MenuItem kTpMove[6] __attribute__((section(".table.kTpMove"), used)) = {
    {0, 0, 8, 0, 0, "Teleport forward", 0, 0, 0, 0, 0, 0, 0},
    {3, 0, 0, 0, 0, "Forward distance (m)", (int32_t *)&g_tpFwdDist, 1, 1000, 1, 0, 0, 0},
    {0, 0, 45, 0, 4, "Teleport up", 0, 0, 0, 0, 0, 0, 0},
    {3, 0, 0, 0, 0, "Teleport up altitude (m)", (int32_t *)&g_tpUpAlt, 1, 5000, 5, 0, 0, 0},
    {0, 0, 55, 0, 7, "Teleport to space (4 km)", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs a proven action-55/8 consumer and fog-of-war operation. */
    {0, 0, 55, 0, 8, "Reveal map (fog of war)", 0, 0, 0, 0, 0, 0, 0},
};
