#ifndef OL_VISE_GLUE_H
#define OL_VISE_GLUE_H

#include "deck_plugin.h"
#include "ps5_vise_backend_openleonida.h"

typedef enum { OL_PLUGIN_DECK, OL_PLUGIN_HALFHP, OL_PLUGIN_COUNT } ol_plugin_id_t;
typedef struct {
    const char *name;
    vise_plugin_entry_fn init;
    vise_plugin_shutdown_fn shutdown;
} ol_plugin_entry_t;

VISE_PLUGIN_ENTRY_LINKAGE VISE_PLUGIN_EXPORT vise_status_t VISE_CALL
vise_halfhp_init(const vise_host_api_v1 *host, vise_plugin_info_v1 *info);
VISE_PLUGIN_ENTRY_LINKAGE VISE_PLUGIN_EXPORT void VISE_CALL
vise_halfhp_shutdown(const vise_host_api_v1 *host);

extern const ol_plugin_entry_t ol_vise_plugins[OL_PLUGIN_COUNT];
extern const ps5_ol_table_t ol_native_table;

typedef struct {
    deck_clock_fn clock;
    void *user;
    ps5_ol_send_fn send;
    const ps5_ol_table_t *table;
    uint64_t entity[2];
    float z;
    /* Bit 1u << id, standaard alleen deck. Uitschakelen heeft voorrang. */
    uint32_t plugin_enable, plugin_disable;
} ol_vise_config_t;

/* Alleen op de scriptthread. De tabel en user blijven eigendom van de aanroeper. */
vise_status_t ol_vise_init(const ol_vise_config_t *config);
/* Wissel tussen ticks. Info is geleend tot uitschakeling of herstart. */
vise_status_t ol_vise_plugin_set(ol_plugin_id_t id, int on);
int ol_vise_plugin_active(ol_plugin_id_t id);
const vise_plugin_info_v1 *ol_vise_plugin_info(ol_plugin_id_t id);
/* Alleen bij stilstand instellen. Twee nullen schakelen plaatsing uit. */
vise_status_t ol_vise_set_entity(uint64_t lo, uint64_t hi, float z);
void ol_vise_tick(void);
void ol_vise_shutdown(void);
const vise_host_api_v1 *ol_vise_api(void);
const ps5_ol_stats_t *ol_vise_stats(void);
vise_status_t ol_vise_last_placement(uint64_t lanes[4]);

#endif
