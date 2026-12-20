#include "deck_plugin.h"
#include "ps5_vise_host.h"
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
static unsigned cases, checks, failed;
static const char *failure;
#define CHECK(expr) do { ++checks; if (!(expr) && !failure) failure = #expr; } while (0)
#define RUN(test) run(#test, test)

static void run(const char *name, void (*test)(void))
{
    ++cases;
    failure = NULL;
    test();
    if (failure) {
        ++failed;
        printf("[FAIL] %s: %s\n", name, failure);
    } else {
        printf("[PASS] %s\n", name);
    }
}

static int near(double a, double b)
{
    return a - b < 0.000002 && b - a < 0.000002;
}

static void grid_edges(void)
{
    static const uint32_t words[] = {1, 0, 0, 0x80000000u, 1, 0, 0, 2, 0};
    deck_grid_t g = {words, 3, 34, 3, -318, -32};
    CHECK(deck_grid_cell_valid(&g, 0, 0));
    CHECK(deck_grid_valid(&g, -159, -16));
    CHECK(deck_grid_cell_valid(&g, 2, 33));
    CHECK(deck_grid_valid(&g, -158, 0.5f));
    CHECK(deck_grid_valid(&g, -158.5f, -0.5f));
    CHECK(deck_grid_valid(&g, -158.5f, 0));
    CHECK(!deck_grid_cell_valid(&g, 3, 0));
    CHECK(!deck_grid_cell_valid(&g, 0, 34));
    CHECK(!deck_grid_valid(&g, -159.25f, -16));
    CHECK(!deck_grid_valid(&g, -159, -16.25f));
    CHECK(!deck_grid_valid(&g, -157.5f, 0.5f));
    CHECK(!deck_grid_valid(&g, -158, 0.75f));
    g.words_per_row = 1;
    CHECK(!deck_grid_cell_valid(&g, 0, 0));
}

static void grid_bounds(void)
{
    /* Both the padding bit and the spare row would look walkable. */
    static const uint32_t words[] = {3, 1};
    deck_grid_t g = {words, 1, 1, 1, 0, 0};
    CHECK(deck_grid_cell_valid(&g, 0, 0));
    CHECK(!deck_grid_cell_valid(&g, g.rows, 0));
    CHECK(!deck_grid_cell_valid(&g, 0, g.bits));
    CHECK(!deck_grid_valid(&g, 0.5f, 0));
    CHECK(!deck_grid_valid(&g, 0, 0.5f));
    /* A half-metre index of 2^32 must not wrap to cell zero. */
    CHECK(!deck_grid_valid(&g, 0x1p31f, 0));
    CHECK(!deck_grid_valid(&g, 0, -0x1p31f));
    CHECK(!deck_grid_valid(&g, 0x1p32f, 0));
    CHECK(deck_constrain(&g, -FLT_MAX, 0, 0, 0).reason == DECK_START_INVALID);
    CHECK(!strcmp(deck_reason_name((deck_reason_t)(DECK_STOPPED + 1)), "UNKNOWN"));

    /* Validate dimensions only. The negative start never indexes the table. */
    g.words_per_row = UINT32_MAX;
    g.rows = (uint32_t)(SIZE_MAX / sizeof(uint32_t) / g.words_per_row);
    if (g.rows) {
        CHECK(deck_constrain(&g, -1, 0, 0, 0).reason == DECK_START_INVALID);
        ++g.rows;
        CHECK(deck_constrain(&g, -1, 0, 0, 0).reason == DECK_BAD_INPUT);
    }
}

static void grid_rounding(void)
{
    static const uint32_t words[] = {1, 2, 4, 8, 16};
    deck_grid_t g = {words, 5, 5, 1, -2, -2};
    CHECK(deck_grid_valid(&g, -0.25f, -0.5f));
    CHECK(deck_grid_valid(&g, -1, -0.75f));
    CHECK(deck_grid_valid(&g, 0.25f, 0.5f));
    CHECK(deck_grid_valid(&g, 1, 0.75f));
    CHECK(!deck_grid_valid(&g, -0.25f, 0));
    CHECK(deck_grid_valid(&g, 0x1.fffffep-3f, 0));
    CHECK(deck_grid_valid(&g, 0, -0x1.fffffep-3f));
}

static void grid_bad_input(void)
{
    const deck_grid_t *g = deck_window_grid();
    const float bad[] = {NAN, INFINITY, -INFINITY, 1e30f, -1e30f, FLT_MAX};
    for (size_t i = 0; i < COUNT(bad); ++i) {
        CHECK(!deck_grid_valid(g, bad[i], 0));
        CHECK(!deck_grid_valid(g, 0, bad[i]));
    }
    CHECK(!deck_grid_valid(NULL, 0, 0));
    CHECK(!deck_grid_cell_valid(NULL, 0, 0));
}

#include "dek14_walkmap_expect.inc"

typedef struct { double f, r; } local_point_t;

static local_point_t measured(size_t i)
{
    return (local_point_t){world_xyz[i][1] - origin_y, world_xyz[i][0] - origin_x};
}

static void measured_points(void)
{
    const deck_grid_t *g = deck_window_grid();
    unsigned inside = 0;
    CHECK(COUNT(world_xyz) == 54);
    for (size_t i = 0; i < COUNT(world_xyz); ++i) {
        local_point_t p = measured(i);
        double f = round(2 * p.f), r = round(2 * p.r);
        if (f >= forward_min_h && f <= forward_max_h &&
            r >= right_min_h && r <= right_max_h) ++inside;
        CHECK(deck_grid_valid(g, (float)p.f, (float)p.r));
    }
    CHECK(inside == 54);
}

static void measured_segments(void)
{
    const deck_grid_t *g = deck_window_grid();
    for (size_t i = 1; i < COUNT(world_xyz); ++i) {
        local_point_t a = measured(i - 1), b = measured(i);
        for (int j = 1; j <= 8; ++j) {
            double t = j / 9.0;
            CHECK(deck_grid_valid(g, (float)(a.f + t * (b.f - a.f)),
                                     (float)(a.r + t * (b.r - a.r))));
        }
    }
}

/* Minimize squared point-to-box distance along a + t*(b-a). Between
 * crossings of the four face lines it is quadratic. In a corner region
 * the stationary point projects onto that corner. In a side strip the
 * minimum occurs at a boundary, and inside the box it is always zero. */
static double segment_distance2(local_point_t a, local_point_t b, double f, double r)
{
    double df = b.f - a.f, dr = b.r - a.r, length2 = df*df + dr*dr;
    double candidates[10] = {0, 1};
    size_t n = 2;
    for (int i = -1; i <= 1; i += 2) {
        double u = f + i * 0.25 - a.f, v = r + i * 0.25 - a.r;
        if (df) candidates[n++] = u / df;
        if (dr) candidates[n++] = v / dr;
        if (length2) {
            for (int j = -1; j <= 1; j += 2)
                candidates[n++] = (u * df + (r + j * 0.25 - a.r) * dr) / length2;
        }
    }
    double best = DBL_MAX;
    for (size_t i = 0; i < n; ++i) {
        double t = candidates[i];
        if (t < 0 || t > 1) continue;
        double x = fmax(0, fabs(a.f + t * df - f) - 0.25);
        double y = fmax(0, fabs(a.r + t * dr - r) - 0.25);
        best = fmin(best, x*x + y*y);
    }
    return best;
}

static void measured_cells(void)
{
    const deck_grid_t *g = deck_window_grid();
    unsigned skipped = 0, trail = 0;
    for (int f = forward_min_h; f <= forward_max_h; ++f) {
        for (int r = right_min_h; r <= right_max_h; ++r) {
            double best = DBL_MAX;
            for (size_t i = 1; i < COUNT(world_xyz); ++i)
                best = fmin(best, segment_distance2(measured(i-1), measured(i), f*0.5, r*0.5));
            double d = sqrt(best);
            if (d < 1e-10) ++trail;
            if (fabs(d - tolerance_m) < 1e-6) {
                ++skipped;
                /* The first door is exactly 16 cm east and 12 cm south of
                 * this corner. Check the inclusive tie in integer cm. */
                CHECK(f == -14 && r == -8);
                long dx = lround((door_xy[0][0] - origin_x) * 100) - (50*r + 25);
                long dy = lround((door_xy[0][1] - origin_y) * 100) - (50*f - 25);
                long tau = lround(tolerance_m * 100);
                CHECK(dx == 16 && dy == -12 && dx*dx + dy*dy == tau*tau);
                CHECK(deck_grid_cell_valid(g, f - forward_min_h, r - right_min_h));
                CHECK(deck_grid_valid(g, f * 0.5f, r * 0.5f));
                continue;
            }
            int expected = d <= tolerance_m;
            CHECK(deck_grid_cell_valid(g, f - forward_min_h, r - right_min_h) == expected);
            CHECK(deck_grid_valid(g, f * 0.5f, r * 0.5f) == expected);
        }
    }
    printf("Measured map: %u skipped near tolerance (checked separately), %u trail cells\n",
           skipped, trail);
    CHECK(skipped == 1);
    CHECK(trail == trail_cells);
}

static void measured_window(void)
{
    const deck_grid_t *g = deck_window_grid();
    CHECK(origin_x == 252.5 && origin_y == -265.0 && tolerance_m == 0.20);
    CHECK(forward_min_h == -24 && forward_max_h == 24);
    CHECK(right_min_h == -20 && right_max_h == 20);
    CHECK(g->rows == 49 && g->bits == 41 && g->words_per_row == 2);
    CHECK(g->first_row_h == forward_min_h && g->right_bit0_h == right_min_h);
    if (failure) return;

    unsigned count = 0;
    for (uint32_t row = 0; row < g->rows; ++row) {
        const uint32_t *words = g->words + row * g->words_per_row;
        CHECK((words[1] >> 9) == 0);
        for (uint32_t j = 0; j < g->words_per_row; ++j)
            for (uint32_t word = words[j]; word; word &= word - 1) ++count;
    }
    CHECK(count == walkable_cells);
    /* At both outer ties rounding selects the first out-of-window cell. */
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int r = right_min_h; r <= right_max_h; ++r) {
            CHECK(!deck_grid_valid(g, sign * 12.25f, r * 0.5f));
            CHECK(!deck_grid_valid(g, sign * 12.50f, r * 0.5f));
        }
        for (int f = forward_min_h; f <= forward_max_h; ++f) {
            CHECK(!deck_grid_valid(g, f * 0.5f, sign * 10.25f));
            CHECK(!deck_grid_valid(g, f * 0.5f, sign * 10.50f));
        }
    }
}

static const uint32_t corridors[] = {27, 27, 27, 27, 27, 27, 27};
static const deck_grid_t rooms = {corridors, 7, 5, 1, 0, 0};

static void free_move(void)
{
    deck_move_t m = deck_constrain(&rooms, 1, 0, 1, 0.5f);
    CHECK(m.reason == DECK_OK && m.steps == 6);
    CHECK(near(m.fwd, 2) && near(m.right, 0.5));
    CHECK(near(m.dfwd, 1) && near(m.dright, 0.5));
    m = deck_constrain(&rooms, 1, 0, 0, 0);
    CHECK(m.steps == 0 && m.reason == DECK_OK);
}

