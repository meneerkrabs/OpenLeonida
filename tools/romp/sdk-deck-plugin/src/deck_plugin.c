#include <stddef.h>
#include <stdint.h>
#include <float.h>
#include "vise.h"
#include "deck_plugin.h"
#include "deck_floor_window.inc"

static int finite_float(float x)
{
    return x == x && x >= -FLT_MAX && x <= FLT_MAX;
}

static float magnitude(float x)
{
    return x < 0 ? -x : x;
}

static int grid_ok(const deck_grid_t *g)
{
    return g && g->words && g->rows && g->bits &&
           g->words_per_row > (g->bits - 1) / 32 &&
           g->rows <= SIZE_MAX / sizeof(uint32_t) / g->words_per_row;
}

const deck_grid_t *deck_window_grid(void)
{
    return &window_grid;
}

int deck_grid_cell_valid(const deck_grid_t *g, uint32_t row, uint32_t bit)
{
    if (!grid_ok(g) || row >= g->rows || bit >= g->bits) return 0;
    size_t index = (size_t)row * g->words_per_row + bit / 32;
    return (g->words[index] >> (bit % 32)) & 1u;
}

static int grid_index(float metres, int32_t origin, uint32_t count, uint32_t *index)
{
    if (!finite_float(metres) || magnitude(metres) > 4294967296.0f) return 0;
    /* Widen before adding half a unit to preserve values just below ties. */
    double scaled = 2.0 * metres;
    int64_t cell = (int64_t)(scaled + (scaled < 0 ? -0.5 : 0.5)) - origin;
    if (cell < 0 || cell >= count) return 0;
    *index = (uint32_t)cell;
    return 1;
}

int deck_grid_valid(const deck_grid_t *g, float fwd, float right)
{
    uint32_t row, bit;
    return g && grid_index(fwd, g->first_row_h, g->rows, &row) &&
           grid_index(right, g->right_bit0_h, g->bits, &bit) &&
           deck_grid_cell_valid(g, row, bit);
}

const char *deck_reason_name(deck_reason_t reason)
{
    static const char *const labels[] = {
        "OK", "LIMITED", "BLOCKED", "START_INVALID", "BAD_INPUT",
        "TIME_JUMP", "DURATION_DONE", "STOPPED"
    };
    return (unsigned)reason < sizeof(labels) / sizeof(labels[0]) ? labels[reason] : "UNKNOWN";
}

deck_move_t deck_constrain(const deck_grid_t *g, float fwd, float right, float dfwd, float dright)
{
    deck_move_t move = {.fwd = fwd, .right = right, .reason = DECK_BAD_INPUT};
    if (!grid_ok(g) || !finite_float(fwd) || !finite_float(right) ||
        !finite_float(dfwd) || !finite_float(dright)) return move;
    if (!deck_grid_valid(g, fwd, right)) {
        move.reason = DECK_START_INVALID;
        return move;
    }

    int prefer_fwd = magnitude(dfwd) >= magnitude(dright);
    float span = prefer_fwd ? magnitude(dfwd) : magnitude(dright);
    move.reason = DECK_OK;
    if (span == 0) return move;

    /* Keep the original stride even for requests beyond the iteration cap. */
    double n = (double)span / 0.19f;
    if (n < 0x1p52) {
        uint64_t whole = (uint64_t)n;
        n = (double)whole + (n > whole);
    }
    unsigned limit = n > 64 ? 64 : (unsigned)n;
    if (n > 64) move.reason = DECK_LIMITED;
    double df = dfwd / n, dr = dright / n;
    double f = fwd, r = right;
    for (unsigned i = 0; i < limit; ++i) {
        ++move.steps;
        double nf = f + df, nr = r + dr;
        /* At large origins a single float increment can span several cells. */
        int free_f = df != 0 && magnitude((float)nf - move.fwd) <= 0.5f &&
                     deck_grid_valid(g, (float)nf, move.right);
        int free_r = dr != 0 && magnitude((float)nr - move.right) <= 0.5f &&
                     deck_grid_valid(g, move.fwd, (float)nr);
        if ((!df || free_f) && (!dr || free_r) && deck_grid_valid(g, (float)nf, (float)nr)) {
            f = nf;
            r = nr;
        } else if (free_f || free_r) {
            if (free_f && (!free_r || prefer_fwd)) f = nf;
            else r = nr;
            move.reason = DECK_LIMITED;
        } else {
            move.reason = DECK_BLOCKED;
            break;
        }
        move.fwd = (float)f;
        move.right = (float)r;
    }
    move.dfwd = move.fwd - fwd;
    move.dright = move.right - right;
    return move;
}

