#include "ship_stationary_game.h"
#include "fx.h"
#include "spooner_effects.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define TOKEN1 UINT64_C(0x53545031)
#define TOKEN2 UINT64_C(0x53545032)
#define PLATE_MODEL UINT64_C(0xdf8cca00be5bd741)
#define WRONG_MODEL UINT64_C(0x1111222233334444)

static int have_player, have_coords, have_heading, have_water, have_los;
static float px = -2352.0f, py = -5528.0f, pz = 6.4f, ph = 0.0f, water = 0.13f, lz = 0.0f;
static int los_hit, los_done;
static int player_calls, coords_calls, heading_calls, water_calls, los_calls;

static const ss_handle PLATE = {{0xaaa0, 0xbbb0}};
static int plate_exists, plate_model_ok = 1;
static int task_ok = 1, spawn_request_calls;
static int remove_calls, remove_fail_once;
static unsigned char task_buf[0x40] __attribute__((aligned(8)));

static int same_handle(FxEntity e, ss_handle h)
{
    return e.slot[0] == h.slot[0] && e.slot[1] == h.slot[1];
}

uint64_t fx_float(float v)
{
    uint32_t u;
    memcpy(&u, &v, 4);
    return u;
}

uint64_t fx_xy(float x, float y)
{
    float f[2] = {x, y};
    uint64_t v;
    memcpy(&v, f, 8);
    return v;
}

int fx_player(FxEntity *out)
{
    player_calls++;
    if (!have_player) return 0;
    out->slot[0] = 11; out->slot[1] = 22;
    return 1;
}

int fx_coords(FxEntity e, FxVec3 *out)
{
    coords_calls++;
    assert(e.slot[0] == 11 && e.slot[1] == 22);
    if (!have_coords) return 0;
    out->x = px; out->y = py; out->z = pz;
    return 1;
}

int fx_heading(FxEntity e, float *out)
{
    heading_calls++;
    assert(e.slot[0] == 11 && e.slot[1] == 22);
    if (!have_heading) return 0;
    *out = ph;
    return 1;
}

int fx_water_height(float x, float y, float z, float *out)
{
    water_calls++;
    assert(x == 1500.0f && y == -2600.0f && z == 10.0f);
    if (!have_water) return 0;
    *out = water;
    return 1;
}

int fx_los(float ax, float ay, float az, float bx, float by, float bz,
           const uint64_t *ignore, uint32_t flags, FxLos *out)
{
    los_calls++;
    assert(ax == 1500.0f && ay == -2600.0f && az == 20.0f);
    assert(bx == 1500.0f && by == -2600.0f && bz == 0.0f);
    assert(ignore == NULL && flags == 0x1ffu);
    if (!have_los) return 0;
    out->hit = los_hit;
    out->x = los_hit ? 1500.0f : 0.0f;
    out->y = los_hit ? -2600.0f : 0.0f;
    out->z = los_hit ? lz : 0.0f;
    return los_done;
}

int fx_exists(FxEntity e)
{
    return same_handle(e, PLATE) && plate_exists;
}

uint64_t fx_model(FxEntity e)
{
    if (!same_handle(e, PLATE) || !plate_exists) return 0;
    return plate_model_ok ? PLATE_MODEL : WRONG_MODEL;
}

int spooner_effects_remove_object(FxEntity e)
{
    if (!same_handle(e, PLATE) || !plate_exists || !plate_model_ok) return 0;
    remove_calls++;
    if (remove_fail_once) { remove_fail_once = 0; return 0; }
    plate_exists = 0;
    return 1;
}

void fx_native(uintptr_t handler, const uint64_t *args, int slots, uint64_t out[4])
{
    spawn_request_calls++;
    assert(handler == UINT64_C(0x7018150) && slots == 11 && args != NULL);
    assert(args[0] == PLATE_MODEL);
    assert(args[1] == fx_xy(1500.0f, -2600.0f));
    assert(args[2] == fx_float(28.0f));
    assert(args[3] == 0 && args[4] == 1 && args[5] == 0 && args[6] == 0);
    assert(args[7] == 0 && args[8] == 0 && args[9] == 0);
    assert(args[10] == 0);
    memset(task_buf, 0, sizeof task_buf);
    task_buf[0x12] = 2; /* async task pending */
    if (out) {
        out[0] = task_ok ? (uint64_t)(uintptr_t)task_buf : 0;
        out[1] = out[2] = out[3] = 0;
    }
}

uint32_t fx_read32(uintptr_t addr)
{
    assert(addr >= (uintptr_t)task_buf && addr + 4 <= (uintptr_t)task_buf + sizeof task_buf);
    unsigned off = (unsigned)(addr - (uintptr_t)task_buf);
    uint32_t v;
    memcpy(&v, task_buf + off, 4);
    return v;
}