static void wall_slide(void)
{
    deck_move_t m = deck_constrain(&rooms, 0, 0.5f, 1.5f, 1);
    CHECK(m.reason == DECK_LIMITED && m.steps == 8);
    CHECK(near(m.dfwd, 1.5) && near(m.dright, 0.125));
    CHECK(near(m.right, 0.625));
}

static void adjacent_corridor(void)
{
    CHECK(deck_grid_valid(&rooms, 1, 1.5f));
    deck_move_t m = deck_constrain(&rooms, 1, 0.5f, 0, 1);
    CHECK(m.reason == DECK_BLOCKED && m.steps == 2);
    CHECK(m.right > 0.5f && m.right < 0.75f);
    m = deck_constrain(&rooms, 1, 0.74f, 0, 0.1f);
    CHECK(m.reason == DECK_BLOCKED && m.dright == 0 && m.steps == 1);
}

static void no_corner_cut(void)
{
    uint32_t bits[] = {1, 2};
    deck_grid_t g = {bits, 2, 2, 1, 0, 0};
    deck_move_t m = deck_constrain(&g, 0.2f, 0.2f, 0.1f, 0.1f);
    CHECK(m.reason == DECK_BLOCKED && m.dfwd == 0 && m.dright == 0);
    bits[0] = 3;
    m = deck_constrain(&g, 0.2f, 0.2f, 0.1f, 0.1f);
    CHECK(m.dfwd == 0 && near(m.dright, 0.1));
    bits[0] = 1;
    bits[1] = 3;
    m = deck_constrain(&g, 0.2f, 0.2f, 0.1f, 0.1f);
    CHECK(near(m.dfwd, 0.1) && m.dright == 0);
    bits[0] = 3;
    bits[1] = 1;
    m = deck_constrain(&g, 0.2f, 0.2f, 0.1f, 0.1f);
    CHECK(near(m.dfwd, 0.1) && m.dright == 0);
    m = deck_constrain(&g, 0.2f, 0.2f, 0.1f, 0.15f);
    CHECK(m.dfwd == 0 && near(m.dright, 0.15));
}

static void constrain_invalid(void)
{
    deck_move_t m = deck_constrain(&rooms, 1, 1, 0, 1);
    CHECK(m.reason == DECK_START_INVALID && m.steps == 0 && m.right == 1);
    CHECK(deck_constrain(NULL, 0, 0, 0, 1).reason == DECK_BAD_INPUT);
    CHECK(deck_constrain(&rooms, 0, NAN, 0, 1).reason == DECK_BAD_INPUT);
    CHECK(deck_constrain(&rooms, 0, 0, NAN, 1).reason == DECK_BAD_INPUT);
    CHECK(deck_constrain(&rooms, 0, 0, 0, INFINITY).reason == DECK_BAD_INPUT);
    CHECK(!strcmp(deck_reason_name(m.reason), "START_INVALID"));
}

static void stride_cap(void)
{
    uint32_t bits[] = {UINT32_MAX, UINT32_MAX};
    deck_grid_t g = {bits, 1, 64, 2, 0, 0};
    deck_move_t m = deck_constrain(&g, 0, 0, 0, 20);
    CHECK(m.reason == DECK_LIMITED && m.steps == 64);
    CHECK(near(m.dright, 64.0 * 20 / 106));
    m = deck_constrain(&g, 0, 0, 0, FLT_MAX);
    CHECK(m.reason == DECK_LIMITED && m.steps == 64 && near(m.right, 12.16));
}

static void exact_stride_cap(void)
{
    static const uint32_t words[] = {UINT32_MAX};
    deck_grid_t g = {words, 1, 32, 1, 0, 0};
    /* Scaling the float stride by a power of two gives an exact quotient. */
    const float cap = 64 * 0.19f;
    deck_move_t m = deck_constrain(&g, 0, 0, 0, cap);
    CHECK(m.reason == DECK_OK && m.steps == 64 && m.dright == cap);
    const float over = cap + 0x1p-20f;
    m = deck_constrain(&g, 0, 0, 0, over);
    CHECK(m.reason == DECK_LIMITED && m.steps == 64);
    CHECK(m.dright == (float)(64.0 * over / 65.0));
}

static void half_metre_stride(void)
{
    /* At 2^22 the next float is exactly one half-metre cell away. */
    static const uint32_t words[] = {3, 3};
    deck_grid_t g = {words, 2, 2, 1, 1 << 23, 1 << 23};
    deck_move_t m = deck_constrain(&g, 0x1p22f, 0x1p22f, 0.5f, 0.5f);
    CHECK(m.reason == DECK_OK && m.steps == 3);
    CHECK(m.dfwd == 0.5f && m.dright == 0.5f);
}

static void measured_replay(void)
{
    const deck_grid_t *g = deck_window_grid();
    local_point_t start = measured(0);
    float f = (float)start.f, r = (float)start.r;
    for (size_t i = 1; i < COUNT(world_xyz); ++i) {
        local_point_t a = measured(i-1), b = measured(i);
        float df = (float)(b.f - a.f), dr = (float)(b.r - a.r);
        deck_move_t single = deck_constrain(g, (float)a.f, (float)a.r, df, dr);
        CHECK(single.reason == DECK_OK);
        CHECK(hypot(single.fwd - b.f, single.right - b.r) <= 1e-3);
        deck_move_t chained = deck_constrain(g, f, r, df, dr);
        f = chained.fwd;
        r = chained.right;
        CHECK(chained.reason == DECK_OK);
        CHECK(hypot(f - b.f, r - b.r) <= 1e-3);
    }
}

static void check_obstruction(local_point_t start, double df, double dr, double metres)
{
    const deck_grid_t *g = deck_window_grid();
    double length = hypot(df, dr);
    CHECK(length > 0);
    if (!length) return;
    float f = (float)start.f, r = (float)start.r;
    float request_f = (float)(metres * df / length), request_r = (float)(metres * dr / length);
    deck_move_t m = deck_constrain(g, f, r, request_f, request_r);
    CHECK(m.reason == DECK_BLOCKED || m.reason == DECK_LIMITED);
    CHECK(deck_grid_valid(g, m.fwd, m.right));
    /* Probe intermediate destinations too, using the same stride as the full request. */
    int steps = (int)ceil(fmax(fabs(request_f), fabs(request_r)) / 0.19f);
    for (int i = 1; i < steps; ++i) {
        double t = (double)i / steps;
        m = deck_constrain(g, f, r, (float)(request_f * t), (float)(request_r * t));
        CHECK(deck_grid_valid(g, m.fwd, m.right));
    }
}

static void measured_obstructions(void)
{
    local_point_t a = measured(1), b = measured(2);
    local_point_t mid = {(a.f + b.f) / 2, (a.r + b.r) / 2};
    check_obstruction(mid, b.r - a.r, a.f - b.f, 2.0);
    CHECK(COUNT(door_xy) == 3);
    for (size_t j = 0; j < COUNT(door_xy); ++j) {
        /* Use the first arrival so a duplicate endpoint cannot erase the approach. */
        size_t i = 1;
        while (i < COUNT(world_xyz) &&
               (world_xyz[i][0] != door_xy[j][0] || world_xyz[i][1] != door_xy[j][1])) ++i;
        CHECK(i < COUNT(world_xyz));
        if (i == COUNT(world_xyz)) continue;
        a = measured(i-1);
        b = measured(i);
        check_obstruction(b, b.f - a.f, b.r - a.r, 1.5);
    }
    const deck_grid_t *g = deck_window_grid();
    CHECK(!deck_grid_valid(g, -12, -10));
    CHECK(deck_constrain(g, -12, -10, 1, 0).reason == DECK_START_INVALID);
}

static const deck_motion_params_t straight = {0, 0, 1, 0, 1, 1};

static void constant_speed(void)
{
    deck_motion_t m = {0};
    deck_step_t out;
    deck_motion_params_t p = {2, -3, 3, -4, 2, 1};
    CHECK(deck_motion_start(&m, &p, 75));
    CHECK(m.x == 2 && m.y == -3 && m.last_ms == 75 && m.active);
    for (unsigned i = 1; i <= 50; ++i) {
        deck_motion_step(&m, 75 + i * 20, &out);
        CHECK(!out.clamped && near(out.dx, 0.024) && near(out.dy, -0.032));
    }
    CHECK(out.reason == DECK_DURATION_DONE && !m.active);
    CHECK(near(m.x, 3.2) && near(m.y, -4.6));
    CHECK(near(out.total_x, 1.2) && near(out.total_y, -1.6));
    CHECK(near(deck_motion_avg_speed(&m), 2));
}

static void weighted_speed(void)
{
    deck_twavg_t a = {0};
    CHECK(deck_twavg_get(&a) == 0);
    deck_twavg_add(&a, 1, 0.2);
    deck_twavg_add(&a, 0.5, 0.6);
    deck_twavg_add(&a, 8, 0);
    CHECK(near(deck_twavg_get(&a), 0.625));
    CHECK(!near(deck_twavg_get(&a), 0.75));
    deck_motion_t m = {0};
    deck_step_t out;
    CHECK(deck_motion_start(&m, &straight, 0));
    for (unsigned t = 50; t <= 200; t += 50) deck_motion_step(&m, t, &out);
    CHECK(near(out.total_x, 0.2));
    CHECK(deck_motion_set_speed(&m, 0.5f));
    for (unsigned t = 300; t <= 800; t += 100) deck_motion_step(&m, t, &out);
    CHECK(near(out.total_x, 0.5) && near(out.remaining, 0.2));
    CHECK(near(deck_motion_avg_speed(&m), 0.625));
    CHECK(!near(deck_motion_avg_speed(&m), 0.75));
}

static void weighted_boundaries(void)
{
    static const double invalid[] = {NAN, INFINITY, -INFINITY};
    deck_twavg_t a = {6, 2};
    deck_twavg_add(NULL, 1, 1);
    CHECK(deck_twavg_get(NULL) == 0);
    for (size_t i = 0; i < COUNT(invalid); ++i) {
        deck_twavg_add(&a, invalid[i], 1);
        CHECK(a.weighted == 6 && a.time == 2);
        deck_twavg_add(&a, 1, invalid[i]);
        CHECK(a.weighted == 6 && a.time == 2);
    }
    deck_twavg_add(&a, 2, -1);
    CHECK(a.weighted == 6 && a.time == 2);
    deck_twavg_add(&a, 2, 0);
    CHECK(a.weighted == 6 && a.time == 2);
    /* Even adding +0 would change a negative zero. */
    a = (deck_twavg_t){-0.0, -0.0};
    deck_twavg_add(&a, 1, 0);
    CHECK(signbit(a.weighted) && signbit(a.time));
    a = (deck_twavg_t){0};
    deck_twavg_add(&a, -DBL_MAX, 1);
    CHECK(a.weighted == -DBL_MAX && a.time == 1);
    deck_twavg_add(&a, DBL_MAX, 1);
    CHECK(a.weighted == 0 && a.time == 2);
    a = (deck_twavg_t){0};
    deck_twavg_add(&a, 1, DBL_MAX);
    CHECK(a.weighted == DBL_MAX && a.time == DBL_MAX);
}

