#ifndef SHIP_STATIONARY_H
#define SHIP_STATIONARY_H

#include <stdbool.h>
#include <stdint.h>

/* Host-tested state machine only. It never calls a game native by itself:
 * every side effect goes through an explicitly supplied ops table. A NULL
 * hook means the capability is unavailable and the request is refused. */
#ifndef SS_TIMEOUT_TICKS
#define SS_TIMEOUT_TICKS 120u
#endif

typedef enum {
    SS_OFF = 0,
    SS_PROBE,
    SS_PROBED,
    SS_PLATE_WAIT,
    SS_PLATE_CHECK,
    SS_PLATE_ON,
    SS_CLEANUP,
    SS_FAILED
} ss_state;

typedef enum {
    SS_OK = 0,
    SS_WAIT = 1,
    SS_UNAVAILABLE = -1,
    SS_BUSY = -2,
    SS_BAD_ARGS = -3,
    SS_STALE = -4,
    SS_NOT_SAFE = -5,
    SS_TIMEOUT = -6,
    SS_PLATE_INVALID = -7
} ss_result;

/* All fields are mandatory for a safe activation. Unknown fields stay false. */
typedef struct {
    bool player_valid;
    float px, py, pz;
    bool heading_valid;
    float heading;
    bool water_valid;
    bool water_ok;
    bool los_valid;
    bool los_hit;
    bool los_ok;
    float ground_z;
} ss_reading;

/* Implementations must check the exact token and handle; 1 = completed,
 * 0 = pending, negative = failed. Hooks remain NULL until a game-build check
 * has proved them. Removing an already absent plate may report removed=false. */
typedef struct {
    void *ctx;
    int (*probe)(void *ctx, uint64_t token, ss_reading *out);
    int (*spawn_plate)(void *ctx, uint64_t token, uint64_t *handle);
    int (*read_plate)(void *ctx, uint64_t token, uint64_t handle, bool *alive);
    int (*remove_plate)(void *ctx, uint64_t token, uint64_t handle, bool *removed);
} ss_ops;

typedef struct {
    ss_state state;
    ss_ops ops;
    bool enabled;
    bool read_only;
    bool leave_after_spawn;
    uint64_t token;
    uint64_t handle;
    uint32_t ticks;
    uint32_t generation;
    ss_result last;
    ss_reading reading;
} ss_adapter;

void ss_init(ss_adapter *s, const ss_ops *ops);
void ss_set_enabled(ss_adapter *s, bool enabled);
ss_result ss_probe(ss_adapter *s, uint64_t token);
ss_result ss_board_request(ss_adapter *s, uint64_t token);
ss_result ss_leave(ss_adapter *s);
ss_result ss_tick(ss_adapter *s);
bool ss_aboard(const ss_adapter *s);

#endif
