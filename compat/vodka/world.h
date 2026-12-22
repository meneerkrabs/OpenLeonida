#ifndef VICEWAVE_VODKA_WORLD_H
#define VICEWAVE_VODKA_WORLD_H
#include "host.h"
#include "internal.h"
#include <math.h>
#include <string.h>

/* Internal synthetic pool. Index zero in the ped pool is the player. */
enum { VW_POOL = 16 };
typedef struct {
    Entity id;
    uint32_t thread;
    uint64_t model, born;
    float heading;
    double speed_modifier;
    char tag[65];
} Unit;
extern Unit vw_units[3][VW_POOL];
int vw_index(Entity e, int kind);
bool vw_track(Entity e, const Vector3 *pos);
int vw_list(void *out, int cap, const void *src, int count, size_t width);
void vw_stock_reset(void);
void vw_stock_retire(int kind, int slot);
void vw_garage_reset(void);
void vw_garage_retire(int kind, int slot);
void vw_looks_reset(void);
void vw_looks_retire(int kind, int slot);
void vw_dress(int slot);
void vw_looks_tick(void);
#endif