static void motion_boundaries(void)
{
    deck_motion_t m = {0};
    deck_step_t out;
    deck_motion_params_t p = straight;
    p.duration = DBL_MAX;
    CHECK(deck_motion_start(&m, &p, 0) && m.remaining == DBL_MAX);
    CHECK(deck_motion_avg_speed(&m) == 0);
    CHECK(deck_motion_avg_speed(NULL) == 0);
    CHECK(deck_motion_step(NULL, 1, &out) == DECK_BAD_INPUT);
    CHECK(deck_motion_step(&m, 1, NULL) == DECK_BAD_INPUT);
    CHECK(m.last_ms == 0 && m.distance == 0);
    /* Float spacing is 0.125 here, so 5 cm rounds back to the origin. */
    p.x = 0x1p20f;
    CHECK(!deck_motion_start(&m, &p, 0));
    p = (deck_motion_params_t){0, 0x1p20f, 0, 1, 1, 1};
    CHECK(!deck_motion_start(&m, &p, 0));
}

static void clamp_boundary(void)
{
    deck_motion_t m = {0};
    deck_step_t out;
    CHECK(deck_motion_start(&m, &straight, 0));
    CHECK(deck_motion_step(&m, 49, &out) == DECK_OK);
    CHECK(!out.clamped && out.dx == 0.049f);
    /* 50 / 1000 rounds to the same double as the 0.05 limit. */
    CHECK(deck_motion_step(&m, 99, &out) == DECK_OK);
    CHECK(!out.clamped && out.dx == 0.05f);
    CHECK(deck_motion_step(&m, 150, &out) == DECK_OK);
    CHECK(out.clamped && out.dx == 0.05f);
    CHECK(near(out.total_x, 0.149));
}

static void clock_wrap_and_pause(void)
{
    deck_motion_t m = {0};
    deck_step_t out;
    CHECK(deck_motion_start(&m, &straight, UINT32_MAX - 9));
    CHECK(deck_motion_step(&m, 10, &out) == DECK_OK);
    CHECK(near(out.dx, 0.02) && near(out.remaining, 0.98));
    deck_motion_t before = m;
    CHECK(deck_motion_step(&m, 10, &out) == DECK_OK);
    CHECK(out.dx == 0 && out.dy == 0 && near(out.total_x, 0.02));
    CHECK(m.x == before.x && m.last_ms == before.last_ms && m.remaining == before.remaining);
    CHECK(m.elapsed == before.elapsed && m.distance == before.distance && m.active);
}

static void clock_jump(void)
{
    deck_motion_t m = {0};
    deck_step_t out;
    CHECK(deck_motion_start(&m, &straight, 100));
    CHECK(deck_motion_step(&m, 601, &out) == DECK_TIME_JUMP);
    CHECK(!m.active && out.dx == 0 && out.total_x == 0);
    CHECK(deck_motion_step(&m, 610, &out) == DECK_TIME_JUMP && m.x == 0);
    CHECK(deck_motion_start(&m, &straight, 100));
    CHECK(deck_motion_step(&m, 99, &out) == DECK_TIME_JUMP);
    CHECK(!m.active && out.dx == 0 && m.x == 0);
}

static void clamp_and_drop(void)
{
    deck_motion_t m = {0};
    deck_step_t out;
    CHECK(deck_motion_start(&m, &straight, 0));
    CHECK(deck_motion_step(&m, 500, &out) == DECK_OK);
    CHECK(out.clamped && near(out.dx, 0.05) && near(out.remaining, 0.5));
    CHECK(near(deck_motion_avg_speed(&m), 0.1));
    CHECK(deck_motion_step(&m, 510, &out) == DECK_OK);
    CHECK(!out.clamped && near(out.dx, 0.01) && near(out.total_x, 0.06));
    CHECK(near(deck_motion_avg_speed(&m), 0.06 / 0.51));
}

static void partial_duration(void)
{
    deck_motion_t m = {0};
    deck_motion_params_t p = straight;
    p.duration = 0.065;
    deck_step_t out;
    CHECK(deck_motion_start(&m, &p, 10));
    CHECK(deck_motion_step(&m, 60, &out) == DECK_OK);
    CHECK(deck_motion_step(&m, 110, &out) == DECK_DURATION_DONE);
    CHECK(near(out.dx, 0.015) && near(out.total_x, 0.065));
    CHECK(!m.active && out.remaining == 0 && near(m.elapsed, 0.065));
    CHECK(deck_motion_step(&m, 120, &out) == DECK_DURATION_DONE && out.dx == 0);
}

static void millisecond_duration(void)
{
    deck_motion_t m = {0};
    deck_motion_params_t p = straight;
    p.duration = 10;
    deck_step_t out;
    CHECK(deck_motion_start(&m, &p, 0));
    for (unsigned i = 1; i < 1000; ++i) deck_motion_step(&m, i * 10, &out);
    CHECK(m.active && near(out.remaining, 0.01));
    CHECK(deck_motion_step(&m, 10000, &out) == DECK_DURATION_DONE);
    CHECK(!m.active && out.remaining == 0 && near(m.x, 10));
}

static void invalid_motion(void)
{
    deck_motion_t m = {0};
    deck_motion_params_t p = straight;
    CHECK(!deck_motion_start(NULL, &p, 0));
    CHECK(!deck_motion_start(&m, NULL, 0));
    p.dir_x = 0;
    CHECK(!deck_motion_start(&m, &p, 0));
    p.dir_x = INFINITY;
    CHECK(!deck_motion_start(&m, &p, 0));
    p = straight;
    p.x = 1e30f;
    CHECK(!deck_motion_start(&m, &p, 0));
    p = straight;
    p.y = NAN;
    CHECK(!deck_motion_start(&m, &p, 0));
    p = straight;
    p.duration = 0;
    CHECK(!deck_motion_start(&m, &p, 0));
    p.duration = INFINITY;
    CHECK(!deck_motion_start(&m, &p, 0));
    p = straight;
    float bad[] = {-1, 0, 2.001f, NAN, INFINITY};
    for (size_t i = 0; i < COUNT(bad); ++i) {
        p.speed = bad[i];
        CHECK(!deck_motion_start(&m, &p, 0));
        CHECK(!deck_motion_set_speed(&m, bad[i]));
    }
    CHECK(!m.active);
}

static deck_support_t plates(void)
{
    deck_support_t s = {0};
    deck_support_cfg_t cfg = deck_support_defaults(9, 4);
    deck_plate_t a = {7, 1, 1, 2}, b = {42, -20, 0, 2.1f};
    CHECK(deck_support_init(&s, &cfg, &a, &b));
    return s;
}

static void support_forward(void)
{
    deck_support_t s = plates();
    deck_support_out_t out;
    CHECK(deck_support_update(&s, 8.7f, 1, 2, &out) == DECK_IDLE);
    CHECK(!out.place && !out.stop && !s.prepared);
    CHECK(deck_support_update(&s, 8.71f, 1, 2, &out) == DECK_PREPARE);
    CHECK(out.place && out.target.id == 42 && near(out.target.fwd, 8.71));
    CHECK(s.active.id == 7 && s.active.fwd == 1 && s.active.right == 1);
    CHECK(deck_support_update(&s, 9.5f, 1, 2, &out) == DECK_PREPARE);
    CHECK(!out.place && near(s.reserve.fwd, 8.71));
    CHECK(deck_support_update(&s, 9.51f, 1, 2, &out) == DECK_SWAPPED);
    CHECK(!out.place && !out.stop && s.active.id == 42 && s.reserve.id == 7);
    CHECK(near(s.active.fwd, 8.71) && s.reserve.fwd == 1);
    CHECK(deck_support_update(&s, 9.6f, 1, 2, &out) == DECK_IDLE);
    CHECK(deck_support_update(&s, 16.5f, 1, 2, &out) == DECK_PREPARE);
    CHECK(out.place && out.target.id == 7 && near(s.active.fwd, 8.71));
    CHECK(deck_support_update(&s, 17.3f, 1, 2, &out) == DECK_SWAPPED);
    CHECK(s.active.id == 7 && s.reserve.id == 42 && !s.prepared);
}

static void support_lateral(void)
{
    deck_support_t s = plates();
    deck_support_out_t out;
    CHECK(deck_support_update(&s, 8, -2.14f, 2, &out) == DECK_IDLE);
    CHECK(deck_support_update(&s, 1, -2.16f, 2, &out) == DECK_PREPARE);
    CHECK(out.place && out.target.id == 42 && near(out.target.right, -2.16));
    CHECK(deck_support_update(&s, 1, -2.69f, 2, &out) == DECK_PREPARE);
    CHECK(deck_support_update(&s, 1, -2.71f, 2, &out) == DECK_SWAPPED);
    CHECK(s.active.id == 42 && s.reserve.id == 7 && !out.stop);
}

static int same_plate(deck_plate_t a, deck_plate_t b)
{
    return a.id == b.id && a.fwd == b.fwd && a.right == b.right && a.surface_z == b.surface_z;
}

static void support_hold(void)
{
    deck_support_t s = plates(), before = s;
    deck_support_out_t out;
    CHECK(deck_support_update(&s, -8, 1, 2, &out) == DECK_HOLD);
    CHECK(out.stop && !out.place && same_plate(s.reserve, before.reserve));
    CHECK(deck_support_update(&s, -7, 1, 2, &out) == DECK_PREPARE);
    before = s;
    CHECK(deck_support_update(&s, -8, 1, 1.94f, &out) == DECK_HOLD);
    CHECK(out.stop && !out.place && same_plate(s.active, before.active));
    CHECK(same_plate(s.reserve, before.reserve));
    CHECK(deck_support_update(&s, -8, 1, 2.26f, &out) == DECK_HOLD);
    CHECK(deck_support_update(&s, -8, 5.1f, 2.1f, &out) == DECK_HOLD);
    CHECK(deck_support_update(&s, -16.1f, 1, 2.1f, &out) == DECK_HOLD);
    CHECK(same_plate(s.active, before.active) && same_plate(s.reserve, before.reserve));
    CHECK(deck_support_update(&s, -8, 1, 2.24f, &out) == DECK_SWAPPED);
}

static void support_preparation(void)
{
    deck_support_t s = plates();
    deck_support_out_t out;
    CHECK(deck_support_update(&s, 9, 1, 2, &out) == DECK_PREPARE);
    CHECK(deck_support_update(&s, 1, 1, 2, &out) == DECK_IDLE);
    CHECK(!s.prepared);
    /* Still inside the parked reserve footprint, but preparation expired. */
    CHECK(deck_support_update(&s, 10, 1, 2.1f, &out) == DECK_HOLD);
    CHECK(out.stop && !out.place && s.active.id == 7 && s.reserve.id == 42);
    CHECK(deck_support_update(&s, -7, 1, 2, &out) == DECK_PREPARE);
    CHECK(out.place && out.target.fwd == -7 && out.target.id == 42);
    CHECK(deck_support_update(&s, 9, 1, 2, &out) == DECK_PREPARE);
    CHECK(out.place && out.target.fwd == 9 && s.active.fwd == 1);
}

