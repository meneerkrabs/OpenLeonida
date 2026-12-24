#include "ship_stationary.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint64_t expected_token;
    ss_handle handle;
    ss_handle foreign;
    int probe_calls, spawn_calls, read_calls, remove_calls;
    int probe_pending, spawn_pending;
    int probe_rc, spawn_rc, read_rc, remove_rc;
    int remove_fail_once, alive, removed;
    ss_reading reading;
} fake;

static int same(ss_handle a, ss_handle b)
{
    return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static int empty(ss_handle a)
{
    return (a.slot[0] | a.slot[1]) == 0;
}

static int probe_cb(void *ctx, uint64_t token, ss_reading *out)
{
    fake *f = ctx;
    assert(token == f->expected_token);
    f->probe_calls++;
    if (f->probe_rc != 1) return f->probe_rc;
    if (f->probe_pending-- > 0) return 0;
    *out = f->reading;
    return 1;
}

static int spawn_cb(void *ctx, uint64_t token, ss_handle *handle)
{
    fake *f = ctx;
    assert(token == f->expected_token);
    f->spawn_calls++;
    if (f->spawn_rc != 1) return f->spawn_rc;
    if (f->spawn_pending-- > 0) return 0;
    *handle = f->handle;
    return 1;
}

static int read_cb(void *ctx, uint64_t token, ss_handle handle, bool *alive)
{
    fake *f = ctx;
    assert(token == f->expected_token && same(handle, f->handle) && !same(handle, f->foreign));
    f->read_calls++;
    if (f->read_rc != 1) return f->read_rc;
    *alive = f->alive != 0;
    return 1;
}

static int remove_cb(void *ctx, uint64_t token, ss_handle handle, bool *removed)
{
    fake *f = ctx;
    assert(token == f->expected_token && same(handle, f->handle) && !same(handle, f->foreign));
    f->remove_calls++;
    if (f->remove_fail_once) { f->remove_fail_once = 0; return -1; }
    if (f->remove_rc != 1) return f->remove_rc;
    *removed = f->removed != 0;
    return 1;
}

static fake good(uint64_t token)
{
    fake f;
    memset(&f, 0, sizeof f);
    f.expected_token = token;
    f.handle = (ss_handle){{0x5555, 0x6666}};
    f.foreign = (ss_handle){{0x9999, 0xaaaa}};
    f.probe_rc = f.spawn_rc = f.read_rc = f.remove_rc = 1;
    f.alive = 1;
    f.removed = 1;
    f.reading = (ss_reading){.player_valid = true, .heading_valid = true,
                             .water_valid = true, .water_ok = true,
                             .los_valid = true, .los_hit = false, .los_ok = true};
    return f;
}

static ss_ops ops_for(fake *f)
{
    return (ss_ops){.ctx = f, .probe = probe_cb, .spawn_plate = spawn_cb,
                    .read_plate = read_cb, .remove_plate = remove_cb};
}

static void test_disabled_and_missing_ops(void)
{
    fake f = good(0x11);
    ss_ops o = ops_for(&f);
    ss_adapter s;
    ss_init(&s, &o);
    assert(ss_board_request(&s, 0x11) == SS_UNAVAILABLE);
    assert(ss_tick(&s) == SS_OK);
    assert(f.probe_calls + f.spawn_calls + f.read_calls + f.remove_calls == 0);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0) == SS_BAD_ARGS);
    o.probe = NULL;
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x11) == SS_UNAVAILABLE);
    assert(f.probe_calls + f.spawn_calls + f.read_calls + f.remove_calls == 0);
    o = ops_for(&f);
    o.remove_plate = NULL;
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x11) == SS_UNAVAILABLE);
    assert(ss_tick(&s) == SS_OK && !ss_aboard(&s));
    assert(f.probe_calls + f.spawn_calls + f.read_calls + f.remove_calls == 0);
}

static void test_probe_and_unsafe(void)
{
    fake f = good(0x22);
    ss_ops o = ops_for(&f);
    f.probe_pending = 1;
    ss_adapter s;
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x22) == SS_WAIT);
    assert(ss_board_request(&s, 0x22) == SS_BUSY);
    assert(ss_tick(&s) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT && s.state == SS_PLATE_WAIT);
    assert(!ss_aboard(&s));
    assert(f.probe_calls == 2 && f.spawn_calls == 0 && f.read_calls == 0 && f.remove_calls == 0);
    assert(ss_leave(&s) == SS_WAIT && s.state == SS_PLATE_WAIT);
    assert(ss_tick(&s) == SS_WAIT && s.state == SS_CLEANUP);
    assert(ss_tick(&s) == SS_OK && s.state == SS_OFF);
    assert(f.spawn_calls == 1 && f.read_calls == 0 && f.remove_calls == 1);
    assert(ss_board_request(&s, 0x22) == SS_WAIT);
    assert(ss_leave(&s) == SS_OK && s.state == SS_OFF);

    fake bad = good(0x23);
    bad.reading.water_valid = false;
    o = ops_for(&bad);
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x23) == SS_WAIT);
    assert(ss_tick(&s) == SS_NOT_SAFE && s.state == SS_FAILED);
    assert(bad.spawn_calls == 0 && bad.remove_calls == 0);
    assert(ss_leave(&s) == SS_OK && s.state == SS_OFF);

    fake badh = good(0x24);
    badh.reading.heading_valid = false;
    o = ops_for(&badh);
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x24) == SS_WAIT);
    assert(ss_tick(&s) == SS_NOT_SAFE && s.state == SS_FAILED);
    assert(ss_leave(&s) == SS_OK && s.state == SS_OFF);
}

