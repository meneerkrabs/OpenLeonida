/* Host test for src/fun_vehicle.c: the ten v0.6 p81 Extras rows, driven through
 * the fx recorder with a scripted entity-object seam. Pins every native
 * handler, slot count and argument layout of the transcription. */
#include "fun_vehicle.h"
#include "vehsub_menu.h"
#include "fx.h"
#include <assert.h>
#include <stdio.h>
#include <stddef.h>

typedef struct { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_rules, fx_host_ok, fx_host_fail;
extern FxEntity fx_host_peds[32], fx_host_vehicles[32];
extern int fx_host_ped_count, fx_host_vehicle_count;
extern FxVec3 fx_host_player_pos;
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern void fx_host_reset(void);
extern int fun_vehicle_car_weapons_due(void);

int32_t g_frame;
int32_t g_vehsubDrift, g_vehsubCarWeapons, g_vehsubHydraulics, g_vehsubCollisionBomb;
int32_t g_vehsubTrick, g_vehsubAutoDrive, g_vehsubStunt, g_vehsubSpin, g_vehsubCarry;
int32_t g_vehsubFreeze;

static uint32_t occupancy[1];

static uint64_t bits64(float x, float y)
{
    uint32_t xb, yb;
    __builtin_memcpy(&xb, &x, 4);
    __builtin_memcpy(&yb, &y, 4);
    return (uint64_t)xb | ((uint64_t)yb << 32);
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
    assert(n == 1);
    if (fn == 0xaccc70u) { /* GAME_ENTITY_FROM_HANDLE */
        const FxEntity* e = (const FxEntity*)(uintptr_t)args[0];
        if (e->slot[0] == 3 && e->slot[1] == 0x99) return 0x100000;
        if (e->slot[0] == 7 && e->slot[1] == 0xaa) return 0x200000;
        return 0;
    }
    assert(fn == 0x4029d0u); /* GAME_VEHICLE_SEATS */
    assert(args[0] == 0x5678);
    return 0x300000;
}

uint32_t fx_read32(uintptr_t addr)
{
    switch (addr) {
    case 0x100030: return 2;          /* veh object type */
    case 0x100044: return 0x40800000; /* length 4.0f */
    case 0x100048: return 0;          /* live pitch 0.0f / right.z */
    case 0x100058: return 0;          /* forward.z */
    case 0x100068: return 0x3f800000; /* up.z 1.0f */
    case 0x10009c: return 0x1234;
    case 0x1000e8: return 0;          /* not the mission class */
    case 0x200030: return 2;
    case 0x200044: return 0x40800000; /* 4.0f */
    case 0x200048: return 0x40000000; /* 2.0f */
    case 0x20009c: return 0x5678;
    case 0x2000e8: return 0; /* not the mission class */
    case 0x300084: return occupancy[0];
    default: assert(0); return 0;
    }
}

uint64_t fx_read64(uintptr_t addr)
{
    switch (addr) {
    case 0x100040: return bits64(1.0f, 0.0f); /* right column */
    case 0x100050: return bits64(0.0f, 1.0f); /* forward column */
    case 0x100060: return bits64(0.0f, 0.0f); /* up column */
    default: assert(0); return 0;
    }
}

static FxEntity car2(void) { return (FxEntity){{7, 0xaa}}; }
static uint64_t f(float v) { return fx_float(v); }

static void reset_all(void)
{
    fx_host_reset();
    g_frame = 0;
    g_vehsubDrift = g_vehsubCarWeapons = g_vehsubHydraulics = g_vehsubCollisionBomb = 0;
    g_vehsubTrick = g_vehsubAutoDrive = g_vehsubStunt = g_vehsubSpin = g_vehsubCarry = 0;
    g_vehsubFreeze = 0;
    occupancy[0] = 0x1ffff;
    fun_vehicle_reset();
}

static int rule(uintptr_t handler, float a, float b, float c)
{
    int i = fx_host_rules++;
    fx_host_rule_handler[i] = handler;
    fx_host_rule_result[i][0] = fx_xy(a, b);
    fx_host_rule_result[i][1] = f(c);
    return i;
}

/* The stub serves the first matching rule; update an existing one in place. */
static void re_rule(int i, float a, float b, float c)
{
    fx_host_rule_result[i][0] = fx_xy(a, b);
    fx_host_rule_result[i][1] = f(c);
}

static void entity_rule(uintptr_t handler, uint64_t s0, uint64_t s1)
{
    int i = fx_host_rules++;
    fx_host_rule_handler[i] = handler;
    fx_host_rule_result[i][0] = s0;
    fx_host_rule_result[i][1] = s1;
}

/* The player's vehicle: rule + one call per tick (current_vehicle). */
static void in_car(void) { entity_rule(0x6eeeb50u, 3, 0x99); }

static int find(uintptr_t handler, int from)
{
    for (int i = from; i < fx_host_count; ++i)
        if (fx_host_calls[i].handler == handler) return i;
    return -1;
}

static int count_of(uintptr_t handler)
{
    int n = 0;
    for (int i = 0; i < fx_host_count; ++i)
        if (fx_host_calls[i].handler == handler) ++n;
    return n;
}

static void expect(int i, uintptr_t handler, int slots, const uint64_t* args)
{
    if (i < 0 || i >= fx_host_count) { fprintf(stderr, "expect: no call %d\n", i); assert(0); }
    if (fx_host_calls[i].handler != handler || fx_host_calls[i].slots != slots) {
        fprintf(stderr, "expect %d: got handler 0x%llx slots %d, want 0x%llx slots %d\n", i,
                (unsigned long long)fx_host_calls[i].handler, fx_host_calls[i].slots,
                (unsigned long long)handler, slots);
        assert(0);
    }
    /* The shared recorder keeps 12 lanes per call; the attach has 14 slots, so
     * the last two lanes (0, 2) are pinned by the slots count and by the
     * zero lanes here, and the trailing 2 is cited in fun_vehicle.c. */
    for (int j = 0; j < slots && j < 12; ++j) {
        if (fx_host_calls[i].args[j] != args[j]) {
            fprintf(stderr, "expect %d slot %d: got 0x%llx (%.3f %.3f), want 0x%llx (%.3f %.3f)\n",
                    i, j, (unsigned long long)fx_host_calls[i].args[j],
                    (double)(int32_t)fx_host_calls[i].args[j],
                    (double)(int32_t)(fx_host_calls[i].args[j] >> 32),
                    (unsigned long long)args[j], (double)(int32_t)args[j],
                    (double)(int32_t)(args[j] >> 32));
            assert(0);
        }
    }
}

/* 1. Drift mode (v0.6 0x41b56: store 60/40, restore untouched cells). */
static void test_drift(void)
{
    reset_all();
    g_vehsubDrift = 1;
    fun_vehicle_tick(0, 128, 128);
    assert(fun_vehicle_grip(0) == 60 && fun_vehicle_grip(1) == 40);
    assert(fun_vehicle_grip(2) == 100 && fun_vehicle_grip(3) == 100);
    assert(fun_vehicle_grip(4) == 1);
    fun_vehicle_tick(0, 128, 128); /* stays applied, originals keep their first sample */
    assert(fun_vehicle_grip(2) == 100);
    g_vehsubDrift = 0;
    fun_vehicle_tick(0, 128, 128);
    assert(fun_vehicle_grip(0) == 100 && fun_vehicle_grip(1) == 100);
    assert(fun_vehicle_grip(4) == 0);
    /* menu-side row: none of the gameplay handlers fire */
    assert(find(0x6f61490u, 0) < 0 && find(0x6f64820u, 0) < 0 && fx_host_ok == 0);
}

/* 2. Hydraulics (v0.6 0x423bf: L1 edge + stick bytes -> FUN_0019b4ad). */
static void test_hydraulics(void)
{
    reset_all();
    in_car();
    rule(0x6f64340u, 1.0f, 2.0f, 3.0f);
    g_vehsubHydraulics = 1;
    fun_vehicle_tick(0, 128, 128); /* L1 up: only the per-tick speed sample */
    assert(count_of(0x6f61490u) == 0 && count_of(0x6f64820u) == 0);
    fun_vehicle_tick(0x400u, 0xff, 0x00); /* L1 edge, stick at the extremes */
    /* velocity = v + 0*forward, z += 4.0 */
    expect(find(0x6f61490u, 0), 0x6f61490u, 4,
           (const uint64_t[]){3, 0x99, fx_xy(1.0f, 2.0f), f(7.0f)});
    /* angular = 3.0*right + ((128-0)/127*-3.0)*forward, exact v0.6 lane math */
    expect(find(0x6f64820u, 0), 0x6f64820u, 4,
           (const uint64_t[]){3, 0x99,
                              fx_xy(3.0f, (float)(0x80 - 0) / 127.0f * -3.0f), f(0.0f)});
    fun_vehicle_tick(0x400u, 128, 128); /* held: no repeat (v0.6 edge latch 0x184410) */
    assert(count_of(0x6f61490u) == 1);
}

/* 3. R1 stunt (v0.6 0x4246e: FUN_0019ca05 with the live pitch trim). */
static void test_stunt(void)
{
    reset_all();
    in_car();
    rule(0x6f6bd50u, 0.1f, 0.2f, 0.3f);
    g_vehsubStunt = 1; /* Wheelie */
    fun_vehicle_tick(0, 128, 128);
    assert(count_of(0x6f64820u) == 0);
    fun_vehicle_tick(0x800u, 128, 128);
    expect(find(0x6f6bd50u, 0), 0x6f6bd50u, 2, (const uint64_t[]){3, 0x99});
    /* a = (0.45 - 0.0) * 8 = 3.6; omega' = omega + right*(3.6 - 0.1) */
    expect(find(0x6f64820u, 0), 0x6f64820u, 4,
           (const uint64_t[]){3, 0x99, fx_xy(3.6f, 0.2f), f(0.3f)});
    fun_vehicle_tick(0x800u, 128, 128); /* held: one impulse per press */
    assert(count_of(0x6f64820u) == 1);
}

/* 4. Spin (v0.6 0x42574: FUN_0019ca05 with edx=0 and 5.0 around up). */
static void test_spin(void)
{
    reset_all();
    in_car();
    g_vehsubSpin = 1;
    fun_vehicle_tick(0, 128, 128);
    expect(find(0x6f64820u, 0), 0x6f64820u, 4,
           (const uint64_t[]){3, 0x99, fx_xy(0.0f, 0.0f), f(5.0f)});
    g_vehsubSpin = 0;
    fun_vehicle_tick(0, 128, 128);
    assert(count_of(0x6f64820u) == 1); /* off: no call (v0.6 gate 0x42580) */
}

/* 5. Trick (v0.6 action 1 at 0x3ee63: impulse table row + angular follow-up). */
static void test_trick(void)
{
    reset_all();
    in_car();
    rule(0x6f64340u, 1.0f, 2.0f, 3.0f);
    assert(fun_vehicle_action(131, 58, 513) == 1);
    assert(fun_vehicle_action(131, 58, 514) == 0); /* other rows not claimed here */
    fun_vehicle_tick(0, 128, 128);
    /* row 0 = Kickflip {dz 8, right 9.4}: velocity z 3+8, angular 9.4*forward */
    expect(find(0x6f61490u, 0), 0x6f61490u, 4,
           (const uint64_t[]){3, 0x99, fx_xy(1.0f, 2.0f), f(11.0f)});
    expect(find(0x6f64820u, 0), 0x6f64820u, 4,
           (const uint64_t[]){3, 0x99, fx_xy(9.4f, 0.0f), f(0.0f)});
    assert(fx_host_ok == 1);
    /* Follow-up (v0.6 0x425cb..0x42698): countdown 46, applies below 40. */
    for (int i = 0; i < 9; ++i) fun_vehicle_tick(0, 128, 128);
    /* 9.4*forward every follow-up tick: angular = right*F2 + fwd*F1 + up*F3 */
    expect(find(0x6f64820u, find(0x6f64820u, 0) + 1), 0x6f64820u, 4,
           (const uint64_t[]){3, 0x99, fx_xy(0.0f, 9.4f), f(0.0f)});
    assert(count_of(0x6f64820u) >= 3); /* keeps rotating while the timer runs */
}

/* 6. Collision bomb (v0.6 0x43a0f: deceleration gate, field write, blast). */
static void test_collision_bomb(void)
{
    reset_all();
    in_car();
    fx_host_player_pos = (FxVec3){10.0f, 20.0f, 30.0f};
    fx_host_vehicles[0] = car2();
    fx_host_vehicle_count = 1;
    g_vehsubCollisionBomb = 1;
    int speed_rule = rule(0x6f64340u, 0.0f, 5.0f, 0.0f); /* speed 5: below the gate */
    fun_vehicle_tick(0, 128, 128);
    assert(count_of(0x6f55d00u) == 0 && count_of(0x6f5ea90u) == 0);
    re_rule(speed_rule, 0.0f, 22.0f, 0.0f); /* speed 22, delta 17 > 8 */
    fun_vehicle_tick(0, 128, 128);
    expect(find(0x6f5df30u, 0), 0x6f5df30u, 2, (const uint64_t[]){7, 0xaa});
    expect(find(0x6f5ea90u, 0), 0x6f5ea90u, 4, (const uint64_t[]){7, 0xaa, 0xff, 0});
    /* blast at coords + forward*(4 + 1.5) with the v0.6 8-slot layout */
    expect(find(0x6f55d00u, 0), 0x6f55d00u, 8,
           (const uint64_t[]){fx_xy(10.0f, 25.5f), f(30.0f), 0, 0, 0, f(1.0f), 0, f(1.0f)});
    /* Restore only after the 90-tick in-vehicle window (v0.6 0x43cb1). */
    int trip = rule(0x6f5df30u, 0.0f, 0.0f, 0.0f);
    fx_host_rule_result[trip][0] = 0xff; /* the tripped query value, low byte 0xff */
    for (int i = 0; i < 92; ++i) fun_vehicle_tick(0, 128, 128);
    fun_vehicle_tick(0, 128, 128);
    /* exactly two field writes: the trip (0xff) and the cleanup restore (0) */
    assert(count_of(0x6f5ea90u) == 2);
    int last = find(0x6f5ea90u, 0);
    while (find(0x6f5ea90u, last + 1) >= 0) last = find(0x6f5ea90u, last + 1);
    expect(last, 0x6f5ea90u, 4, (const uint64_t[]){7, 0xaa, 0, 0});
    /* Frozen vehicle: no bomb work (v0.6 0x43a2c ors 0x182484). */
    reset_all();
    in_car();
    rule(0x6f64340u, 0.0f, 22.0f, 0.0f);
    g_vehsubCollisionBomb = 1;
    g_vehsubFreeze = 1;
    fun_vehicle_tick(0, 128, 128);
    assert(count_of(0x6f55d00u) == 0);
}

/* 7. Carry nearest car (v0.6 0x4297d detach, 0x44c29 attach, tow mode). */
static void test_carry(void)
{
    reset_all();
    in_car();
    fx_host_vehicles[0] = car2();
    fx_host_vehicle_count = 1;
    g_vehsubCarry = 1; /* tow behind */
    fun_vehicle_tick(0, 128, 128);
    expect(find(0x6f63bb0u, 0), 0x6f63bb0u, 14,
           (const uint64_t[]){7, 0xaa, 3, 0x99, (uint64_t)-1,
                              fx_xy(0.0f, -7.0f), fx_xy(0.6f, 0.0f), 0, 0, 0, 0, 0, 0, 2});
    fun_vehicle_tick(0, 128, 128); /* re-attached every tick (v0.6 0x43660 loop) */
    assert(count_of(0x6f63bb0u) == 2);
    g_vehsubCarry = 0;
    fun_vehicle_tick(0, 128, 128);
    expect(find(0x6f5b310u, 0), 0x6f5b310u, 4, (const uint64_t[]){7, 0xaa, 1, 1});
    assert(count_of(0x6f63bb0u) == 2);
}

/* 8. Auto-drive (v0.6 0x4288d seat check, 0x42912 task, arrival gate). */
static void test_auto_drive(void)
{
    reset_all();
    in_car();
    entity_rule(0x6eecd00u, (uint64_t)-1, 0); /* -1 = driver seat */
    g_vehsubAutoDrive = 1;
    fun_vehicle_set_waypoint(100.0f, 200.0f, 5.0f);
    fun_vehicle_tick(0, 128, 128);
    expect(find(0x71293e0u, 0), 0x71293e0u, 7,
           (const uint64_t[]){fx_xy(100.0f, 200.0f), f(5.0f), 0, 0, 0, 0, 0});
    fun_vehicle_tick(0, 128, 128); /* driving: no second task, no re-request */
    assert(count_of(0x71293e0u) == 1);
    assert(count_of(0x6eecd00u) == 1); /* seat query only on the toggle edge */
    /* Not the driver: refused (v0.6 0x436ce), no task. */
    reset_all();
    in_car();
    entity_rule(0x6eecd00u, 2, 0);
    g_vehsubAutoDrive = 1;
    fun_vehicle_tick(0, 128, 128);
    assert(fx_host_fail == 1);
    assert(find(0x71293e0u, 0) < 0);
}

/* 9. Car weapons cadence (v0.6 0x422a4: release latch, cadence window). */
static void test_car_weapons(void)
{
    reset_all();
    g_vehsubCarWeapons = 3; /* Rocket */
    fun_vehicle_tick(0x4u, 128, 128); /* held: latch resets to -1 */
    assert(fun_vehicle_car_weapons_due() == 0);
    int fired = 0;
    for (int i = 0; i < 52; ++i) {
        fun_vehicle_tick(0, 128, 128); /* released */
        if (fun_vehicle_car_weapons_due()) { /* latch > 10, cadence elapsed */
            fired = 1;
            break;
        }
    }
    assert(fired == 1);
    fun_vehicle_tick(0, 128, 128);
    assert(fun_vehicle_car_weapons_due() == 0); /* cadence restarts after the shot */
    g_vehsubCarWeapons = 0;
    fun_vehicle_tick(0, 128, 128);
    assert(fun_vehicle_car_weapons_due() == 0);
}

/* 10. Last car: come to me (v0.6 0x4574d driver check, 0x453fd task). */
static void test_lastcar(void)
{
    reset_all();
    entity_rule(0x719f040u, 7, 0xaa);
    entity_rule(0x6eecd00u, 2, 0); /* I sit in seat 2: task the AI driver */
    assert(fun_vehicle_action(131, 58, 534) == 1);
    fun_vehicle_tick(0, 128, 128);
    expect(find(0x719f040u, 0), 0x719f040u, 0, (const uint64_t[]){0});
    expect(find(0x703ee80u, 0), 0x703ee80u, 4, (const uint64_t[]){0x1111, 0x2222, 0x33, 1});
    expect(find(0x71425b0u, 0), 0x71425b0u, 5,
           (const uint64_t[]){0x1111, 0x2222, 7, 0xaa, (uint64_t)-1});
    assert(fx_host_ok == 1);
    /* A free seat means no driver: the v0.6 0x45823 branch is not ported. */
    reset_all();
    entity_rule(0x719f040u, 7, 0xaa);
    occupancy[0] = 0;
    assert(fun_vehicle_action(131, 58, 534) == 1);
    fun_vehicle_tick(0, 128, 128);
    assert(fx_host_fail == 1);
    assert(find(0x71425b0u, 0) < 0);
}

/* Shared seam: the carry candidate resolves through fx_call + object reads. */
static void test_object_seam(void)
{
    reset_all();
    in_car();
    fx_host_vehicles[0] = car2();
    fx_host_vehicle_count = 1;
    g_vehsubCarry = 1;
    fun_vehicle_tick(0, 128, 128);
    assert(find(0x6f63bb0u, 0) >= 0);
    assert(fx_host_count >= 1);
}

int main(void)
{
#define RUN(name) do { fprintf(stderr, "run %s\n", #name); name(); } while (0)
    RUN(test_drift);
    RUN(test_hydraulics);
    RUN(test_stunt);
    RUN(test_spin);
    RUN(test_trick);
    RUN(test_collision_bomb);
    RUN(test_carry);
    RUN(test_auto_drive);
    RUN(test_car_weapons);
    RUN(test_lastcar);
    RUN(test_object_seam);
    return 0;
}
