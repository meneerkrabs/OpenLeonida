#ifndef DECK_PLUGIN_H
#define DECK_PLUGIN_H

#include <stdint.h>
#include "vise.h"

/* Borrowed rows, low word first. Origins count half metres. */
typedef struct {
    const uint32_t *words;
    uint32_t rows, bits, words_per_row;
    int32_t first_row_h, right_bit0_h;
} deck_grid_t;

/* Return the static deck 14 survey. */
const deck_grid_t *deck_window_grid(void);
/* Test a zero-based cell, returning false outside the supplied grid. */
int deck_grid_cell_valid(const deck_grid_t *g, uint32_t row, uint32_t bit);
/* Round local metres to half metres, with ties away from zero. */
int deck_grid_valid(const deck_grid_t *g, float fwd, float right);

typedef enum {
    DECK_OK, DECK_LIMITED, DECK_BLOCKED, DECK_START_INVALID, DECK_BAD_INPUT,
    DECK_TIME_JUMP, DECK_DURATION_DONE, DECK_STOPPED
} deck_reason_t;
typedef struct {
    float fwd, right, dfwd, dright;
    unsigned steps;
    deck_reason_t reason;
} deck_move_t;

/* Return a static label, or UNKNOWN. */
const char *deck_reason_name(deck_reason_t reason);
/* Try up to 64 strides. Count attempts, mark slides LIMITED and stops BLOCKED. */
deck_move_t deck_constrain(const deck_grid_t *g, float fwd, float right, float dfwd, float dright);

typedef struct { double weighted, time; } deck_twavg_t;
/* Add a finite value with positive finite seconds to a zero-initialized accumulator. */
void deck_twavg_add(deck_twavg_t *acc, double value, double dt);
/* Return the time-weighted mean, or zero without samples. */
double deck_twavg_get(const deck_twavg_t *acc);

typedef struct {
    float x, y, dir_x, dir_y, speed;
    double duration;
} deck_motion_params_t;
typedef struct {
    float start_x, start_y, x, y, dir_x, dir_y, speed;
    double duration, remaining, distance, elapsed;
    uint64_t elapsed_ms;
    uint32_t last_ms;
    int active;
    deck_reason_t reason;
} deck_motion_t;
typedef struct {
    float dx, dy, total_x, total_y;
    double remaining;
    int clamped;
    deck_reason_t reason;
} deck_step_t;

/* Normalize direction and start at rest. Reject origins that lose a full 5 cm step. */
int deck_motion_start(deck_motion_t *m, const deck_motion_params_t *p, uint32_t now_ms);
/* Advance once by at most 5 cm, returning the reason also stored in out. */
deck_reason_t deck_motion_step(deck_motion_t *m, uint32_t now_ms, deck_step_t *out);
/* Accept speeds in (0, 2] m/s, leaving the old speed on failure. */
int deck_motion_set_speed(deck_motion_t *m, float speed);
/* Return applied metres per elapsed motion second, or zero before moving. */
double deck_motion_avg_speed(const deck_motion_t *m);

typedef struct {
    float prepare_fwd, prepare_right, swap_fwd, swap_right;
    float max_dz, half_fwd, half_right;
} deck_support_cfg_t;
typedef struct {
    uint32_t id;
    float fwd, right, surface_z;
} deck_plate_t;
typedef enum { DECK_IDLE, DECK_PREPARE, DECK_SWAPPED, DECK_HOLD } deck_support_state_t;
typedef struct {
    deck_support_cfg_t cfg;
    deck_plate_t active, reserve;
    deck_support_state_t state;
    int prepared;
} deck_support_t;
typedef struct {
    deck_support_state_t state;
    int place, stop;
    deck_plate_t target;
} deck_support_out_t;

/* Combine measured half extents with the provisional threshold values. */
deck_support_cfg_t deck_support_defaults(float half_fwd, float half_right);
/* Copy distinct plates and valid dimensions, initially with no prepared reserve. */
int deck_support_init(deck_support_t *s, const deck_support_cfg_t *cfg,
                      const deck_plate_t *active, const deck_plate_t *reserve);
/* Only place when out->place is set. HOLD requests a propulsion stop. */
deck_support_state_t deck_support_update(deck_support_t *s, float fwd, float right,
                                         float z, deck_support_out_t *out);

typedef uint32_t (*deck_clock_fn)(void *user);
typedef void (*deck_place_fn)(void *user, float x, float y);
typedef struct {
    deck_clock_fn clock;
    void *clock_user;
    deck_place_fn place;
    void *place_user;
} deck_plugin_config_t;
typedef struct {
    uint64_t ticks, placements;
    deck_reason_t last_reason;
    int active;
} deck_plugin_stats_t;

