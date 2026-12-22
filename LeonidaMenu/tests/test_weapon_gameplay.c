#include "fx.h"
#include "weapon_gameplay.h"
#include "weapon_menu.h"
#include <assert.h>
#include <stddef.h>

#define SHOT 0x70392e0u
#define CAM 0x6f1b410u
#define AIM 0x707db30u
#define START 0x70d06f0u
#define RESULT 0x70cf0a0u
#define EXPLODE 0x6f54b00u
#define SET 0x6f87970u
#define LEVEL 0x6f88150u
#define CLEAR 0x6f84040u

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count;
extern void fx_host_reset(void);
extern FxEntity fx_host_player;
extern FxVec3 fx_host_player_pos;
void fx_record_native(uintptr_t, const uint64_t*, int, uint64_t[4]);
WeaponMenuState g_weapon;
uint32_t g_padButtons;
static uint32_t held_hash;
static int shooting, aiming, ray_status = 2, hit = 1, ray_id = 17;
static float hit_y = 40;
static int reads, hp, damaged;
static uint32_t generation = 0x1234;
static uint8_t object_type = 3;
static uint64_t object_link = 0x12345000;
static int resolve_ok = 1, model_ok = 1, ped_ok = 1;
static FxEntity target, vehicle;

uint64_t fx_call(uintptr_t h, const uint64_t* a, int n)
{
    assert(n == 1);
    if (h == 0xaccc70u) {
        const FxEntity* entity = (const FxEntity*)(uintptr_t)a[0];
        assert(entity->slot[0] == target.slot[0] && entity->slot[1] == target.slot[1]);
        return resolve_ok ? 0x100000 : 0;
    }
    assert(a[0] == generation);
    if (h == 0x4226d0u) return model_ok;
    assert(h == 0x897140u);
    return ped_ok;
}

uint64_t fx_read64(uintptr_t addr)
{
    assert(addr == 0x100038);
    return object_link;
}

uint32_t fx_read32(uintptr_t addr)
{
    if (addr == 0x100030) return 0xabcd0000u | object_type;
    if (addr == 0x10009c) return generation;
    assert(addr == 0xdc26980u + (uint32_t)(reads++ % 3) * 4);
    return (uint32_t)fx_float(addr == 0xdc26984u ? 1.0f : 0.0f);
}

void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4])
{
    fx_record_native(h, a, n, out);
    if (h == 0x717d7e0u) {
        assert(n == 5 && a[0] == 0x1111 && a[1] == 0x2222 && !a[3] && !a[4]);
        *(uint32_t*)(uintptr_t)a[2] = held_hash;
    }
    if (!out) return;
    switch (h) {
    case 0x7046ca0: assert(n == 2 && a[0] == 0x1111); out[0] = target.slot[0]; out[1] = target.slot[1]; break;
    case 0x6f5d3f0: assert(n == 2 && a[0] == 33); out[0] = hp; break;
    case 0x6f6fcf0: assert(n == 6 && a[0] == 33 && a[1] == 44 && a[2] == 0x1111 && a[3] == 0x2222);
                    out[0] = damaged; break;
    case CAM: out[0] = fx_xy(1.0f, 2.0f); out[1] = fx_float(3.0f); break;
    case SHOT: out[0] = shooting; break;
    case AIM: out[0] = aiming; break;
    case START: out[0] = (uint32_t)ray_id; break;
    case 0x6eeeb50u: out[0] = vehicle.slot[0]; out[1] = vehicle.slot[1]; break;
    case RESULT:
        assert(n == 6);
        assert(a[0] == 17 && a[5] == 0);
        *(uint32_t*)(uintptr_t)a[1] = (uint32_t)hit;
        ((uint64_t*)(uintptr_t)a[2])[0] = fx_xy(1.0f, hit_y);
        ((uint64_t*)(uintptr_t)a[2])[1] = fx_float(3.0f);
        *(FxEntity*)(uintptr_t)a[4] = target;
        out[0] = ray_status;
        break;
    }
}