void deck_twavg_add(deck_twavg_t *acc, double value, double dt)
{
    if (acc && value >= -DBL_MAX && value <= DBL_MAX && dt > 0 && dt <= DBL_MAX) {
        acc->weighted += value * dt;
        acc->time += dt;
    }
}

double deck_twavg_get(const deck_twavg_t *acc)
{
    return acc && acc->time > 0 ? acc->weighted / acc->time : 0;
}

int deck_motion_set_speed(deck_motion_t *m, float speed)
{
    if (!m || !(speed > 0 && speed <= 2)) return 0;
    m->speed = speed;
    return 1;
}

int deck_motion_start(deck_motion_t *m, const deck_motion_params_t *p, uint32_t now_ms)
{
    deck_motion_t next = {0};
    if (!m || !p || !finite_float(p->x) || !finite_float(p->y) ||
        !finite_float(p->dir_x) || !finite_float(p->dir_y) ||
        !(p->duration > 0 && p->duration <= DBL_MAX) ||
        !deck_motion_set_speed(&next, p->speed)) return 0;

    /* Scale first so Newton iteration only sees squared lengths in [1,2]. */
    float ax = magnitude(p->dir_x), ay = magnitude(p->dir_y);
    double scale = ax > ay ? ax : ay;
    if (scale == 0) return 0;
    double x = p->dir_x / scale, y = p->dir_y / scale;
    double square = x*x + y*y, length = 1;
    for (int i = 0; i < 5; ++i) length = (length + square / length) * 0.5;
    next.dir_x = (float)(x / length);
    next.dir_y = (float)(y / length);
    /* Reject origins where even a full placement would disappear. */
    if ((float)(p->x + next.dir_x * 0.05) == p->x &&
        (float)(p->y + next.dir_y * 0.05) == p->y) return 0;
    next.start_x = next.x = p->x;
    next.start_y = next.y = p->y;
    next.duration = next.remaining = p->duration;
    next.last_ms = now_ms;
    next.active = 1;
    *m = next;
    return 1;
}

deck_reason_t deck_motion_step(deck_motion_t *m, uint32_t now_ms, deck_step_t *out)
{
    if (!m || !out) return DECK_BAD_INPUT;
    *out = (deck_step_t){0};
    uint32_t ms = now_ms - m->last_ms;
    if (m->active && ms) {
        m->last_ms = now_ms;
        if (ms > 500) {
            m->active = 0;
            m->reason = DECK_TIME_JUMP;
        } else {
            double dt = ms / 1000.0;
            if (dt > m->remaining) dt = m->remaining;
            double distance = m->speed * dt;
            if (distance > 0.05) {
                distance = 0.05;
                out->clamped = 1;
            }
            out->dx = (float)(m->dir_x * distance);
            out->dy = (float)(m->dir_y * distance);
            m->distance += distance;
            /* Recompute from whole milliseconds to avoid cumulative expiry drift. */
            m->elapsed_ms += ms;
            m->elapsed = m->elapsed_ms / 1000.0;
            m->x = (float)(m->start_x + m->dir_x * m->distance);
            m->y = (float)(m->start_y + m->dir_y * m->distance);
            m->remaining = m->duration - m->elapsed;
            if (m->remaining <= 0) {
                m->elapsed = m->duration;
                m->remaining = 0;
                m->active = 0;
                m->reason = DECK_DURATION_DONE;
            }
        }
    }
    out->total_x = (float)(m->dir_x * m->distance);
    out->total_y = (float)(m->dir_y * m->distance);
    out->remaining = m->remaining;
    out->reason = m->reason;
    return out->reason;
}