static void support_config_bounds(void)
{
    deck_support_t s = plates();
    deck_plate_t a = s.active, b = s.reserve;
    deck_support_cfg_t cfg = s.cfg;
    cfg.prepare_fwd = 0;
    CHECK(!deck_support_init(&s, &cfg, &a, &b));
    cfg.prepare_fwd = cfg.swap_fwd;
    CHECK(!deck_support_init(&s, &cfg, &a, &b));
    cfg = s.cfg;
    cfg.prepare_right = 0;
    CHECK(!deck_support_init(&s, &cfg, &a, &b));
    cfg.prepare_right = cfg.swap_right;
    CHECK(!deck_support_init(&s, &cfg, &a, &b));
    cfg = s.cfg;
    cfg.half_fwd = 0;
    CHECK(!deck_support_init(&s, &cfg, &a, &b));
    cfg = s.cfg;
    cfg.max_dz = 0;
    CHECK(deck_support_init(&s, &cfg, &a, &b));
    cfg.swap_fwd = cfg.swap_right = cfg.max_dz = FLT_MAX;
    cfg.half_fwd = cfg.half_right = FLT_MAX;
    CHECK(deck_support_init(&s, &cfg, &a, &b));
}

static void support_footprint(void)
{
    deck_support_t s;
    deck_support_out_t out;
    deck_support_cfg_t cfg = deck_support_defaults(1, 2);
    deck_plate_t a = {1, 0, 0, 0}, b = {2, 0, 0, 0};
    cfg.max_dz = 0.125f;
    CHECK(deck_support_init(&s, &cfg, &a, &b));
    CHECK(deck_support_update(&s, 0, NAN, 0, &out) == DECK_HOLD && out.stop);
    CHECK(deck_support_update(&s, 0, 0, INFINITY, &out) == DECK_HOLD && out.stop);
    CHECK(deck_support_update(&s, 8, 0, 0, &out) == DECK_PREPARE);
    CHECK(out.place && out.target.fwd == 8 && out.target.right == 0);
    deck_support_t prepared = s;
    /* One float beyond each face, then exactly on all three boundaries. */
    CHECK(deck_support_update(&s, 9 + 0x1p-20f, 0, 0, &out) == DECK_HOLD);
    CHECK(deck_support_update(&s, 9, -2 - 0x1p-22f, 0, &out) == DECK_HOLD);
    CHECK(deck_support_update(&s, 9, -2, 0.125f + 0x1p-26f, &out) == DECK_HOLD);
    CHECK(out.stop && !out.place && same_plate(s.active, prepared.active));
    CHECK(s.prepared && same_plate(s.reserve, prepared.reserve));
    CHECK(deck_support_update(&s, 9, -2, 0.125f, &out) == DECK_SWAPPED);
    CHECK(!out.stop && !out.place && s.active.id == 2 && s.reserve.id == 1);
}

static void invalid_support(void)
{
    deck_support_t s = plates();
    deck_support_cfg_t cfg = s.cfg;
    deck_plate_t a = s.active, b = s.reserve;
    CHECK(!deck_support_init(&s, &cfg, &a, &a));
    CHECK(!deck_support_init(&s, NULL, &a, &b));
    CHECK(!deck_support_init(&s, &cfg, NULL, &b));
    cfg.half_right = 0;
    CHECK(!deck_support_init(&s, &cfg, &a, &b));
    cfg = s.cfg;
    cfg.max_dz = NAN;
    CHECK(!deck_support_init(&s, &cfg, &a, &b));
    b.surface_z = INFINITY;
    CHECK(!deck_support_init(&s, &s.cfg, &a, &b));
    deck_support_out_t out;
    CHECK(deck_support_update(&s, NAN, 0, 0, &out) == DECK_HOLD && out.stop);
}

/* Label each component once using only the source bit rows. */
enum { SIDE = 21, CELLS = SIDE * SIDE };

static int label_rooms(const uint32_t *rows, int *labels, int *starts, int *components)
{
    int queue[CELLS], count = 0;
    *components = 0;
    for (int i = 0; i < CELLS; ++i) {
        if (!(rows[i / SIDE] & (1u << (i % SIDE)))) continue;
        starts[count++] = i;
        if (labels[i]) continue;
        int head = 0, tail = 0;
        labels[i] = ++*components;
        queue[tail++] = i;
        while (head < tail) {
            int at = queue[head++];
            int adjacent[] = {at - SIDE, at + SIDE, at - 1, at + 1};
            for (size_t j = 0; j < COUNT(adjacent); ++j) {
                int next = adjacent[j];
                if (next < 0 || next >= CELLS || (j >= 2 && next / SIDE != at / SIDE)) continue;
                if (labels[next] || !(rows[next / SIDE] & (1u << (next % SIDE)))) continue;
                labels[next] = labels[i];
                queue[tail++] = next;
            }
        }
    }
    return count;
}

static uint32_t random_state = 0x7d3054b1u;
static uint32_t draw(void)
{
    random_state = random_state * 1664525u + 1013904223u;
    return random_state >> 8;
}

static int within(float applied, float requested)
{
    return requested >= 0 ? applied >= 0 && applied <= requested + 0.000002f
                          : applied <= 0 && applied >= requested - 0.000002f;
}

static int nearest_half(float x)
{
    return (int)(2.0 * x + (x < 0 ? -0.5 : 0.5));
}

static void component_property(void)
{
    for (int variant = 0; variant < 2; ++variant) {
        uint32_t rows[SIDE];
        for (int i = 0; i < SIDE; ++i) {
            rows[i] = (1u << SIDE) - 1;
            if (i != 5) rows[i] &= ~(1u << 10);
            if (i >= 10) rows[i] &= ~(1u << (variant ? 30 - i : i));
        }
        int labels[CELLS] = {0}, starts[CELLS], components;
        int count = label_rooms(rows, labels, starts, &components);
        CHECK(components >= 2 && count > 0);
        CHECK(labels[5*SIDE + 9] == labels[5*SIDE + 11]);
        deck_grid_t g = {rows, SIDE, SIDE, 1, -10, -10};
        unsigned moved = 0, stopped = 0;
        for (int i = 0; i < 1500; ++i) {
            int start = starts[draw() % count];
            float f = (start / SIDE - 10) * 0.5f, r = (start % SIDE - 10) * 0.5f;
            float df = ((int)(draw() % 3201) - 1600) / 100.0f;
            float dr = ((int)(draw() % 3201) - 1600) / 100.0f;
            deck_move_t m = deck_constrain(&g, f, r, df, dr);
            CHECK(deck_grid_valid(&g, m.fwd, m.right));
            if (!(m.fwd > -5.25f && m.fwd < 5.25f && m.right > -5.25f && m.right < 5.25f)) {
                CHECK(0 && "outside synthetic grid");
                return;
            }
            int row = nearest_half(m.fwd) + 10, bit = nearest_half(m.right) + 10;
            CHECK(labels[row * SIDE + bit] == labels[start]);
            CHECK(within(m.fwd - f, df) && within(m.right - r, dr));
            CHECK(near(m.dfwd, m.fwd - f) && near(m.dright, m.right - r));
            CHECK(m.steps <= 64 && m.reason <= DECK_BLOCKED);
            moved += m.fwd != f || m.right != r;
            stopped += m.reason == DECK_BLOCKED;
        }
        CHECK(moved > 1000 && stopped > 100);
    }
}

typedef struct {
    uint32_t now;
    unsigned places, logs, native_calls;
    float x, y;
    size_t last_len;
    char last[96];
} trace_t;

static uint32_t read_ms(void *user)
{
    return ((trace_t *)user)->now;
}

static void place(void *user, float x, float y)
{
    trace_t *t = user;
    ++t->places;
    t->x = x;
    t->y = y;
}

static void backend_log(void *user, vise_log_level_t level, const char *msg, size_t len)
{
    trace_t *t = user;
    (void)level;
    ++t->logs;
    t->last_len = len;
    if (len >= sizeof(t->last)) len = sizeof(t->last) - 1;
    memcpy(t->last, msg, len);
    t->last[len] = 0;
}

static int32_t capability(void *user, const char *name, size_t len)
{
    (void)user;
    return len == 11 && !memcmp(name, "script_tick", 11);
}

static vise_status_t unexpected_native(void *user, uint64_t hash, vise_native_ctx_v1 *ctx)
{
    (void)hash;
    (void)ctx;
    ++((trace_t *)user)->native_calls;
    return VISE_ERR_NOT_SUPPORTED;
}

static int used(const ps5_vise_host_t *h)
{
    int count = 0;
    for (size_t i = 0; i < COUNT(h->ticks); ++i) count += h->ticks[i].used;
    return count;
}

static int matches(vise_str_view_t view, const char *text)
{
    return view.data && view.len == strlen(text) && !memcmp(view.data, text, view.len);
}

static void plugin_runtime(void)
{
    trace_t t = {.now = 1200};
    ps5_vise_backend_t be = {&t, backend_log, unexpected_native, capability};
    ps5_vise_host_t h, other;
    ps5_vise_host_init(&h, &be);
    ps5_vise_host_init(&other, &be);
    const vise_host_api_v1 *host = ps5_vise_host_api(&h);
    vise_plugin_info_v1 info = {0};
    deck_plugin_config_t cfg = {read_ms, &t, place, &t};
    deck_plugin_configure(&cfg);
    CHECK(!deck_plugin_start_motion(&straight));
    CHECK(vise_plugin_init(host, &info) == VISE_OK);
    CHECK(used(&h) == 1 && t.logs == 1 && strstr(t.last, "loaded"));
    CHECK(info.size == sizeof(info) && info.abi_major == VISE_ABI_MAJOR && info.abi_minor == VISE_ABI_MINOR);
    CHECK(matches(info.name, "deck-plugin") && matches(info.version, "0.1.0-ps5"));
    CHECK(vise_plugin_init(host, &info) == VISE_ERR_ALREADY_REGISTERED && used(&h) == 1);
    deck_motion_params_t p = {1, 2, 3, 4, 1, 0.1};
    CHECK(deck_plugin_start_motion(&p));
    CHECK(strstr(t.last, "1000") && t.places == 0 && deck_plugin_stats().active);
    vise_plugin_shutdown(&other.api);
    CHECK(used(&h) == 1 && deck_plugin_stats().active);
    ps5_vise_host_run_ticks(&h, 2);
    CHECK(t.places == 0);
    for (unsigned i = 1; i <= 5; ++i) {
        float old = t.x;
        t.now += 20;
        ps5_vise_host_run_ticks(&h, 2);
        CHECK(t.places == i && t.x > old);
        CHECK(near(t.x, 1 + 0.012*i) && near(t.y, 2 + 0.016*i));
        CHECK(t.logs == (i == 5 ? 3u : 2u));
    }
    deck_plugin_stats_t stats = deck_plugin_stats();
    CHECK(stats.ticks == 6 && stats.placements == 5 && !stats.active);
    CHECK(stats.last_reason == DECK_DURATION_DONE && strstr(t.last, "DURATION_DONE"));
    CHECK(deck_plugin_start_motion(&straight));
    vise_plugin_shutdown(host);
    CHECK(used(&h) == 0 && !deck_plugin_stats().active);
    unsigned logs = t.logs;
    vise_plugin_shutdown(host);
    t.now += 20;
    ps5_vise_host_run_ticks(&h, 0.1);
    CHECK(!deck_plugin_stats().ticks && !deck_plugin_stats().placements);
    CHECK(t.places == 5 && t.logs == logs && t.native_calls == 0);
}

