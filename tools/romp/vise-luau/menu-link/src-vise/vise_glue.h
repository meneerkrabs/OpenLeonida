#ifndef OL_VISE_GLUE_H
#define OL_VISE_GLUE_H
#include "deck_plugin.h"
/* VISE-runtime op de menu-tick; alleen gebouwd met make VISE=1 (-DOL_VISE). */
extern volatile int32_t g_viseOn; /* 0 = idle: geen run_ticks, nul natives */
void ol_vise_tick(void);          /* eenmaal per menu-tick, aan het eind van script_hook() */
vise_status_t ol_vise_init_status(void);
vise_status_t ol_vise_set_entity(uint64_t lo, uint64_t hi, float z);
vise_status_t ol_vise_last_placement(void);
int ol_vise_start_motion(const deck_motion_params_t *p);
#endif