double deck_motion_avg_speed(const deck_motion_t *m)
{
    return m && m->elapsed > 0 ? m->distance / m->elapsed : 0;
}

deck_support_cfg_t deck_support_defaults(float half_fwd, float half_right)
{
    return (deck_support_cfg_t){7.7f, 3.15f, 8.5f, 3.7f, 0.15f, half_fwd, half_right};
}

static int plate_ok(const deck_plate_t *p)
{
    return p && finite_float(p->fwd) && finite_float(p->right) && finite_float(p->surface_z);
}

int deck_support_init(deck_support_t *s, const deck_support_cfg_t *cfg,
                      const deck_plate_t *active, const deck_plate_t *reserve)
{
    if (!s || !cfg || !plate_ok(active) || !plate_ok(reserve) || active->id == reserve->id ||
        !(cfg->prepare_fwd > 0 && cfg->prepare_fwd < cfg->swap_fwd && cfg->swap_fwd <= FLT_MAX &&
          cfg->prepare_right > 0 && cfg->prepare_right < cfg->swap_right && cfg->swap_right <= FLT_MAX &&
          cfg->max_dz >= 0 && cfg->max_dz <= FLT_MAX &&
          cfg->half_fwd > 0 && cfg->half_fwd <= FLT_MAX &&
          cfg->half_right > 0 && cfg->half_right <= FLT_MAX)) return 0;
    *s = (deck_support_t){.cfg = *cfg, .active = *active, .reserve = *reserve};
    return 1;
}

static int outside(const deck_plate_t *p, float fwd, float right, float hf, float hr)
{
    return magnitude(fwd - p->fwd) > hf || magnitude(right - p->right) > hr;
}

deck_support_state_t deck_support_update(deck_support_t *s, float fwd, float right,
                                         float z, deck_support_out_t *out)
{
    if (!out) return DECK_HOLD;
    *out = (deck_support_out_t){.state = DECK_HOLD, .stop = 1};
    if (!s) return DECK_HOLD;
    const deck_support_cfg_t *c = &s->cfg;
    if (!finite_float(fwd) || !finite_float(right) || !finite_float(z)) {
        s->state = DECK_HOLD;
    } else if (outside(&s->active, fwd, right, c->swap_fwd, c->swap_right)) {
        if (!s->prepared || outside(&s->reserve, fwd, right, c->half_fwd, c->half_right) ||
            magnitude(z - s->reserve.surface_z) > c->max_dz) {
            s->state = DECK_HOLD;
        } else {
            deck_plate_t old = s->active;
            s->active = s->reserve;
            s->reserve = old;
            s->prepared = 0;
            s->state = DECK_SWAPPED;
        }
    } else if (outside(&s->active, fwd, right, c->prepare_fwd, c->prepare_right)) {
        s->state = DECK_PREPARE;
        if (!s->prepared || outside(&s->reserve, fwd, right, c->swap_fwd, c->swap_right)) {
            s->reserve.fwd = fwd;
            s->reserve.right = right;
            s->prepared = 1;
            out->place = 1;
            out->target = s->reserve;
        }
    } else {
        s->state = DECK_IDLE;
        s->prepared = 0;
    }
    out->stop = s->state == DECK_HOLD;
    out->state = s->state;
    return s->state;
}

typedef struct {
    const vise_host_api_v1 *host;
    vise_handle_t tick;
    deck_plugin_config_t cfg;
    deck_motion_t motion;
    uint32_t ms;
    double fraction;
    uint64_t ticks, placements;
} plugin_t;

static plugin_t plugin;

static uint32_t clock_ms(void)
{
    return plugin.cfg.clock ? plugin.cfg.clock(plugin.cfg.clock_user) : plugin.ms;
}