static void speed_log(void)
{
    static const struct { float speed; const char *line; } samples[] = {
        {0.00025f, "motion started mm/s=0"},
        {0.0625f, "motion started mm/s=63"},
        {1.00025f, "motion started mm/s=1000"},
        {2, "motion started mm/s=2000"}
    };
    trace_t t = {0};
    ps5_vise_backend_t be = {&t, backend_log, unexpected_native, capability};
    ps5_vise_host_t h;
    ps5_vise_host_init(&h, &be);
    vise_plugin_info_v1 info;
    CHECK(vise_plugin_init(&h.api, &info) == VISE_OK);
    CHECK(t.logs == 1 && !strcmp(t.last, "deck-plugin loaded"));
    deck_motion_params_t p = straight;
    for (size_t i = 0; i < COUNT(samples); ++i) {
        p.speed = samples[i].speed;
        CHECK(deck_plugin_start_motion(&p));
        CHECK(t.logs == 2*i + 2 && t.last_len == strlen(samples[i].line));
        CHECK(!strcmp(t.last, samples[i].line));
        deck_plugin_stop_motion();
        CHECK(t.logs == 2*i + 3 && !strcmp(t.last, "STOPPED"));
    }
    vise_plugin_shutdown(&h.api);
}

static uint32_t offset_ms(void *user)
{
    return read_ms(user) + 50000;
}

static void active_clock_change(void)
{
    trace_t t = {.now = 1000}, other = {.now = 9000};
    ps5_vise_backend_t be = {&t, backend_log, unexpected_native, capability};
    ps5_vise_host_t h;
    ps5_vise_host_init(&h, &be);
    vise_plugin_info_v1 info;
    CHECK(vise_plugin_init(&h.api, &info) == VISE_OK);
    deck_plugin_config_t cfg = {read_ms, &t, place, &t};
    deck_plugin_configure(&cfg);
    CHECK(deck_plugin_start_motion(&straight));
    t.now += 10;
    ps5_vise_host_run_ticks(&h, 1);
    CHECK(t.places == 1 && near(t.x, 0.01));

    /* A sink-only change must preserve the elapsed time since the last tick. */
    t.now += 20;
    cfg.place_user = &other;
    deck_plugin_configure(&cfg);
    ps5_vise_host_run_ticks(&h, 1);
    CHECK(other.places == 1 && near(other.x, 0.03));

    /* Rebase separately on a new clock context and a new callback. */
    cfg.clock_user = &other;
    deck_plugin_configure(&cfg);
    ps5_vise_host_run_ticks(&h, 1);
    CHECK(other.places == 1 && deck_plugin_stats().active);
    other.now += 30;
    ps5_vise_host_run_ticks(&h, 1);
    CHECK(other.places == 2 && near(other.x, 0.06));
    cfg.clock = offset_ms;
    deck_plugin_configure(&cfg);
    other.now += 40;
    ps5_vise_host_run_ticks(&h, 1);
    CHECK(other.places == 3 && near(other.x, 0.10));
    cfg.clock = NULL;
    cfg.clock_user = NULL;
    deck_plugin_configure(&cfg);
    ps5_vise_host_run_ticks(&h, 0.015);
    CHECK(other.places == 4 && near(other.x, 0.115));
    deck_plugin_stats_t stats = deck_plugin_stats();
    CHECK(stats.active && stats.last_reason == DECK_OK && stats.placements == 5);
    CHECK(t.logs == 2);
    vise_plugin_shutdown(&h.api);
}

static void host_clock_cutoff(void)
{
    trace_t t = {0};
    ps5_vise_backend_t be = {&t, backend_log, unexpected_native, capability};
    ps5_vise_host_t h;
    ps5_vise_host_init(&h, &be);
    vise_plugin_info_v1 info;
    CHECK(vise_plugin_init(&h.api, &info) == VISE_OK);
    deck_plugin_config_t cfg = {NULL, NULL, place, &t};
    deck_plugin_configure(&cfg);
    CHECK(deck_plugin_start_motion(&straight));
    ps5_vise_host_run_ticks(&h, 0.0005);
    ps5_vise_host_run_ticks(&h, 4294967.0);
    CHECK(!deck_plugin_stats().active && deck_plugin_stats().last_reason == DECK_TIME_JUMP);
    /* The jump sentinel discards the old half millisecond. */
    CHECK(deck_plugin_start_motion(&straight));
    ps5_vise_host_run_ticks(&h, 0.0005);
    CHECK(t.places == 0);
    ps5_vise_host_run_ticks(&h, 0.0005);
    CHECK(t.places == 1 && near(t.x, 0.001));
    vise_plugin_shutdown(&h.api);
}

static void host_clock(void)
{
    trace_t t = {0};
    ps5_vise_backend_t be = {&t, backend_log, unexpected_native, capability};
    ps5_vise_host_t h;
    ps5_vise_host_init(&h, &be);
    vise_plugin_info_v1 info;
    CHECK(vise_plugin_init(&h.api, &info) == VISE_OK);
    deck_plugin_config_t cfg = {NULL, NULL, place, &t};
    deck_plugin_configure(&cfg);
    CHECK(deck_plugin_start_motion(&straight));
    ps5_vise_host_run_ticks(&h, -1);
    ps5_vise_host_run_ticks(&h, NAN);
    ps5_vise_host_run_ticks(&h, 0.0005);
    CHECK(t.places == 0);
    ps5_vise_host_run_ticks(&h, 0.0005);
    CHECK(t.places == 1 && near(t.x, 0.001));
    ps5_vise_host_run_ticks(&h, 0.024);
    CHECK(t.places == 2 && near(t.x, 0.025));
    ps5_vise_host_run_ticks(&h, DBL_MAX);
    CHECK(!deck_plugin_stats().active && deck_plugin_stats().last_reason == DECK_TIME_JUMP);
    CHECK(t.places == 2 && strstr(t.last, "TIME_JUMP"));
    CHECK(deck_plugin_start_motion(&straight));
    deck_plugin_stop_motion();
    CHECK(!deck_plugin_stats().active && deck_plugin_stats().last_reason == DECK_STOPPED);
    ps5_vise_host_run_ticks(&h, 0.02);
    CHECK(t.places == 2 && t.native_calls == 0);
    vise_plugin_shutdown(&h.api);
    CHECK(used(&h) == 0);
}

typedef struct {
    int32_t supported;
    vise_status_t query_status, register_status;
    int registrations, removals;
} mock_t;

static vise_status_t VISE_CALL query(void *user, vise_str_view_t name, int32_t *present)
{
    mock_t *mock = user;
    *present = mock->supported && matches(name, "script_tick");
    return mock->query_status;
}

static vise_status_t VISE_CALL register_tick(void *user, vise_tick_fn fn, void *data, vise_handle_t *out)
{
    mock_t *mock = user;
    (void)data;
    CHECK(fn != NULL);
    ++mock->registrations;
    *out = (vise_handle_t){15, 73};
    return mock->register_status;
}

static vise_status_t VISE_CALL unregister_tick(void *user, vise_handle_t handle)
{
    mock_t *mock = user;
    CHECK(handle.id == 15 && handle.generation == 73);
    ++mock->removals;
    return VISE_OK;
}

static void host_abi_bounds(void)
{
    mock_t mock = {.supported = 1};
    struct {
        vise_host_api_v1 api;
        uint64_t extension;
    } host = {.api = {
        .size = sizeof(host), .abi_major = VISE_ABI_MAJOR, .abi_minor = VISE_ABI_MINOR,
        .ctx = &mock, .query_capability = query,
        .register_tick = register_tick, .unregister_tick = unregister_tick
    }};
    vise_host_api_v1 *api = &host.api;
    vise_plugin_info_v1 info;
    CHECK(vise_plugin_init(api, &info) == VISE_OK);
    vise_plugin_shutdown(api);
    api->size = sizeof(*api);
    ++api->abi_minor;
    CHECK(vise_plugin_init(api, &info) == VISE_OK);
    CHECK(info.abi_minor == VISE_ABI_MINOR);
    vise_plugin_shutdown(api);
    ++api->abi_major;
    CHECK(vise_plugin_init(api, &info) == VISE_ERR_ABI_MISMATCH);
    --api->abi_major;
    api->size = offsetof(vise_host_api_v1, query_capability);
    CHECK(vise_plugin_init(api, &info) == VISE_ERR_ABI_MISMATCH);
    /* Even a prefix containing all used slots is too short for Host::check. */
    api->size += sizeof(api->query_capability);
    CHECK(vise_plugin_init(api, &info) == VISE_ERR_ABI_MISMATCH);
    api->size = sizeof(*api);
    api->query_capability = NULL;
    CHECK(vise_plugin_init(api, &info) == VISE_ERR_NOT_SUPPORTED);
    api->query_capability = query;
    api->register_tick = NULL;
    CHECK(vise_plugin_init(api, &info) == VISE_ERR_NOT_SUPPORTED);
    api->register_tick = register_tick;
    api->unregister_tick = NULL;
    CHECK(vise_plugin_init(api, &info) == VISE_ERR_NOT_SUPPORTED);
    CHECK(mock.registrations == 2 && mock.removals == 2);
}

static void plugin_errors(void)
{
    mock_t mock = {0};
    vise_host_api_v1 api = {
        .size = sizeof(api), .abi_major = VISE_ABI_MAJOR, .abi_minor = VISE_ABI_MINOR,
        .ctx = &mock, .query_capability = query,
        .register_tick = register_tick, .unregister_tick = unregister_tick
    };
    vise_plugin_info_v1 info;
    CHECK(vise_plugin_init(NULL, &info) == VISE_ERR_INVALID_ARG);
    CHECK(vise_plugin_init(&api, NULL) == VISE_ERR_INVALID_ARG);
    --api.size;
    CHECK(vise_plugin_init(&api, &info) == VISE_ERR_ABI_MISMATCH);
    ++api.size;
    ++api.abi_major;
    CHECK(vise_plugin_init(&api, &info) == VISE_ERR_ABI_MISMATCH);
    --api.abi_major;
    --api.abi_minor;
    CHECK(vise_plugin_init(&api, &info) == VISE_ERR_ABI_MISMATCH);
    api.abi_minor += 2;
    CHECK(vise_plugin_init(&api, &info) == VISE_ERR_NOT_SUPPORTED);
    mock.query_status = VISE_ERR_INTERNAL;
    CHECK(vise_plugin_init(&api, &info) == VISE_ERR_INTERNAL && mock.registrations == 0);
    mock.query_status = VISE_OK;
    mock.supported = 1;
    mock.register_status = VISE_ERR_OUT_OF_MEMORY;
    CHECK(vise_plugin_init(&api, &info) == VISE_ERR_OUT_OF_MEMORY);
    CHECK(!deck_plugin_start_motion(&straight) && mock.registrations == 1);
    vise_plugin_shutdown(&api);
    CHECK(mock.removals == 0);
    mock.register_status = VISE_OK;
    CHECK(vise_plugin_init(&api, &info) == VISE_OK);
    CHECK(vise_plugin_init(&api, &info) == VISE_ERR_ALREADY_REGISTERED);
    CHECK(mock.registrations == 2 && deck_plugin_start_motion(&straight));
    vise_plugin_shutdown(&api);
    CHECK(mock.removals == 1 && !deck_plugin_stats().active);
}