static void call(int i, uintptr_t h, int n, const uint64_t* args)
{
    assert(i < fx_host_count && fx_host_calls[i].handler == h && fx_host_calls[i].slots == n);
    for (int j = 0; args && j < n; ++j) assert(fx_host_calls[i].args[j] == args[j]);
}

static void tick(uint32_t frame, int blocked, int expected)
{
    fx_host_reset();
    assert(weapon_gameplay_tick(frame, blocked, 0) == 0);
    assert(fx_host_count == expected);
}

static void test_new_impact_rows(void)
{
    fx_host_player = (FxEntity){{0x1111,0x2222}};
    g_weapon.oneShotKill = 1;
    target = (FxEntity){{33,44}};
    tick(40,0,1); /* not shooting */
    shooting = 1;
    tick(41,1,0); /* menu or text input */
    ray_status = 1;
    tick(42,0,4); /* pending trace */
    ray_status = 2;
    hit = 0;
    tick(43,0,4); /* miss */
    hit = 1;
    resolve_ok = 0;
    tick(44,0,4);
    resolve_ok = 1;
    object_type = 2;
    tick(45,0,4); /* non-ped */
    object_type = 3;
    model_ok = 0;
    tick(46,0,4);
    model_ok = 1;
    ped_ok = 0;
    tick(47,0,4);
    ped_ok = 1;
    object_link++;
    tick(48,0,4); /* unaligned link */
    object_link--;
    target = fx_host_player;
    tick(49,0,4); /* do not target the player */
    target = (FxEntity){{33,44}};
    tick(50,0,5);
    call(4,0x6f5e690u,7,(uint64_t[]){33,44,0,0x1111,0x2222,0,0});
    g_weapon.oneShotKill = 0;
    tick(51,0,0);

    g_weapon.teleportGun = 1;
    tick(52,0,6);
    call(4,0x6eeeb50u,3,(uint64_t[]){0x1111,0x2222,0});
    call(5,0x6f753e0u,8,(uint64_t[]){0x1111,0x2222,fx_xy(1,40),fx_float(4),0,0,0,0});
    tick(53,0,1); /* held fire, no second teleport */
    shooting = 0;
    tick(54,0,1);
    vehicle = (FxEntity){{55,66}};
    shooting = 1;
    tick(55,0,6);
    call(5,0x6f753e0u,8,(uint64_t[]){55,66,fx_xy(1,40),fx_float(4),0,0,0,0});
    shooting = 0;
    tick(56,0,1);
    shooting = 1;
    hit = 0;
    tick(57,0,4); /* no hit, no warp */
    g_weapon.teleportGun = 0;
    tick(58,0,0);
}

static void test_rapid_fire(void)
{
    const uint64_t projectile = 0x6fc89d0u;
    uint64_t args[12] = {fx_xy(1,3.2f),fx_float(3.6f),fx_xy(1,40),fx_float(3),
                         30,1,0x7115d13au,0x1111,0x2222,1,fx_float(-1),1};
    g_weapon.rapidFire = 1;
    held_hash = 0x63701876u; /* flag byte 0x08 */
    tick(60,0,0);
    g_padButtons = 1u << 9;
    tick(60,1,0);
    tick(61,0,1); /* ordinary cadence: odd ticks do not trace or fire */
    hit = 1;
    tick(62,0,5);
    call(4,projectile,12,args);
    ray_status = 1;
    tick(64,0,4); /* do not fire on a pending trace */
    ray_status = 2;
    hit = 0;
    args[2] = fx_xy(1,302);
    tick(66,0,5);
    call(4,projectile,12,args); /* completed miss: projected ray end */
    held_hash = 0xa856495au; /* flag byte 0x21, filtered out */
    tick(68,0,1);
    held_hash = 0x1234;
    tick(70,0,1);
    held_hash = 0x82ace2d4u; /* flag byte 0x0a: keep the actual hash, require range and six ticks */
    hit = 1;
    hit_y = 12;
    tick(72,0,4);
    hit_y = 40;
    args[2] = fx_xy(1,40);
    args[6] = 0x82ace2d4u;
    tick(73,0,5);
    call(4,projectile,12,args);
    tick(78,0,4);
    tick(79,0,5);
    call(4,projectile,12,args);
    g_padButtons = 0;
    tick(80,0,0);
    g_weapon.rapidFire = 0;
}