static void test_probe_timeout(void)
{
    fake f = good(0x33);
    f.probe_pending = 10000;
    ss_ops o = ops_for(&f);
    ss_adapter s;
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x33) == SS_WAIT);
    for (unsigned i = 0; i < SS_TIMEOUT_TICKS; ++i) assert(ss_tick(&s) == SS_WAIT);
    assert(ss_tick(&s) == SS_TIMEOUT && s.state == SS_FAILED);
    assert(f.probe_calls == SS_TIMEOUT_TICKS);
}

static void test_board_and_leave(void)
{
    fake f = good(0x44);
    f.spawn_pending = 1;
    ss_ops o = ops_for(&f);
    ss_adapter s;
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x44) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT);
    assert(s.state == SS_PLATE_WAIT);
    assert(ss_tick(&s) == SS_WAIT);
    assert(s.state == SS_PLATE_WAIT && !ss_aboard(&s));
    assert(ss_tick(&s) == SS_WAIT);
    assert(s.state == SS_PLATE_CHECK && same(s.handle, f.handle));
    assert(ss_board_request(&s, 0x44) == SS_BUSY);
    assert(ss_tick(&s) == SS_OK && ss_aboard(&s));
    assert(s.state == SS_PLATE_ON);
    assert(f.probe_calls == 1 && f.spawn_calls == 2 && f.read_calls == 1 && f.remove_calls == 0);
    assert(ss_tick(&s) == SS_OK && f.read_calls == 1 && f.spawn_calls == 2);
    assert(ss_leave(&s) == SS_WAIT && s.state == SS_CLEANUP);
    assert(!ss_aboard(&s));
    assert(ss_tick(&s) == SS_OK && s.state == SS_OFF);
    assert(f.remove_calls == 1 && empty(s.handle) && s.token == 0);
    assert(ss_board_request(&s, 0x44) == SS_WAIT);
    assert(ss_leave(&s) == SS_OK);
}

static void test_leave_before_handle_and_bad_handle(void)
{
    fake f = good(0x55);
    f.spawn_pending = 5;
    ss_ops o = ops_for(&f);
    ss_adapter s;
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x55) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT);
    assert(ss_leave(&s) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT);
    for (int i = 0; i < 5; ++i) assert(ss_tick(&s) == SS_WAIT);
    assert(s.state == SS_CLEANUP && same(s.handle, f.handle));
    assert(!ss_aboard(&s));
    assert(ss_tick(&s) == SS_OK && s.state == SS_OFF);
    assert(f.spawn_calls == 6 && f.read_calls == 0 && f.remove_calls == 1);

    fake g = good(0x56);
    g.handle = (ss_handle){{0, 0}};
    o = ops_for(&g);
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x56) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT);
    assert(ss_tick(&s) == SS_PLATE_INVALID && s.state == SS_FAILED && empty(s.handle));
    assert(g.remove_calls == 0);
    assert(ss_leave(&s) == SS_OK && s.state == SS_OFF);
}

static void test_read_invalid_cleans_up(void)
{
    fake f = good(0x57);
    f.alive = 0;
    ss_ops o = ops_for(&f);
    ss_adapter s;
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x57) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT && s.state == SS_PLATE_CHECK);
    assert(ss_tick(&s) == SS_WAIT && s.state == SS_CLEANUP);
    assert(s.last == SS_PLATE_INVALID && same(s.handle, f.handle));
    assert(ss_tick(&s) == SS_PLATE_INVALID && s.state == SS_FAILED);
    assert(f.remove_calls == 1 && empty(s.handle));
    assert(ss_leave(&s) == SS_OK && s.state == SS_OFF);
}

static void test_read_timeout_cleans_up_and_stays_failed(void)
{
    fake f = good(0x66);
    f.read_rc = 0;
    ss_ops o = ops_for(&f);
    ss_adapter s;
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x66) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT);
    for (unsigned i = 0; i < SS_TIMEOUT_TICKS; ++i) assert(ss_tick(&s) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT && s.state == SS_CLEANUP);
    assert(ss_tick(&s) == SS_TIMEOUT && s.state == SS_FAILED);
    assert(f.remove_calls == 1 && empty(s.handle));
    assert(ss_board_request(&s, 0x66) == SS_BUSY);
    assert(ss_leave(&s) == SS_OK && s.state == SS_OFF);
}

static void test_cleanup_retry_and_quarantine(void)
{
    fake f = good(0x77);
    ss_ops o = ops_for(&f);
    ss_adapter s;
    ss_init(&s, &o);
    ss_set_enabled(&s, true);
    assert(ss_board_request(&s, 0x77) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT);
    assert(ss_tick(&s) == SS_WAIT);
    assert(ss_tick(&s) == SS_OK);
    f.remove_fail_once = 1;
    assert(ss_leave(&s) == SS_WAIT);
    assert(ss_tick(&s) == SS_UNAVAILABLE && s.state == SS_FAILED && same(s.handle, f.handle));
    assert(ss_board_request(&s, 0x77) == SS_BUSY);
    assert(ss_leave(&s) == SS_WAIT && s.state == SS_CLEANUP);
    assert(ss_tick(&s) == SS_UNAVAILABLE && s.state == SS_FAILED && empty(s.handle));
    assert(f.remove_calls == 2);
    assert(ss_tick(&s) == SS_UNAVAILABLE && s.state == SS_FAILED);
    assert(ss_leave(&s) == SS_OK && s.state == SS_OFF);
}

int main(void)
{
    test_disabled_and_missing_ops();
    test_probe_and_unsafe();
    test_probe_timeout();
    test_board_and_leave();
    test_leave_before_handle_and_bad_handle();
    test_read_invalid_cleans_up();
    test_read_timeout_cleans_up_and_stays_failed();
    test_cleanup_retry_and_quarantine();
    puts("PASS ship_stationary host fake");
    return 0;
}