/* Injected measurements and native transport remain entirely local. */
typedef struct {
    uint32_t now;
    int player_ok, roster_ok, roster_mode, calls;
    unsigned clock_reads, player_reads, roster_reads;
    float top, bottom;
    deck_position_t player;
    deck_line_status_t line;
    float hit;
    size_t total;
} deck_fixture_t;

static uint32_t fixture_clock(void *user)
{
    deck_fixture_t *f = user;
    ++f->clock_reads;
    return f->now;
}

static int fixture_player(void *user, deck_position_t *out)
{
    deck_fixture_t *f = user;
    ++f->player_reads;
    if (!f->player_ok) return 0;
    *out = f->player;
    return 1;
}

static int fixture_roster(void *user, deck_roster_item_t *out, size_t capacity,
                          size_t *written, size_t *total)
{
    deck_fixture_t *f = user;
    ++f->roster_reads;
    if (!f->roster_ok) return 0;
    *total = f->roster_mode == 2 ? SIZE_MAX : f->total;
    *written = f->roster_mode == 1 ? capacity + 1 : (capacity < f->total ? capacity : f->total);
    for (size_t i = 0; i < capacity && i < f->total; ++i)
        out[i] = (deck_roster_item_t){{i + 1, i + 10}, {252.5f + (float)i, -265, 37.79f}};
    if (f->roster_mode == 3 && *written) out[0].id = (deck_entity_t){0};
    if (f->roster_mode == 4 && *written) out[0].position.x = NAN;
    if (f->roster_mode == 5) *written = 0;
    return 1;
}

static deck_line_status_t fixture_probe(void *user, float x, float y,
                                        float top, float bottom, float *hit_z)
{
    deck_fixture_t *f = user;
    CHECK(x == 253 && y == -265.9f && top == f->top && bottom == f->bottom);
    ++f->calls;
    *hit_z = f->hit;
    return f->line;
}

static deck_fixture_t sample_fixture(void)
{
    return (deck_fixture_t){.now = UINT32_MAX - 2, .player_ok = 1,
        .roster_ok = 1, .player = {252.5f, -265, 37.79f}, .total = 2,
        .line = DECK_LINE_HIT, .hit = 37.79f, .top = 38, .bottom = 35};
}

static void set_sample_fixture(deck_fixture_t *f)
{
    deck_plugin_config_t clock = {.clock = fixture_clock, .clock_user = f};
    deck_providers_t providers = {fixture_player, fixture_roster, fixture_probe, f};
    deck_plugin_configure(&clock);
    deck_plugin_configure_providers(&providers);
}

static void reset_fixture(void)
{
    deck_plugin_configure_providers(NULL);
    deck_plugin_configure(NULL);
}

static void sample_all(void)
{
    deck_fixture_t f = sample_fixture();
    deck_roster_item_t items[2] = {0};
    set_sample_fixture(&f);
    deck_sample_t s = deck_sample(items, COUNT(items));
    CHECK(s.valid == 7 && s.reason == DECK_SAMPLE_OK);
    CHECK(s.tick == UINT32_MAX - 2 && s.count == 2 && s.total == 2 && !s.truncated);
    CHECK(s.player.x == 252.5f && s.player.y == -265 && s.player.z == 37.79f);
    CHECK(s.fwd == 0 && s.right == 0);
    CHECK(f.clock_reads == 1 && f.player_reads == 1 && f.roster_reads == 1);
    CHECK(items[1].position.x == 253.5f && items[1].position.z == 37.79f);
    f.player = (deck_position_t){253, -265.9f, 37.79f};
    s = deck_sample(items, COUNT(items));
    CHECK(s.tick == f.now && s.fwd == (float)((double)f.player.y + 265) && s.right == 0.5f);
    CHECK(deck_grid_valid(deck_window_grid(), s.fwd, s.right));
    CHECK(items[0].id.lo == 1 && items[0].id.hi == 10 && items[1].id.lo == 2);
    f.now = 1;
    s = deck_sample(items, COUNT(items));
    CHECK(s.tick == 1 && s.valid == 7);
    CHECK(f.clock_reads == 3 && f.player_reads == 3 && f.roster_reads == 3);
    reset_fixture();
}

static void sample_missing_player(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    deck_providers_t p = {.roster = fixture_roster, .user = &f};
    deck_plugin_configure_providers(&p);
    deck_roster_item_t items[2] = {0};
    deck_sample_t s = deck_sample(items, 2);
    CHECK(s.valid == 5 && s.reason == DECK_SAMPLE_NO_PLAYER);
    CHECK(s.player.x == 0 && s.fwd == 0 && s.right == 0 && s.count == 2);
    reset_fixture();
}

static void sample_missing_roster(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    deck_providers_t p = {.player = fixture_player, .user = &f};
    deck_plugin_configure_providers(&p);
    deck_sample_t s = deck_sample(NULL, 0);
    CHECK(s.valid == 3 && s.reason == DECK_SAMPLE_NO_ROSTER);
    CHECK(s.count == 0 && s.total == 0 && s.player.z == 37.79f);
    reset_fixture();
}

static void sample_missing_clock(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    deck_plugin_configure(NULL);
    deck_sample_t s = deck_sample(NULL, 0);
    CHECK(!(s.valid & DECK_SAMPLE_CLOCK) && s.reason == DECK_SAMPLE_NO_CLOCK);
    CHECK(s.tick == 0 && s.valid == (DECK_SAMPLE_PLAYER | DECK_SAMPLE_ROSTER));
    CHECK(s.truncated && s.total == 2 && !s.count);
    reset_fixture();
}

static void sample_failures(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    f.player_ok = 0;
    f.roster_ok = 0;
    deck_sample_t s = deck_sample(NULL, 0);
    CHECK(s.valid == DECK_SAMPLE_CLOCK && s.reason == DECK_SAMPLE_PLAYER_ERROR);
    CHECK(s.player.x == 0 && s.count == 0 && s.total == 0);
    f.player_ok = 1;
    s = deck_sample(NULL, 0);
    CHECK(s.valid == 3 && s.reason == DECK_SAMPLE_ROSTER_ERROR);
    reset_fixture();
}

static void sample_bad_player(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    f.player.x = NAN;
    deck_sample_t s = deck_sample(NULL, 0);
    CHECK(s.reason == DECK_SAMPLE_PLAYER_ERROR && s.valid == 5 && s.player.x == 0);
    f.player.x = INFINITY;
    s = deck_sample(NULL, 0);
    CHECK(s.reason == DECK_SAMPLE_PLAYER_ERROR && s.fwd == 0 && s.right == 0);
    reset_fixture();
}

static void sample_truncation(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    deck_roster_item_t one = {0};
    deck_sample_t s = deck_sample(&one, 1);
    CHECK(s.valid == 7 && s.reason == DECK_SAMPLE_TRUNCATED);
    CHECK(s.count == 1 && s.total == 2 && s.truncated == 1 && one.id.lo == 1);
    s = deck_sample(NULL, 0);
    CHECK(s.valid == 7 && s.count == 0 && s.total == 2 && s.truncated == 1);
    f.total = 0;
    s = deck_sample(NULL, 0);
    CHECK(s.valid == 7 && s.reason == DECK_SAMPLE_OK && !s.count && !s.total && !s.truncated);
    reset_fixture();
}

static void sample_roster_invalid(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    deck_roster_item_t one = {0};
    for (int mode = 1; mode <= 5; ++mode) {
        f.roster_mode = mode;
        deck_sample_t s = deck_sample(&one, 1);
        CHECK(s.reason == DECK_SAMPLE_ROSTER_ERROR && s.valid == 3);
        CHECK(s.count == 0 && s.total == 0 && !s.truncated);
    }
    CHECK(deck_sample(NULL, 1).reason == DECK_SAMPLE_BAD_INPUT);
    CHECK(deck_sample(&one, SIZE_MAX).reason == DECK_SAMPLE_BAD_INPUT);
    CHECK(f.roster_reads == 5 && f.player_reads == 5 && f.clock_reads == 5);
    reset_fixture();
}

static void sample_labels(void)
{
    CHECK(!strcmp(deck_sample_reason_name(DECK_SAMPLE_TRUNCATED), "TRUNCATED"));
    CHECK(!strcmp(deck_sample_reason_name((deck_sample_reason_t)999), "UNKNOWN"));
}

static void probe_hit(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    deck_probe_t p = deck_probe(253, -265.9f, 38, 35, 37.8f);
    CHECK(p.status == DECK_PROBE_HIT && p.z == 37.79f);
    CHECK(near(p.dz, 37.79f - 37.8f) && f.calls == 1);
    reset_fixture();
}

static void probe_nonhits(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    f.line = DECK_LINE_CLEAR;
    deck_probe_t p = deck_probe(253, -265.9f, 38, 35, 37);
    CHECK(p.status == DECK_PROBE_CLEAR && p.z == 0 && p.dz == 0);
    f.line = DECK_LINE_PENDING;
    p = deck_probe(253, -265.9f, 38, 35, 37);
    CHECK(p.status == DECK_PROBE_PENDING && p.z == 0 && p.dz == 0);
    f.line = DECK_LINE_ERROR;
    p = deck_probe(253, -265.9f, 38, 35, 37);
    CHECK(p.status == DECK_PROBE_ERROR && p.z == 0 && p.dz == 0 && f.calls == 3);
    reset_fixture();
}

static void probe_no_provider(void)
{
    deck_plugin_configure_providers(NULL);
    CHECK(deck_probe(253, -265.9f, 38, 35, 37).status == DECK_PROBE_NO_PROVIDER);
}