static void test_gravity(void)
{
    g_weapon = (WeaponMenuState){.gravityGun=1, .grabReach=20, .launchPower=5, .pullInOut=1};
    g_padButtons = 0x200; hit = 1; ray_status = 2; hit_y = 40;
    target = (FxEntity){{33,44}}; vehicle = (FxEntity){{0,0}};
    object_type = 3; resolve_ok = model_ok = ped_ok = 1;
    fx_host_player_pos = (FxVec3){1,40,3};
    tick(70,0,4); /* no acquisition beyond selected reach */
    g_weapon.grabReach = 100;
    tick(71,0,0); /* no retarget until a new R2 edge */
    g_padButtons = 0; tick(72,0,0);
    g_padButtons = 0x200; tick(73,0,5);
    call(4,0x6f61490,4,(uint64_t[]){33,44,0,0});
    assert(weapon_gravity_filter(0xe01, 0) == 0x201 && weapon_gravity_filter(0xe01, 1) == 0xe01);
    g_padButtons |= 0x800; tick(74,0,3);
    call(2,0x6f61490,4,(uint64_t[]){33,44,fx_xy(0,2),0});
    g_padButtons = 0x600; tick(75,0,3);
    call(2,0x6f61490,4,(uint64_t[]){33,44,0,0});
    g_padButtons = 0; tick(76,0,3);
    call(2,0x6f61490,4,(uint64_t[]){33,44,fx_xy(0,50),fx_float(2)});
    tick(77,0,0);
    g_padButtons = 0x200; tick(78,0,5);
    resolve_ok = 0; tick(79,0,2); /* stale handle: no force */
    g_padButtons = 0; tick(80,0,0); resolve_ok = 1;
    g_padButtons = 0x200; tick(81,0,5);
    tick(82,1,0); g_padButtons = 0; tick(83,0,0); /* no release on menu */
    g_padButtons = 0x200; tick(84,0,5);
    fx_host_player.slot[1]++; g_padButtons = 0; tick(85,0,0);
    fx_host_player.slot[1]--;
    g_padButtons = 0x200; vehicle = target; tick(86,0,1); /* occupied */
    g_weapon.gravityGun = 0; tick(87,0,0);
}

static void test_melee(void)
{
    g_weapon = (WeaponMenuState){.superPunch=1, .punchPower=15, .explosivePunch=1, .oneHitMelee=1};
    g_padButtons = 0; vehicle = (FxEntity){{0,0}}; hp = 100;
    held_hash = 0xa2719263;
    tick(90,0,3); /* only the target and health baseline */
    hp = 95; tick(91,0,4); /* another damage owner */
    damaged = 1; tick(92,0,3); /* no new health loss */
    hp = 85; held_hash = 0x12345678; tick(93,0,5); /* not melee */
    hp = 75; held_hash = 0xa2719263; tick(94,0,7);
    call(5,0x6f5e690,7,(uint64_t[]){33,44,0,0x1111,0x2222,0,0});
    call(6,EXPLODE,9,(uint64_t[]){0x1111,0x2222,fx_xy(1,40),fx_float(3),0,fx_float(1),1,0,fx_float(.4f)});
    for (unsigned i = 95; i < 99; ++i) {
        tick(i,0,4); /* same damage is never re-applied */
        call(3,0x6f61490,4,(uint64_t[]){33,44,0,fx_float(12)});
    }
    tick(99,0,3);
    hp = 65; tick(100,1,0); tick(101,0,3);
    ++generation; hp = 61; tick(102,0,3); /* reused handle: establish fresh baseline */
    g_weapon.explosivePunch = g_weapon.oneHitMelee = 0;
    g_weapon.punchPower = 1;
    hp = 60; tick(103,0,5);
    tick(104,0,4);
    call(3,0x6f61490,4,(uint64_t[]){33,44,0,fx_float(3)});
    target = fx_host_player; tick(105,0,2); /* ignore self */
    g_weapon = (WeaponMenuState){0}; tick(106,0,0);
}

