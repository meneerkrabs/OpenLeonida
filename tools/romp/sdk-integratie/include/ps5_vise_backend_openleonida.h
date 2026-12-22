#ifndef PS5_VISE_BACKEND_OPENLEONIDA_H
#define PS5_VISE_BACKEND_OPENLEONIDA_H

#include "ps5_vise_host.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PS5_OL_MAX_SLOTS 16u
#define PS5_OL_LANES     4u

/* Geef bij succes een niet-nulwaarde terug en schrijf het absolute handleradres. */
typedef int (*ps5_ol_lookup_fn)(void *ud, uint64_t hash, uint64_t *handler);
/* Synchroon op de script-tick. nslots telt de gebruikte slots; de rest is nul.
   Positief: vier lanes geschreven. Nul: geweigerd. Negatief: transportfout. */
typedef int (*ps5_ol_send_fn)(void *ud, uint64_t handler, const uint64_t slots[PS5_OL_MAX_SLOTS],
                              uint32_t nslots, uint64_t lanes[PS5_OL_LANES]);
typedef void (*ps5_ol_log_fn)(void *ud, vise_log_level_t level, const char *msg, size_t len);
typedef int32_t (*ps5_ol_capability_fn)(void *ud, const char *name, size_t len);
typedef int32_t (*ps5_ol_menu_open_fn)(void *ud);
typedef int (*ps5_ol_deny_fn)(void *ud, uint64_t hash);

typedef struct ps5_ol_native_entry {
    uint64_t hash;
    uint64_t handler;
} ps5_ol_native_entry_t;

typedef struct ps5_ol_table {
    const ps5_ol_native_entry_t *entries;
    size_t count;
} ps5_ol_table_t;

/* table_ud wijst naar een ps5_ol_table_t, oplopend op hash. Adres nul telt als onbekend. */
int ps5_ol_table_lookup(void *table_ud, uint64_t hash, uint64_t *handler);

typedef struct ps5_ol_backend_config {
    void *ud;                            /* Gedeeld door alle callbacks. */
    ps5_ol_lookup_fn lookup;             /* Vereist voor invoke_native. */
    ps5_ol_send_fn send;                 /* Vereist voor invoke_native. */
    ps5_ol_log_fn log;                   /* NULL laat berichten weg. */
    ps5_ol_capability_fn has_capability; /* NULL gebruikt de ingebouwde controle. */
    ps5_ol_menu_open_fn is_menu_open;    /* NULL betekent gesloten. */
    ps5_ol_deny_fn deny;                 /* Niet nul blokkeert de hash. */
} ps5_ol_backend_config_t;

typedef struct ps5_ol_stats {
    uint32_t calls, ok, not_found, rejected, transport_errors;
} ps5_ol_stats_t;

typedef struct ps5_ol_backend {
    ps5_vise_backend_t base;             /* base.ud wijst naar deze instantie. */
    ps5_ol_backend_config_t cfg;
    ps5_ol_stats_t stats;
} ps5_ol_backend_t;

/* Init kopieert cfg (NULL voor lege configuratie). Verplaats be daarna niet. */
void ps5_ol_backend_init(ps5_ol_backend_t *be, const ps5_ol_backend_config_t *cfg);
const ps5_vise_backend_t *ps5_ol_backend_base(const ps5_ol_backend_t *be);
const ps5_ol_stats_t *ps5_ol_backend_stats(const ps5_ol_backend_t *be);
int32_t ps5_ol_backend_is_menu_open(const ps5_ol_backend_t *be);
/* Na ps5_vise_host_init installeren. Andere backends melden een gesloten menu. */
void ps5_ol_backend_install_host_hooks(ps5_vise_host_t *h);

#ifdef __cplusplus
}
#endif
#endif