/* Log only transitions. Speeds are in integer millimetres per second. */
static void log_state(const char *text, int with_speed)
{
    char line[64];
    size_t n = 0;
    if (!plugin.host || !plugin.host->log) return;
    for (; n < 48 && text[n]; ++n) line[n] = text[n];
    if (with_speed && plugin.motion.speed > 0 && plugin.motion.speed <= 2) {
        unsigned speed = (unsigned)(plugin.motion.speed * 1000.0 + 0.5);
        for (unsigned d = 1000; d; d /= 10) {
            if (speed >= d || d == 1) line[n++] = (char)('0' + speed / d % 10);
        }
    }
    plugin.host->log(plugin.host->ctx, VISE_LOG_INFO, (vise_str_view_t){line, n});
}

void deck_plugin_configure(const deck_plugin_config_t *cfg)
{
    deck_plugin_config_t next = cfg ? *cfg : (deck_plugin_config_t){0};
    int changed = plugin.cfg.clock != next.clock || plugin.cfg.clock_user != next.clock_user;
    plugin.cfg = next;
    if (changed && plugin.motion.active) plugin.motion.last_ms = clock_ms();
}

int deck_plugin_start_motion(const deck_motion_params_t *p)
{
    if (!plugin.host || !deck_motion_start(&plugin.motion, p, clock_ms())) return 0;
    log_state("motion started mm/s=", 1);
    return 1;
}

void deck_plugin_stop_motion(void)
{
    if (!plugin.motion.active) return;
    plugin.motion.active = 0;
    plugin.motion.remaining = 0;
    plugin.motion.reason = DECK_STOPPED;
    log_state(deck_reason_name(DECK_STOPPED), 0);
}

deck_plugin_stats_t deck_plugin_stats(void)
{
    return (deck_plugin_stats_t){plugin.ticks, plugin.placements,
                                 plugin.motion.reason, plugin.motion.active};
}

static void VISE_CALL on_tick(void *user, double dt_seconds)
{
    (void)user;
    if (!plugin.host) return;
    ++plugin.ticks;
    if (!plugin.cfg.clock && dt_seconds > 0) {
        /* An unrepresentable interval must still trip the jump guard. */
        double ms = dt_seconds < 4294967.0 ? dt_seconds * 1000 + plugin.fraction : 501;
        uint32_t whole = (uint32_t)ms;
        plugin.ms += whole;
        plugin.fraction = ms - whole;
    }
    if (!plugin.motion.active) return;
    deck_step_t step;
    deck_motion_step(&plugin.motion, clock_ms(), &step);
    if (step.dx || step.dy) {
        ++plugin.placements;
        if (plugin.cfg.place) plugin.cfg.place(plugin.cfg.place_user, plugin.motion.x, plugin.motion.y);
    }
    if (step.reason != DECK_OK) log_state(deck_reason_name(step.reason), 0);
}

#define VIEW(s) (vise_str_view_t){s, sizeof(s) - 1}

VISE_PLUGIN_ENTRY(const vise_host_api_v1 *host, vise_plugin_info_v1 *info)
{
    if (!host || !info) return VISE_ERR_INVALID_ARG;
    if (!vise_host_compatible(host)) return VISE_ERR_ABI_MISMATCH;
    if (plugin.host) return VISE_ERR_ALREADY_REGISTERED;
    if (!host->query_capability || !host->register_tick || !host->unregister_tick)
        return VISE_ERR_NOT_SUPPORTED;
    int32_t present = 0;
    vise_status_t status = host->query_capability(host->ctx, VIEW("script_tick"), &present);
    if (status != VISE_OK) return status;
    if (!present) return VISE_ERR_NOT_SUPPORTED;
    *info = (vise_plugin_info_v1){sizeof(*info), VISE_ABI_MAJOR, VISE_ABI_MINOR,
                                 VIEW("deck-plugin"), VIEW("0.1.0-ps5"), VIEW("VISE/PS5")};
    vise_handle_t handle = {0};
    status = host->register_tick(host->ctx, on_tick, NULL, &handle);
    if (status != VISE_OK) return status;
    plugin.host = host;
    plugin.tick = handle;
    log_state("deck-plugin loaded", 0);
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1 *host)
{
    if (!host || host != plugin.host) return;
    (void)host->unregister_tick(host->ctx, plugin.tick);
    deck_plugin_stop_motion();
    plugin = (plugin_t){0};
}