uint64_t fx_read64(uintptr_t addr)
{
    assert(addr >= (uintptr_t)task_buf && addr + 8 <= (uintptr_t)task_buf + sizeof task_buf);
    unsigned off = (unsigned)(addr - (uintptr_t)task_buf);
    uint64_t v;
    memcpy(&v, task_buf + off, 8);
    return v;
}

static void finish_spawn(int exists, int model_ok)
{
    task_buf[0x12] = 5; /* completed */
    memcpy(task_buf + 0x28, &PLATE.slot[0], 8);
    memcpy(task_buf + 0x30, &PLATE.slot[1], 8);
    plate_exists = exists;
    plate_model_ok = model_ok;
}

static void reset_all(void)
{
    have_player = have_coords = have_heading = have_water = have_los = 1;
    px = -2352.0f; py = -5528.0f; pz = 6.4f; ph = 0.0f; water = 0.13f;
    los_hit = 0; los_done = 1; lz = 0.0f;
    player_calls = coords_calls = heading_calls = water_calls = los_calls = 0;
    plate_exists = 0; plate_model_ok = 1;
    task_ok = 1; spawn_request_calls = 0;
    remove_calls = 0; remove_fail_once = 0;
    memset(task_buf, 0, sizeof task_buf);
}

static ss_adapter make_adapter(ss_ops *ops)
{
    ss_adapter a;
    ship_stationary_game_ops(ops);
    ss_init(&a, ops);
    ss_set_enabled(&a, true);
    return a;
}

static ss_result run_to_wait(ss_adapter *a)
{
    ss_result r = ss_board_request(a, TOKEN1);
    for (int i = 0; i < 2 && r == SS_WAIT; ++i) r = ss_tick(a);
    return r;
}

static ss_result step(ss_adapter *a)
{
    return ss_tick(a);
}

static void test_probe(void)
{
    reset_all();
    ss_ops ops;
    ss_adapter a = make_adapter(&ops);
    assert(ops.probe && ops.spawn_plate && ops.read_plate && ops.remove_plate);
    assert(run_to_wait(&a) == SS_WAIT && a.state == SS_PLATE_WAIT);
    assert(!ss_aboard(&a));
    assert(a.reading.player_valid && a.reading.heading_valid && a.reading.water_valid);
    assert(a.reading.water_ok && a.reading.los_valid && a.reading.los_ok && !a.reading.los_hit);
    assert(player_calls == 1 && coords_calls == 1 && heading_calls == 1);
    assert(water_calls == 1 && los_calls == 1);
    assert(ss_board_request(&a, TOKEN2) == SS_BUSY);
    finish_spawn(1, 1);
    assert(ss_leave(&a) == SS_WAIT);
    assert(step(&a) == SS_WAIT);   /* requested object first reaches a handle */
    assert(step(&a) == SS_OK);     /* then cleanup completes */
    assert(a.state == SS_OFF);

    reset_all(); have_player = 0;
    a = make_adapter(&ops);
    assert(ss_board_request(&a, TOKEN1) == SS_WAIT);
    assert(step(&a) == SS_NOT_SAFE && coords_calls == 0);
    assert(ss_leave(&a) == SS_OK);

    reset_all(); have_heading = 0;
    a = make_adapter(&ops);
    assert(ss_board_request(&a, TOKEN1) == SS_WAIT);
    assert(step(&a) == SS_NOT_SAFE && !a.reading.heading_valid);
    assert(ss_leave(&a) == SS_OK);

    reset_all(); los_done = 0;
    a = make_adapter(&ops);
    assert(ss_board_request(&a, TOKEN1) == SS_WAIT);
    assert(step(&a) == SS_NOT_SAFE && !a.reading.los_valid);
    assert(ss_leave(&a) == SS_OK);
}

static void test_full_board_and_leave(void)
{
    reset_all();
    ss_ops ops;
    ss_adapter a = make_adapter(&ops);
    assert(ss_board_request(&a, TOKEN1) == SS_WAIT);
    assert(step(&a) == SS_WAIT && a.state == SS_PLATE_WAIT);
    assert(step(&a) == SS_WAIT && spawn_request_calls == 1);
    assert(step(&a) == SS_WAIT && spawn_request_calls == 1);
    finish_spawn(1, 1);
    assert(step(&a) == SS_WAIT && a.state == SS_PLATE_CHECK && spawn_request_calls == 1);
    assert(step(&a) == SS_OK && a.state == SS_PLATE_ON);
    assert(ss_aboard(&a) && a.handle.slot[0] == PLATE.slot[0] && a.handle.slot[1] == PLATE.slot[1]);
    assert(remove_calls == 0 && plate_exists);
    assert(step(&a) == SS_OK);
    assert(ss_leave(&a) == SS_WAIT && a.state == SS_CLEANUP);
    assert(!ss_aboard(&a) && remove_calls == 0);
    assert(step(&a) == SS_OK && a.state == SS_OFF && remove_calls == 1 && !plate_exists);
    assert((a.handle.slot[0] | a.handle.slot[1]) == 0);
}

