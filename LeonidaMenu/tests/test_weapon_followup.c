#include "fx.h"
#include "weapon_ballistics.h"
#include "weapon_menu.h"
#include <assert.h>

#define SHOT 0x70392e0u
#define CAM 0x6f1b410u
#define START 0x70d06f0u
#define RESULT 0x70cf0a0u
#define LOOKUP 0x1ed7be0u
#define PROJECTILE 0x6fc89d0u
#define EXPLOSION 0x6f54b00u
#define VISIBLE 0x718aa10u
#define ASSET 0x1fef3cbdu

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count;
extern void fx_host_reset(void);
extern FxEntity fx_host_player;
extern FxVec3 fx_host_player_pos;
void fx_record_native(uintptr_t, const uint64_t*, int, uint64_t[4]);
WeaponMenuState g_weapon;
uint32_t g_padButtons;
static int shooting, hit = 1, asset = 1;
static float hit_y = 40;

uint32_t fx_read32(uintptr_t addr)
{
    assert(addr == 0xdc26980u || addr == 0xdc26984u || addr == 0xdc26988u);
    return (uint32_t)fx_float(addr == 0xdc26984u ? 1.0f : 0.0f);
}

uint64_t fx_read64(uintptr_t addr)
{
    (void)addr;
    assert(0 && "ballistics must not read an entity record");
    return 0;
}

uint64_t fx_call(uintptr_t h, const uint64_t* args, int n)
{
    fx_record_native(h, args, n, 0);
    return (uint64_t)asset;
}

void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4])
{
    fx_record_native(h, a, n, out);
    if (!out) return;
    switch (h) {
    case CAM: out[0] = fx_xy(1,2); out[1] = fx_float(3); break;
    case SHOT: out[0] = (uint64_t)shooting; break;
    case START: out[0] = 17; break;
    case RESULT:
        assert(n == 6 && a[0] == 17 && a[5] == 0);
        *(uint32_t*)(uintptr_t)a[1] = (uint32_t)hit;
        ((uint64_t*)(uintptr_t)a[2])[0] = fx_xy(1,hit_y);
        ((uint64_t*)(uintptr_t)a[2])[1] = fx_float(3);
        out[0] = 2;
        break;
    }
}

static void call(int i, uintptr_t h, int n, const uint64_t* args)
{
    assert(i < fx_host_count && fx_host_calls[i].handler == h && fx_host_calls[i].slots == n);
    for (int j = 0; args && j < n; ++j) assert(fx_host_calls[i].args[j] == args[j]);
}

static void tick(uint32_t frame, int blocked)
{
    fx_host_reset();
    weapon_ballistics_tick(frame, blocked);
}

int main(void)
{
    fx_host_player_pos = (FxVec3){1,2,3};
    const uint64_t ped[] = {0x1111,0x2222};
    const uint64_t ray[] = {fx_xy(1,2.5f),fx_float(3),fx_xy(1,302),fx_float(3),31,0x1111,0x2222,0};
    const uint64_t projectile[] = {fx_xy(1,40),fx_float(43),fx_xy(1,40),fx_float(3),100,1,ASSET,
                                   0x1111,0x2222,1,fx_float(-1),1};
    const uint64_t explosion[] = {0x1111,0x2222,fx_xy(1,40),fx_float(3),0,fx_float(1),1,0,0};
    tick(0,0); assert(fx_host_count == 0);
    g_weapon.airstrikeGun = 1;
    tick(1,0); assert(fx_host_count == 1); call(0,SHOT,2,ped);
    shooting = 1; hit = 0;
    tick(2,0); assert(fx_host_count == 4);
    hit = 1; hit_y = 12;
    tick(3,0); assert(fx_host_count == 4); /* exactly 10m is too close */
    hit_y = 40;
    tick(5,1); assert(fx_host_count == 0);
    tick(6,0); assert(fx_host_count == 6);
    call(0,SHOT,2,ped); call(1,CAM,0,0); call(2,START,8,ray); call(3,RESULT,6,0);
    call(4,LOOKUP,1,(uint64_t[]){ASSET}); call(5,PROJECTILE,12,projectile);
    tick(19,0); assert(fx_host_count == 0); /* no second strike while pending */
    shooting = 0;
    tick(20,0); assert(fx_host_count == 1); call(0,EXPLOSION,9,explosion);
    tick(21,0); assert(fx_host_count == 1); call(0,SHOT,2,ped);
    shooting = 1;
    tick(22,0); assert(fx_host_count == 6);
    g_weapon.airstrikeGun = 0;
    tick(36,0); assert(fx_host_count == 0); /* disable cancels pending second effect */
    g_weapon.airstrikeGun = 1;
    tick(38,0); assert(fx_host_count == 6);
    fx_host_player = (FxEntity){{33,44}};
    shooting = 0;
    tick(52,0); assert(fx_host_count == 1); call(0,SHOT,2,(uint64_t[]){33,44});
    g_weapon.airstrikeGun = 0;
    g_weapon.invisibleWeapon = 1;
    tick(53,0); assert(fx_host_count == 1); call(0,VISIBLE,5,(uint64_t[]){33,44,0,0,0});
    tick(54,0); assert(fx_host_count == 0);
    fx_host_player = (FxEntity){{55,66}};
    tick(55,0); assert(fx_host_count == 2);
    call(0,VISIBLE,5,(uint64_t[]){33,44,1,0,0}); call(1,VISIBLE,5,(uint64_t[]){55,66,0,0,0});
    tick(60,0); assert(fx_host_count == 1); call(0,VISIBLE,5,(uint64_t[]){55,66,0,0,0});
    fx_host_player = (FxEntity){{0,0}};
    g_weapon.invisibleWeapon = 0;
    tick(61,1); assert(fx_host_count == 1); call(0,VISIBLE,5,(uint64_t[]){55,66,1,0,0});
    tick(62,0); assert(fx_host_count == 0);
    fx_host_player = (FxEntity){{0x1111,0x2222}};
    g_weapon.airstrikeGun = 1;
    shooting = 1; asset = 0;
    tick(63,0); assert(fx_host_count == 5); call(4,LOOKUP,1,(uint64_t[]){ASSET});
    tick(76,0); assert(fx_host_count == 0);
    tick(77,1); assert(fx_host_count == 1); call(0,EXPLOSION,9,explosion);
    return 0;
}
