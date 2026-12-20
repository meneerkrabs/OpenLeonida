#ifndef OL_VISE_GLUE_H
#define OL_VISE_GLUE_H

#include "deck_plugin.h"
#include "ps5_vise_backend_openleonida.h"

extern const ps5_ol_table_t ol_native_table;

typedef struct {
    deck_clock_fn clock;
    void *user;
    ps5_ol_send_fn send;
    const ps5_ol_table_t *table;
    uint64_t entity[2];
    float z;
} ol_vise_config_t;

/* Alleen op de scriptthread. De tabel en user blijven eigendom van de aanroeper. */
vise_status_t ol_vise_init(const ol_vise_config_t *config);
/* Alleen bij stilstand instellen. Twee nullen schakelen plaatsing uit. */
vise_status_t ol_vise_set_entity(uint64_t lo, uint64_t hi, float z);
void ol_vise_tick(void);
void ol_vise_shutdown(void);
const vise_host_api_v1 *ol_vise_api(void);
const ps5_ol_stats_t *ol_vise_stats(void);
vise_status_t ol_vise_last_placement(uint64_t lanes[4]);

#endif