static void test_spawn_wrong_model_not_touched(void)
{
    reset_all();
    ss_ops ops;
    ss_adapter a = make_adapter(&ops);
    assert(ss_board_request(&a, TOKEN1) == SS_WAIT);
    assert(step(&a) == SS_WAIT);
    assert(step(&a) == SS_WAIT && spawn_request_calls == 1);
    finish_spawn(1, 0); /* completed object is not our plate */
    assert(step(&a) == SS_UNAVAILABLE && a.state == SS_FAILED);
    assert((a.handle.slot[0] | a.handle.slot[1]) == 0);
    assert(remove_calls == 0 && plate_exists);
    assert(ss_leave(&a) == SS_OK && a.state == SS_OFF);
}

static void test_foreign_model_quarantine(void)
{
    reset_all();
    ss_ops ops;
    ss_adapter a = make_adapter(&ops);
    assert(ss_board_request(&a, TOKEN1) == SS_WAIT);
    assert(step(&a) == SS_WAIT);
    assert(step(&a) == SS_WAIT);
    finish_spawn(1, 1);
    assert(step(&a) == SS_WAIT);
    assert(step(&a) == SS_OK && ss_aboard(&a));
    plate_model_ok = 0; /* model somehow changes under our handle */
    assert(ss_leave(&a) == SS_WAIT);
    for (int i = 0; i < 5; ++i) assert(step(&a) == SS_WAIT);
    assert(a.state == SS_CLEANUP && remove_calls == 0 && plate_exists);
    for (unsigned i = 5; i < SS_TIMEOUT_TICKS; ++i) assert(step(&a) == SS_WAIT);
    assert(step(&a) == SS_TIMEOUT && a.state == SS_FAILED);
    assert(a.handle.slot[0] == PLATE.slot[0] && a.handle.slot[1] == PLATE.slot[1]);
    assert(ss_board_request(&a, TOKEN2) == SS_BUSY);
    plate_model_ok = 1;
    assert(ss_leave(&a) == SS_WAIT && a.state == SS_CLEANUP);
    assert(step(&a) == SS_TIMEOUT && a.state == SS_FAILED && remove_calls == 1 && !plate_exists);
    assert((a.handle.slot[0] | a.handle.slot[1]) == 0);
    assert(ss_leave(&a) == SS_OK && a.state == SS_OFF);
}

static void test_already_gone_is_idempotent(void)
{
    reset_all();
    ss_ops ops;
    ss_adapter a = make_adapter(&ops);
    assert(ss_board_request(&a, TOKEN1) == SS_WAIT);
    assert(step(&a) == SS_WAIT);
    assert(step(&a) == SS_WAIT);
    finish_spawn(1, 1);
    assert(step(&a) == SS_WAIT);
    assert(step(&a) == SS_OK);
    plate_exists = 0; /* removed by the game or another page */
    assert(ss_leave(&a) == SS_WAIT);
    assert(step(&a) == SS_OK && a.state == SS_OFF && remove_calls == 0);
}

static void test_create_failure(void)
{
    reset_all();
    task_ok = 0;
    ss_ops ops;
    ss_adapter a = make_adapter(&ops);
    assert(ss_board_request(&a, TOKEN1) == SS_WAIT);
    assert(step(&a) == SS_WAIT);
    assert(step(&a) == SS_UNAVAILABLE && a.state == SS_FAILED);
    assert(spawn_request_calls == 1 && remove_calls == 0 && !plate_exists);
    assert((a.handle.slot[0] | a.handle.slot[1]) == 0);
    assert(ss_leave(&a) == SS_OK && a.state == SS_OFF);
}

int main(void)
{
#if !defined(SS_HOST_PLATE_FAKE) || defined(OL_VISE)
    reset_all();
    ss_ops ops;
    ss_adapter a = make_adapter(&ops);
    assert(ops.probe && !ops.spawn_plate && !ops.read_plate && !ops.remove_plate);
    assert(ss_board_request(&a, 0x504c4154u) == SS_UNAVAILABLE);
    assert(ss_tick(&a) == SS_OK && a.state == SS_OFF);
    assert(spawn_request_calls == 0 && remove_calls == 0 && player_calls == 0);
    puts("PASS no maker: plate hooks unavailable, no dispatch");
    return 0;
#endif
    test_probe();
    test_full_board_and_leave();
    test_spawn_wrong_model_not_touched();
    test_foreign_model_quarantine();
    test_already_gone_is_idempotent();
    test_create_failure();
    puts("PASS ship_stationary game probe and plate fake");
    return 0;
}