/* Copy callbacks before or after init. NULL restores host time and a no-op sink. */
void deck_plugin_configure(const deck_plugin_config_t *cfg);
/* Start on the current clock if loaded and parameters are valid. */
int deck_plugin_start_motion(const deck_motion_params_t *p);
/* Stop active motion without placing. */
void deck_plugin_stop_motion(void);
/* Read counters and motion status since init, reset on shutdown. */
deck_plugin_stats_t deck_plugin_stats(void);

typedef struct { uint64_t lo, hi; } deck_entity_t;
typedef struct { float x, y, z; } deck_position_t;
typedef struct { deck_entity_t id; deck_position_t position; } deck_roster_item_t;

/* Return 1 on success. Write min(capacity, total) complete items. */
typedef int (*deck_player_fn)(void *user, deck_position_t *position);
typedef int (*deck_roster_fn)(void *user, deck_roster_item_t *items, size_t capacity,
                              size_t *written, size_t *total);
typedef enum {
    DECK_LINE_HIT, DECK_LINE_CLEAR, DECK_LINE_PENDING, DECK_LINE_ERROR
} deck_line_status_t;
typedef deck_line_status_t (*deck_probe_fn)(void *user, float x, float y, float top,
                                            float bottom, float *hit_z);
typedef struct {
    deck_player_fn player;
    deck_roster_fn roster;
    deck_probe_fn probe;
    void *user;
} deck_providers_t;

/* Copy optional providers. The clock comes from deck_plugin_configure. */
void deck_plugin_configure_providers(const deck_providers_t *providers);

enum { DECK_SAMPLE_CLOCK = 1, DECK_SAMPLE_PLAYER = 2, DECK_SAMPLE_ROSTER = 4 };
typedef enum {
    DECK_SAMPLE_OK, DECK_SAMPLE_NO_CLOCK, DECK_SAMPLE_NO_PLAYER, DECK_SAMPLE_PLAYER_ERROR,
    DECK_SAMPLE_NO_ROSTER, DECK_SAMPLE_ROSTER_ERROR, DECK_SAMPLE_BAD_INPUT, DECK_SAMPLE_TRUNCATED
} deck_sample_reason_t;
typedef struct {
    uint32_t valid, tick;
    deck_position_t player;
    float fwd, right;
    size_t count, total;
    int truncated;
    deck_sample_reason_t reason;
    /* Host tick and independent motion diagnostics. */
    uint64_t ticks;
    double dt_seconds, remaining;
    int active;
    deck_reason_t motion_reason;
} deck_sample_t;

/* Sample once per source. Only the first count items are valid. */
deck_sample_t deck_sample(deck_roster_item_t *items, size_t capacity);
const char *deck_sample_reason_name(deck_sample_reason_t reason);

#define DECK_PROBE_MAX_LENGTH 100.0f
typedef enum {
    DECK_PROBE_HIT, DECK_PROBE_CLEAR, DECK_PROBE_PENDING, DECK_PROBE_ERROR,
    DECK_PROBE_NO_PROVIDER, DECK_PROBE_BAD_INPUT
} deck_probe_status_t;
typedef struct { deck_probe_status_t status; float z, dz; } deck_probe_t;

/* On HIT, dz is hit height minus expected height in metres. */
deck_probe_t deck_probe(float x, float y, float top, float bottom, float expected_z);

#define DECK_PLACE_HASH UINT64_C(0x53E25C7ADC65CCAE)
#define DECK_PLACE_HANDLER UINT64_C(0x6f69ae0) /* Candidate only. */
typedef enum {
    DECK_PLACE_OK, DECK_PLACE_NO_HOST, DECK_PLACE_NO_CAPABILITY, DECK_PLACE_NO_INVOKE,
    DECK_PLACE_BAD_ENTITY, DECK_PLACE_BAD_COORD, DECK_PLACE_NATIVE_ERROR,
    DECK_PLACE_BAD_OUTPUT, DECK_PLACE_REASON_COUNT
} deck_place_reason_t;
typedef struct {
    uint64_t calls, succeeded, errors[DECK_PLACE_REASON_COUNT];
    vise_status_t last_status;
} deck_place_stats_t;
typedef struct { deck_entity_t entity; float z; } deck_place_target_t;

/* Build the final eight slots without touching host or statistics. */
deck_place_reason_t deck_place_make_slots(deck_entity_t entity, float x, float y, float z,
                                           uint64_t slots[8]);
deck_place_reason_t deck_place(deck_entity_t entity, float x, float y, float z);
const char *deck_place_reason_name(deck_place_reason_t reason);
deck_place_stats_t deck_place_stats(void);
/* Pass a live deck_place_target_t as place_user. */
void deck_place_callback(void *user, float x, float y);

/* Register one script tick on a compatible host. */
VISE_PLUGIN_ENTRY(const vise_host_api_v1 *host, vise_plugin_info_v1 *info);
/* Release only the original host registration. */
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1 *host);

#endif