static void probe_bad_requests(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    CHECK(deck_probe(NAN, -265.9f, 38, 35, 37).status == DECK_PROBE_BAD_INPUT);
    CHECK(deck_probe(253, INFINITY, 38, 35, 37).status == DECK_PROBE_BAD_INPUT);
    CHECK(deck_probe(253, -265.9f, 35, 38, 37).status == DECK_PROBE_BAD_INPUT);
    CHECK(deck_probe(253, -265.9f, 38, 38, 37).status == DECK_PROBE_BAD_INPUT);
    CHECK(deck_probe(253, -265.9f, 135 + 0x1p-16f, 35, 37).status == DECK_PROBE_BAD_INPUT);
    CHECK(deck_probe(253, -265.9f, NAN, 35, 37).status == DECK_PROBE_BAD_INPUT);
    CHECK(deck_probe(253, -265.9f, 38, NAN, 37).status == DECK_PROBE_BAD_INPUT);
    CHECK(deck_probe(253, -265.9f, 38, 35, NAN).status == DECK_PROBE_BAD_INPUT);
    CHECK(f.calls == 0);
    reset_fixture();
}

static void probe_bad_hits(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    const float bad[] = {NAN, INFINITY, 34.99f, 38.01f};
    for (size_t i = 0; i < COUNT(bad); ++i) {
        f.hit = bad[i];
        deck_probe_t p = deck_probe(253, -265.9f, 38, 35, 37);
        CHECK(p.status == DECK_PROBE_ERROR && p.z == 0 && p.dz == 0);
    }
    f.line = (deck_line_status_t)99;
    CHECK(deck_probe(253, -265.9f, 38, 35, 37).status == DECK_PROBE_ERROR);
    reset_fixture();
}

static void probe_edges(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    f.hit = 35;
    f.top = 135;
    CHECK(deck_probe(253, -265.9f, 135, 35, 35).status == DECK_PROBE_HIT);
    f.hit = 38;
    f.top = 38;
    CHECK(deck_probe(253, -265.9f, 38, 35, 37.85f).status == DECK_PROBE_HIT);
    deck_probe_t p = deck_probe(253, -265.9f, 38, 35, 37.85f);
    CHECK(near(p.dz, 0.15) && p.z == 38 && f.calls == 3);
    reset_fixture();
}

static void probe_support(void)
{
    deck_fixture_t f = sample_fixture();
    set_sample_fixture(&f);
    f.top = 1;
    f.bottom = -1;
    deck_support_t s = plates();
    deck_support_out_t out;
    s.reserve.surface_z = 0;
    CHECK(s.cfg.max_dz == 0.15f);
    CHECK(deck_support_update(&s, 9, 1, 0, &out) == DECK_PREPARE);
    f.hit = 0.15f + 0x1p-26f;
    deck_probe_t p = deck_probe(253, -265.9f, 1, -1, s.reserve.surface_z);
    CHECK(p.status == DECK_PROBE_HIT && p.dz > s.cfg.max_dz);
    CHECK(deck_support_update(&s, 10, 1, p.z, &out) == DECK_HOLD);
    f.hit = -0.15f;
    p = deck_probe(253, -265.9f, 1, -1, s.reserve.surface_z);
    CHECK(p.status == DECK_PROBE_HIT && p.dz == -s.cfg.max_dz);
    CHECK(deck_support_update(&s, 10, 1, p.z, &out) == DECK_SWAPPED);
    reset_fixture();
}

static void place_slots(void)
{
    deck_entity_t e = {UINT64_C(0xfedcba9876543210), UINT64_C(0x0123456789abcdef)};
    uint64_t slots[8];
    memset(slots, 0xff, sizeof(slots));
    CHECK(DECK_PLACE_HASH == UINT64_C(0x53E25C7ADC65CCAE));
    CHECK(DECK_PLACE_HANDLER == UINT64_C(0x6f69ae0));
    CHECK(deck_place_make_slots(e, -1.5f, -0.0f, 0x1p-149f, slots) == DECK_PLACE_OK);
    const uint64_t expected[8] = {UINT64_C(0xfedcba9876543210), UINT64_C(0x0123456789abcdef),
        UINT64_C(0x80000000bfc00000), 1, 1, 0, 0, 0};
    for (size_t i = 0; i < 8; ++i) CHECK(slots[i] == expected[i]);
    CHECK(deck_place_make_slots(e, FLT_MAX, -FLT_MAX, -0.0f, slots) == DECK_PLACE_OK);
    CHECK(slots[2] == UINT64_C(0xff7fffff7f7fffff) && slots[3] == UINT64_C(0x80000000));
    CHECK(slots[4] == 1 && slots[5] == 0 && slots[6] == 0 && slots[7] == 0);
    CHECK(deck_place_make_slots((deck_entity_t){0, 9}, -0.0f, 0x1p-149f, -FLT_MAX, slots)
          == DECK_PLACE_OK);
    CHECK(slots[0] == 0 && slots[1] == 9 && slots[2] == UINT64_C(0x0000000180000000));
    CHECK(slots[3] == UINT64_C(0xff7fffff));
    CHECK(deck_place_make_slots((deck_entity_t){8, 0}, 0, 0, 0, slots) == DECK_PLACE_OK);
    CHECK(slots[0] == 8 && slots[1] == 0 && slots[2] == 0 && slots[3] == 0);
}

static void place_slot_errors(void)
{
    deck_entity_t e = {1, 2};
    uint64_t slots[8] = {7};
    CHECK(deck_place_make_slots((deck_entity_t){0}, 1, 2, 3, slots) == DECK_PLACE_BAD_ENTITY);
    CHECK(deck_place_make_slots(e, NAN, 2, 3, slots) == DECK_PLACE_BAD_COORD);
    CHECK(deck_place_make_slots(e, 1, INFINITY, 3, slots) == DECK_PLACE_BAD_COORD);
    CHECK(deck_place_make_slots(e, 1, 2, -INFINITY, slots) == DECK_PLACE_BAD_COORD);
    CHECK(deck_place_make_slots(e, 1, 2, 3, NULL) == DECK_PLACE_BAD_OUTPUT);
    CHECK(slots[0] == 7);
    CHECK(!strcmp(deck_place_reason_name(DECK_PLACE_NATIVE_ERROR), "NATIVE_ERROR"));
    CHECK(!strcmp(deck_place_reason_name((deck_place_reason_t)999), "UNKNOWN"));
}

typedef struct {
    mock_t tick; /* Registration callbacks use the initial member. */
    int cap, queries, calls;
    vise_status_t status, query_status;
    uint64_t hashes[8], slots[8][8];
    uint32_t counts[8];
} native_fixture_t;

static vise_status_t VISE_CALL native_query(void *user, vise_str_view_t name, int32_t *present)
{
    native_fixture_t *f = user;
    if (matches(name, "natives")) {
        ++f->queries;
        *present = f->cap;
        return f->query_status;
    }
    *present = matches(name, "script_tick");
    return VISE_OK;
}

static vise_status_t VISE_CALL native_invoke(void *user, uint64_t hash, vise_native_ctx_v1 *ctx)
{
    native_fixture_t *f = user;
    int index = f->calls++;
    CHECK(index < 8 && ctx->size == sizeof(*ctx) && ctx->arg_count == 8);
    CHECK(ctx->return_count == 0 && ctx->flags == 0);
    for (size_t i = 8; i < COUNT(ctx->args); ++i) CHECK(ctx->args[i] == 0);
    for (size_t i = 0; i < COUNT(ctx->returns); ++i) CHECK(ctx->returns[i] == 0);
    if (index < 8) {
        f->hashes[index] = hash;
        f->counts[index] = ctx->arg_count;
        for (size_t i = 0; i < 8; ++i) f->slots[index][i] = ctx->args[i];
    }
    ctx->return_count = 4;
    ctx->returns[0] = 777;
    return f->status;
}

static vise_host_api_v1 native_host(native_fixture_t *f)
{
    return (vise_host_api_v1){.size = sizeof(vise_host_api_v1), .abi_major = VISE_ABI_MAJOR,
        .abi_minor = VISE_ABI_MINOR, .ctx = f, .query_capability = native_query,
        .register_tick = register_tick, .unregister_tick = unregister_tick,
        .invoke_native = native_invoke};
}

static void native_fake_success(void)
{
    native_fixture_t f = {.cap = 1};
    vise_host_api_v1 api = native_host(&f);
    vise_plugin_info_v1 info = {0};
    deck_entity_t e = {UINT64_C(0xfedcba9876543210), UINT64_C(0x0123456789abcdef)};
    CHECK(vise_plugin_init(&api, &info) == VISE_OK);
    CHECK(deck_place(e, -1.5f, -0.0f, 0x1p-149f) == DECK_PLACE_OK);
    CHECK(f.calls == 1 && f.queries == 1 && f.hashes[0] == UINT64_C(0x53E25C7ADC65CCAE));
    CHECK(f.slots[0][0] == e.lo && f.slots[0][1] == e.hi);
    CHECK(f.slots[0][2] == UINT64_C(0x80000000bfc00000) && f.slots[0][3] == 1);
    CHECK(f.slots[0][4] == 1 && f.slots[0][5] == 0 && f.slots[0][6] == 0 && f.slots[0][7] == 0);
    deck_place_stats_t stats = deck_place_stats();
    CHECK(stats.calls == 1 && stats.succeeded == 1 && stats.last_status == VISE_OK);
    deck_place_callback(NULL, 1, 2);
    CHECK(f.calls == 1 && deck_place_stats().errors[DECK_PLACE_BAD_ENTITY] == 1);
    vise_plugin_shutdown(&api);
}

static void native_no_host(void)
{
    deck_entity_t e = {1, 2};
    CHECK(deck_place(e, 1, 2, 3) == DECK_PLACE_NO_HOST);
    deck_place_stats_t s = deck_place_stats();
    CHECK(s.calls == 1 && s.errors[DECK_PLACE_NO_HOST] == 1);
}

static void native_after_shutdown(void)
{
    native_fixture_t f = {.cap = 1};
    vise_host_api_v1 api = native_host(&f);
    vise_plugin_info_v1 info = {0};
    CHECK(vise_plugin_init(&api, &info) == VISE_OK);
    vise_plugin_shutdown(&api);
    CHECK(deck_place((deck_entity_t){1, 2}, 1, 2, 3) == DECK_PLACE_NO_HOST);
    CHECK(f.calls == 0 && deck_place_stats().errors[DECK_PLACE_NO_HOST] == 1);
}

static void native_missing_capability(void)
{
    native_fixture_t f = {0};
    vise_host_api_v1 api = native_host(&f);
    vise_plugin_info_v1 info = {0};
    CHECK(vise_plugin_init(&api, &info) == VISE_OK);
    CHECK(deck_place((deck_entity_t){1, 2}, 1, 2, 3) == DECK_PLACE_NO_CAPABILITY);
    CHECK(f.queries == 1 && f.calls == 0);
    vise_plugin_shutdown(&api);
}

static void native_null_invoke(void)
{
    native_fixture_t f = {.cap = 1};
    vise_host_api_v1 api = native_host(&f);
    api.invoke_native = NULL;
    vise_plugin_info_v1 info = {0};
    CHECK(vise_plugin_init(&api, &info) == VISE_OK);
    CHECK(deck_place((deck_entity_t){1, 2}, 1, 2, 3) == DECK_PLACE_NO_INVOKE);
    CHECK(deck_place_stats().errors[DECK_PLACE_NO_INVOKE] == 1);
    CHECK(f.queries == 1 && f.calls == 0);
    vise_plugin_shutdown(&api);
}

