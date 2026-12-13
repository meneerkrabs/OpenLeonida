#ifndef LEONIDA_NEARVEH_H
#define LEONIDA_NEARVEH_H
/* Teleport > Nearby vehicles (Leonida v0.6 "Nearby vehicles" on its Teleport to vehicles page): the vehicles in
 * the game's vehicle pool around the player, nearest first. The scan only reads memory the caller hands it. */
#include <stdbool.h>
#include <stdint.h>
#define NEARVEH_MAX 24
#define NEARVEH_LABEL_CAP sizeof("Unknown model 0x00000000 32768 m")
typedef struct { uintptr_t object; uint32_t model; float x, y, z, dist; } NearVeh;
/* Same layout as TeleportPool in teleport.c. */
typedef struct { uintptr_t entries; uint32_t stride, count; uintptr_t reserved[2], flags; } OlVehPool;
/* Pure: every vehicle in the pool (in use, state 2, not the one the player is in, outside the min_m ring) sorted
 * by horizontal distance to (px, py); dist is the squared distance. Returns how many were stored (<= max). */
int nearveh_scan(const OlVehPool* pool, const void* current, float px, float py, int min_m, NearVeh* out, int max);
/* The page's rows: 0 = "Rescan", 1..n = vehicles, then a status row. */
void nearveh_reset(void);
void nearveh_request_rescan(void);
const char* nearveh_scan_status(void);
const char* nearveh_rescan_label(void);
int nearveh_count(void);
int nearveh_ready(void);
/* Plain ASCII identifier and rounded distance; out holds at least NEARVEH_LABEL_CAP bytes. */
void nearveh_label(char out[static NEARVEH_LABEL_CAP], const NearVeh* v);
/* Filled by the caller after a scan. */
void nearveh_publish(const NearVeh* list, int n);
const NearVeh* nearveh_row(int row);   /* 1..n are vehicles */
#endif
