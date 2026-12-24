#include "ship_stationary.h"

static void clear_active(ss_adapter *s)
{
    s->read_only = false;
    s->leave_after_spawn = false;
    s->token = 0;
    s->ticks = 0;
}

static ss_result fail(ss_adapter *s, ss_result result)
{
    s->last = result;
    s->state = SS_FAILED;
    return result;
}

static bool reading_safe(const ss_reading *r)
{
    return r->player_valid && r->heading_valid && r->water_valid &&
           r->water_ok && r->los_valid && r->los_ok;
}

static ss_result begin(ss_adapter *s, uint64_t token, bool read_only)
{
    if (!s || token == 0) return SS_BAD_ARGS;
    if (!s->enabled) return SS_UNAVAILABLE;
    if (s->state != SS_OFF) return SS_BUSY;
    if (!s->ops.probe) return SS_UNAVAILABLE;
    if (!read_only && (!s->ops.spawn_plate || !s->ops.read_plate || !s->ops.remove_plate))
        return SS_UNAVAILABLE;
    if (++s->generation == 0) s->generation = 1;
    s->token = token;
    s->read_only = read_only;
    s->leave_after_spawn = false;
    s->handle = 0;
    s->ticks = 0;
    s->reading = (ss_reading){0};
    s->last = SS_WAIT;
    s->state = SS_PROBE;
    return SS_WAIT;
}

static ss_result advance_probe(ss_adapter *s)
{
    if (++s->ticks > SS_TIMEOUT_TICKS) return fail(s, SS_TIMEOUT);
    ss_reading r = {0};
    int rc = s->ops.probe(s->ops.ctx, s->token, &r);
    if (rc == 0) return SS_WAIT;
    if (rc != 1) return fail(s, SS_UNAVAILABLE);
    s->reading = r;
    if (!reading_safe(&r)) return fail(s, SS_NOT_SAFE);
    if (s->read_only) {
        s->state = SS_PROBED;
        s->last = SS_OK;
        return SS_OK;
    }
    s->ticks = 0;
    s->state = SS_PLATE_WAIT;
    s->last = SS_WAIT;
    return SS_WAIT;
}

static ss_result advance_plate_wait(ss_adapter *s)
{
    if (++s->ticks > SS_TIMEOUT_TICKS) return fail(s, SS_TIMEOUT);
    uint64_t handle = 0;
    int rc = s->ops.spawn_plate(s->ops.ctx, s->token, &handle);
    if (rc == 0) return SS_WAIT;
    if (rc != 1) return fail(s, SS_UNAVAILABLE);
    if (handle == 0) return fail(s, SS_PLATE_INVALID);
    s->handle = handle;
    s->ticks = 0;
    if (s->leave_after_spawn) {
        s->leave_after_spawn = false;
        s->state = SS_CLEANUP;
        s->last = SS_OK;
        return SS_WAIT;
    }
    s->state = SS_PLATE_CHECK;
    s->last = SS_WAIT;
    return SS_WAIT;
}

static ss_result advance_plate_check(ss_adapter *s)
{
    if (++s->ticks > SS_TIMEOUT_TICKS) {
        s->last = SS_TIMEOUT;
        s->ticks = 0;
        s->state = SS_CLEANUP;
        return SS_WAIT;
    }
    bool alive = false;
    int rc = s->ops.read_plate(s->ops.ctx, s->token, s->handle, &alive);
    if (rc == 0) return SS_WAIT;
    if (rc != 1) {
        s->last = SS_UNAVAILABLE;
        s->ticks = 0;
        s->state = SS_CLEANUP;
        return SS_WAIT;
    }
    if (!alive) {
        s->handle = 0;
        return fail(s, SS_PLATE_INVALID);
    }
    s->state = SS_PLATE_ON;
    s->last = SS_OK;
    return SS_OK;
}

static ss_result advance_cleanup(ss_adapter *s)
{
    if (!s->ops.remove_plate) return fail(s, SS_UNAVAILABLE);
    if (++s->ticks > SS_TIMEOUT_TICKS) {
        s->last = SS_TIMEOUT;
        s->ticks = 0;
        s->state = SS_FAILED;
        return SS_TIMEOUT;
    }
    bool removed = false;
    int rc = s->ops.remove_plate(s->ops.ctx, s->token, s->handle, &removed);
    (void)removed;
    if (rc == 0) return SS_WAIT;
    if (rc != 1) return fail(s, SS_UNAVAILABLE);
    s->handle = 0;
    s->leave_after_spawn = false;
    if (s->last == SS_OK) {
        clear_active(s);
        s->state = SS_OFF;
        return SS_OK;
    }
    clear_active(s);
    s->state = SS_FAILED;
    return s->last;
}

void ss_init(ss_adapter *s, const ss_ops *ops)
{
    if (!s) return;
    s->state = SS_OFF;
    s->ops = ops ? *ops : (ss_ops){0};
    s->enabled = false;
    s->read_only = false;
    s->leave_after_spawn = false;
    s->token = 0;
    s->handle = 0;
    s->ticks = 0;
    s->generation = 0;
    s->last = SS_OK;
    s->reading = (ss_reading){0};
}

void ss_set_enabled(ss_adapter *s, bool enabled)
{
    if (s && s->state == SS_OFF) s->enabled = enabled;
}

ss_result ss_probe(ss_adapter *s, uint64_t token)
{
    return s ? begin(s, token, true) : SS_BAD_ARGS;
}

ss_result ss_board_request(ss_adapter *s, uint64_t token)
{
    return s ? begin(s, token, false) : SS_BAD_ARGS;
}

ss_result ss_leave(ss_adapter *s)
{
    if (!s) return SS_BAD_ARGS;
    if (s->state == SS_PLATE_WAIT) {
        s->leave_after_spawn = true;
        return SS_WAIT;
    }
    if (s->handle != 0 && (s->state == SS_PLATE_CHECK || s->state == SS_PLATE_ON ||
                           s->state == SS_CLEANUP || s->state == SS_FAILED)) {
        if (s->state == SS_PLATE_CHECK || s->state == SS_PLATE_ON) s->last = SS_OK;
        s->ticks = 0;
        s->state = SS_CLEANUP;
        return SS_WAIT;
    }
    if (s->state == SS_PROBE || s->state == SS_PROBED || s->state == SS_OFF ||
        s->state == SS_FAILED) {
        if (s->handle != 0) return SS_BUSY;
        clear_active(s);
        s->state = SS_OFF;
        s->last = SS_OK;
        return SS_OK;
    }
    return SS_WAIT;
}

ss_result ss_tick(ss_adapter *s)
{
    if (!s) return SS_BAD_ARGS;
    switch (s->state) {
    case SS_PROBE: return advance_probe(s);
    case SS_PLATE_WAIT: return advance_plate_wait(s);
    case SS_PLATE_CHECK: return advance_plate_check(s);
    case SS_CLEANUP: return advance_cleanup(s);
    case SS_PROBED:
    case SS_PLATE_ON: return SS_OK;
    case SS_FAILED: return s->last;
    case SS_OFF: return s->last;
    }
    return SS_BAD_ARGS;
}

bool ss_aboard(const ss_adapter *s)
{
    return s && s->state == SS_PLATE_ON && !s->read_only && s->handle != 0;
}
