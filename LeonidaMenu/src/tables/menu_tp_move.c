/* Teleport > Movement & height: the six rows of Leonida v0.6 page 89. Hand written, same MenuItem layout as the generated tables. */
#include "tables.h"
#include "globals.h"

const MenuItem kTpMove[6] __attribute__((section(".table.kTpMove"), used)) = {
    {0, 0, 8, 0, 0, "Teleport forward", 0, 0, 0, 0, 0, 0, 0},
    {3, 0, 0, 0, 0, "Forward distance (m)", (int32_t *)&g_tpFwdDist, 1, 1000, 1, 0, 0, 0},
    {0, 0, 45, 0, 4, "Teleport up", 0, 0, 0, 0, 0, 0, 0},
    {3, 0, 0, 0, 0, "Teleport up altitude (m)", (int32_t *)&g_tpUpAlt, 1, 5000, 5, 0, 0, 0},
    {0, 0, 55, 0, 7, "Teleport to space (4 km)", 0, 0, 0, 0, 0, 0, 0},
    /* effect: needs a console run; reveal_begin/reveal_tick built from v0.6 .text 0x88ad/0x77f3 (0x1104 cells, 0x30 per tick); needs wiring of action 55/8 and a console run (built in spooner_more.c) */
    {0, 0, 55, 0, 8, "Reveal map (fog of war)", 0, 0, 0, 0, 0, 0, 0},
};