int main(void)
{
    fx_host_player_pos = (FxVec3){1,2,3};
    const uint64_t ped[] = {0x1111,0x2222};
    const uint64_t ray[] = {fx_xy(1,2.5f),fx_float(3),fx_xy(1,302),fx_float(3),31,0x1111,0x2222,0};
    uint64_t explosion[] = {0x1111,0x2222,fx_xy(1,40),fx_float(3),1,fx_float(1),1,0,fx_float(0.3f)};
    assert(weapon_gameplay_tick(1,0,0) == 0 && fx_host_count == 0 && reads == 0);
    g_weapon.explosiveBullets = 2;
    assert(weapon_gameplay_tick(2,0,0) == 0);
    call(0, SHOT, 2, ped); assert(fx_host_count == 1 && reads == 0);
    shooting = 1;
    fx_host_reset(); weapon_gameplay_tick(3,0,0);
    assert(fx_host_count == 5 && reads == 3);
    call(0,SHOT,2,ped); call(1,CAM,0,0); call(2,START,8,ray); call(3,RESULT,6,0); call(4,EXPLODE,9,explosion);
    fx_host_reset(); weapon_gameplay_tick(4,0,0); assert(fx_host_count == 1);
    ray_status = 1;
    fx_host_reset(); weapon_gameplay_tick(6,0,0); assert(fx_host_count == 4);
    ray_status = 2; hit_y = 7; /* type 2 has minimum distance 3 + 2, strict greater-than */
    fx_host_reset(); weapon_gameplay_tick(7,0,0); assert(fx_host_count == 4);
    hit_y = 40; hit = 0;
    fx_host_reset(); weapon_gameplay_tick(8,0,0); assert(fx_host_count == 4);
    hit = 1; ray_id = 0;
    fx_host_reset(); weapon_gameplay_tick(9,0,0); assert(fx_host_count == 3);
    ray_id = 17; g_weapon.explosiveBullets = 29;
    fx_host_reset(); weapon_gameplay_tick(10,0,0); assert(fx_host_count == 0);
    g_weapon.explosiveBullets = 28;
    explosion[4] = 20;
    weapon_gameplay_tick(11,0,0); call(4,EXPLODE,9,explosion);
    g_weapon.explosiveBullets = 0;
    g_weapon.nightVisionAim = 1; g_weapon.slowMoAim = 1;
    aiming = 1;
    fx_host_reset(); assert(weapon_gameplay_tick(12,0,0) == 1 && fx_host_count == 3);
    call(0,AIM,1,(uint64_t[]){0}); call(1,SET,1,(uint64_t[]){0x8655eac1});
    call(2,LEVEL,1,(uint64_t[]){fx_float(1)});
    fx_host_reset(); assert(weapon_gameplay_tick(13,0,0) == 1 && fx_host_count == 1);
    fx_host_reset(); assert(weapon_gameplay_tick(14,1,0) == 0 && fx_host_count == 1);
    call(0,CLEAR,0,0);
    fx_host_reset(); assert(weapon_gameplay_tick(15,0,1) == 1 && fx_host_count == 1);
    fx_host_reset(); weapon_gameplay_tick(16,0,0); assert(fx_host_count == 3);
    weapon_gameplay_postfx_override();
    aiming = 0;
    fx_host_reset(); assert(weapon_gameplay_tick(17,0,0) == 0 && fx_host_count == 1);
    g_weapon.nightVisionAim = 0; g_weapon.slowMoAim = 2;
    fx_host_reset(); assert(weapon_gameplay_tick(18,0,0) == 1); call(0,SHOT,2,ped);
    shooting = 0;
    assert(weapon_gameplay_tick(32,0,0) == 1);
    assert(weapon_gameplay_tick(33,0,0) == 0);
    g_weapon.slowMoAim = 0;
    fx_host_player = (FxEntity){{0,0}};
    fx_host_reset(); assert(weapon_gameplay_tick(34,0,0) == 0 && fx_host_count == 0);
    test_new_impact_rows();
    test_rapid_fire();
    test_gravity();
    test_melee();
    return 0;
}