static void native_bad_args(void)
{
    native_fixture_t f = {.cap = 1};
    vise_host_api_v1 api = native_host(&f);
    vise_plugin_info_v1 info = {0};
    CHECK(vise_plugin_init(&api, &info) == VISE_OK);
    CHECK(deck_place((deck_entity_t){0}, 1, 2, 3) == DECK_PLACE_BAD_ENTITY);
    CHECK(deck_place((deck_entity_t){1, 2}, NAN, 2, 3) == DECK_PLACE_BAD_COORD);
    CHECK(deck_place((deck_entity_t){1, 2}, 1, INFINITY, 3) == DECK_PLACE_BAD_COORD);
    CHECK(f.calls == 0 && f.queries == 1);
    CHECK(deck_place_stats().errors[DECK_PLACE_BAD_COORD] == 2);
    CHECK(deck_place_stats().errors[DECK_PLACE_BAD_ENTITY] == 1);
    CHECK(deck_place_stats().calls == 3 && !deck_place_stats().succeeded);
    vise_plugin_shutdown(&api);
}

static void native_failure_status(void)
{
    native_fixture_t f = {.cap = 1, .status = VISE_ERR_NOT_FOUND};
    vise_host_api_v1 api = native_host(&f);
    vise_plugin_info_v1 info = {0};
    CHECK(vise_plugin_init(&api, &info) == VISE_OK);
    CHECK(deck_place((deck_entity_t){1, 2}, 1, 2, 3) == DECK_PLACE_NATIVE_ERROR);
    CHECK(f.calls == 1 && deck_place_stats().last_status == VISE_ERR_NOT_FOUND);
    CHECK(deck_place_stats().succeeded == 0 && deck_place_stats().errors[DECK_PLACE_NATIVE_ERROR] == 1);
    CHECK(deck_place((deck_entity_t){0}, 0, 0, 0) == DECK_PLACE_BAD_ENTITY);
    CHECK(f.calls == 1 && deck_place_stats().last_status == VISE_ERR_NOT_FOUND);
    vise_plugin_shutdown(&api);
}

static void native_query_failure(void)
{
    native_fixture_t f = {.cap = 1, .query_status = VISE_ERR_INTERNAL};
    vise_host_api_v1 api = native_host(&f);
    vise_plugin_info_v1 info = {0};
    CHECK(vise_plugin_init(&api, &info) == VISE_OK);
    CHECK(deck_place((deck_entity_t){1, 2}, 1, 2, 3) == DECK_PLACE_NO_CAPABILITY);
    CHECK(f.calls == 0 && f.queries == 1);
    vise_plugin_shutdown(&api);
}

static void sample_host_clock(void)
{
    ps5_vise_backend_t be = {.has_capability = capability};
    ps5_vise_host_t host;
    ps5_vise_host_init(&host, &be);
    vise_plugin_info_v1 info = {0};
    deck_fixture_t f = sample_fixture();
    deck_providers_t providers = {fixture_player, fixture_roster, fixture_probe, &f};
    deck_plugin_configure_providers(&providers);
    providers.player = NULL;
    CHECK(vise_plugin_init(&host.api, &info) == VISE_OK);
    CHECK(deck_plugin_start_motion(&straight));
    ps5_vise_host_run_ticks(&host, 0.0005);
    ps5_vise_host_run_ticks(&host, 0.0205);
    deck_roster_item_t items[2];
    deck_sample_t s = deck_sample(items, 2);
    CHECK(s.valid == 7 && s.tick == 21 && s.ticks == 2 && s.dt_seconds == 0.0205);
    CHECK(s.active && near(s.remaining, 0.979) && s.motion_reason == DECK_OK);
    deck_plugin_configure_providers(NULL);
    deck_plugin_stop_motion();
    s = deck_sample(NULL, 0);
    CHECK(s.valid == DECK_SAMPLE_CLOCK && s.reason == DECK_SAMPLE_NO_PLAYER);
    CHECK(!s.active && s.remaining == 0 && s.motion_reason == DECK_STOPPED);
    deck_plugin_configure_providers(&providers);
    CHECK(deck_sample(items, 2).valid == 5);
    vise_plugin_shutdown(&host.api);
    s = deck_sample(NULL, 0);
    CHECK(!s.valid && !s.ticks && !s.dt_seconds && s.reason == DECK_SAMPLE_NO_CLOCK);
    CHECK(deck_probe(253, -265.9f, 38, 35, 37).status == DECK_PROBE_NO_PROVIDER);
}

static int32_t native_backend_cap(void *ud, const char *name, size_t len)
{
    native_fixture_t *f = ud;
    if (len == 7 && !memcmp(name, "natives", 7)) { ++f->queries; return f->cap; }
    return len == 11 && !memcmp(name, "script_tick", 11);
}

static void native_runtime_motion(void)
{
    native_fixture_t f = {.cap = 1};
    ps5_vise_backend_t be = {.ud = &f, .invoke_native = native_invoke,
                             .has_capability = native_backend_cap};
    ps5_vise_host_t host;
    ps5_vise_host_init(&host, &be);
    vise_plugin_info_v1 info = {0};
    deck_fixture_t clock = sample_fixture();
    clock.now = 100;
    deck_place_target_t target = {{UINT64_C(0x1111222233334444), UINT64_C(0xaaaabbbbccccdddd)}, 37.79f};
    deck_plugin_config_t cfg = {fixture_clock, &clock, deck_place_callback, &target};
    deck_plugin_configure(&cfg);
    CHECK(vise_plugin_init(&host.api, &info) == VISE_OK);
    const deck_motion_params_t motion = {1, 2, 3, 4, 1, 0.06};
    /* Absolute XY at 20, 40 and 60 ms, independently encoded as binary32. */
    static const uint64_t xy[] = {
        UINT64_C(0x400106253f818937), UINT64_C(0x40020c4a3f83126f), UINT64_C(0x4003126f3f849ba6)
    };
    CHECK(deck_plugin_start_motion(&motion));
    ps5_vise_host_run_ticks(&host, 0.02);
    CHECK(f.calls == 0 && f.queries == 1);
    for (unsigned i = 1; i <= 3; ++i) {
        clock.now += 20;
        ps5_vise_host_run_ticks(&host, 0.02);
        CHECK(f.calls == (int)i && f.hashes[i - 1] == UINT64_C(0x53E25C7ADC65CCAE));
        CHECK(f.counts[i - 1] == 8 && f.slots[i - 1][0] == target.entity.lo);
        CHECK(f.slots[i - 1][1] == target.entity.hi && f.slots[i - 1][4] == 1);
        for (size_t j = 5; j < 8; ++j) CHECK(f.slots[i - 1][j] == 0);
        CHECK(f.slots[i - 1][2] == xy[i - 1] && f.slots[i - 1][3] == UINT64_C(0x421728f6));
    }
    clock.now += 20;
    ps5_vise_host_run_ticks(&host, 0.02);
    CHECK(f.calls == 3 && !deck_plugin_stats().active);
    CHECK(deck_plugin_stats().placements == 3 && deck_place_stats().calls == 3);
    CHECK(deck_place_stats().succeeded == 3 && f.queries == 1);
    vise_plugin_shutdown(&host.api);
}

static void native_tick_without_native(void)
{
    native_fixture_t f = {0};
    ps5_vise_backend_t be = {.ud = &f, .invoke_native = native_invoke,
                             .has_capability = native_backend_cap};
    ps5_vise_host_t host;
    ps5_vise_host_init(&host, &be);
    vise_plugin_info_v1 info = {0};
    deck_fixture_t clock = sample_fixture();
    clock.now = 100;
    deck_place_target_t target = {{1, 2}, 37.79f};
    deck_plugin_config_t cfg = {fixture_clock, &clock, deck_place_callback, &target};
    deck_plugin_configure(&cfg);
    CHECK(vise_plugin_init(&host.api, &info) == VISE_OK);
    CHECK(deck_plugin_start_motion(&straight));
    clock.now += 20;
    ps5_vise_host_run_ticks(&host, 0.02);
    CHECK(deck_plugin_stats().placements == 1 && deck_place_stats().calls == 1);
    CHECK(deck_place_stats().errors[DECK_PLACE_NO_CAPABILITY] == 1 && f.calls == 0);
    vise_plugin_shutdown(&host.api);
}

int main(void)
{
    RUN(grid_edges);
    RUN(grid_bounds);
    RUN(grid_rounding);
    RUN(grid_bad_input);
    RUN(measured_points);
    RUN(measured_segments);
    RUN(measured_cells);
    RUN(measured_window);
    RUN(free_move);
    RUN(wall_slide);
    RUN(adjacent_corridor);
    RUN(no_corner_cut);
    RUN(constrain_invalid);
    RUN(stride_cap);
    RUN(exact_stride_cap);
    RUN(half_metre_stride);
    RUN(measured_replay);
    RUN(measured_obstructions);
    RUN(constant_speed);
    RUN(weighted_speed);
    RUN(weighted_boundaries);
    RUN(motion_boundaries);
    RUN(clamp_boundary);
    RUN(clock_wrap_and_pause);
    RUN(clock_jump);
    RUN(clamp_and_drop);
    RUN(partial_duration);
    RUN(millisecond_duration);
    RUN(invalid_motion);
    RUN(support_forward);
    RUN(support_lateral);
    RUN(support_hold);
    RUN(support_preparation);
    RUN(support_config_bounds);
    RUN(support_footprint);
    RUN(invalid_support);
    RUN(component_property);
    RUN(plugin_runtime);
    RUN(speed_log);
    RUN(active_clock_change);
    RUN(host_clock_cutoff);
    RUN(host_clock);
    RUN(host_abi_bounds);
    RUN(plugin_errors);
    RUN(sample_all);
    RUN(sample_missing_player);
    RUN(sample_missing_roster);
    RUN(sample_missing_clock);
    RUN(sample_failures);
    RUN(sample_bad_player);
    RUN(sample_truncation);
    RUN(sample_roster_invalid);
    RUN(sample_labels);
    RUN(probe_hit);
    RUN(probe_nonhits);
    RUN(probe_no_provider);
    RUN(probe_bad_requests);
    RUN(probe_bad_hits);
    RUN(probe_edges);
    RUN(probe_support);
    RUN(place_slots);
    RUN(place_slot_errors);
    RUN(native_fake_success);
    RUN(native_no_host);
    RUN(native_after_shutdown);
    RUN(native_missing_capability);
    RUN(native_null_invoke);
    RUN(native_bad_args);
    RUN(native_failure_status);
    RUN(native_query_failure);
    RUN(sample_host_clock);
    RUN(native_runtime_motion);
    RUN(native_tick_without_native);
    if (failed) {
        printf("HOST TESTS FAILED: %u of %u cases, %u checks\n", failed, cases, checks);
        return 1;
    }
    printf("HOST TESTS OK: %u cases, %u checks\n", cases, checks);
    return 0;
}
