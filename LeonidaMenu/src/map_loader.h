#ifndef LEONIDA_MAP_LOADER_H
#define LEONIDA_MAP_LOADER_H
#include "map_xml.h"

#define MAP_NAME_MAX 96u
#define MAP_DIRECTORY "/data/leonida/xml/maps/"

typedef enum {
    MAP_IDLE, MAP_OPENING, MAP_READING, MAP_WAIT_CREATOR, MAP_SPAWNING,
    MAP_CANCELLING, MAP_DONE, MAP_CANCELLED, MAP_ERROR
} MapState;

typedef struct {
    MapState state;
    unsigned total, placed, skipped, failed;
    const char *error;
} MapStatus;

/* Script thread only, including MCP dispatch via tick_rpc. Name is a literal .xml basename. */
int map_name_valid(const char *name);
int map_load_begin(const char *name);
/* Same machine with another folder: Object Spooner > Saved maps (XML) reads the v0.6 folder
 * /data/leonida/xml/spooner/maps (spooner_files.c). `directory` may end with or without '/'. */
int map_load_begin_dir(const char *directory, const char *name);
void map_load_cancel(void); /* Drain pending I/O / in-flight creator; no rollback. */
void map_loader_tick(void); /* Exactly once, immediately after spooner_spawn_tick. */
const MapStatus *map_load_status(void);
const char *map_state_name(MapState state);
#endif
