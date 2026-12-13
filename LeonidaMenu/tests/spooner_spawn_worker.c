/* Host only: fx_host_stub.c records natives; these stubs model the raw ABI and pool. */
#include <stdio.h>
#include <string.h>
#include "spooner_spawn.h"
#include "spooner_effects.h"

extern void fx_host_reset(void);
extern struct { uint64_t handler; int slots; uint64_t args[12]; } fx_host_calls[256];
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern int fx_host_rules, fx_host_count, fx_host_ok, fx_host_fail;

#define MODEL UINT64_C(0x6c0da6b3a572b265)
#define OBJECT_ID 0x480021u /* generation=1, class=4, index=0x21 */
#define OBJECT_PTR (0x40000u + 0x21u * 0x50u)
static int checks_failed, owner_calls, creates, conversions, adoptions, full, wrong_gen, refuse;
static uint32_t ticket;
static SpoonerSpawnResult *pending;
#define CHECK(x) do { if (!(x)) { ++checks_failed; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

uint64_t fx_read64(uintptr_t a)
{
    switch (a) {
    case 0xe0dbcb0: return 0x10000;
    case 0x10050: return UINT64_C(0x4080000040400000); /* raw ped forward=(3,4) */
    case 0xdb000c0: return 0x20000;
    case 0x20018: return ((uint64_t)(full ? 3 : 7) << 32) | 3;
    case 0xeb99520: return 0x30000;
    case 0x30000: return 0x40000;
    case 0x30020: return 0x50000;
    case OBJECT_PTR + 0x20: return 0x70000;
    default: CHECK(0); return 0;
    }
}

uint32_t fx_read32(uintptr_t a)
{
    switch (a) {
    case 0x30008: return 0x50;
    case 0x3000c: return 0x100;
    case 0x30028: return 0x3f;
    case 0x50000 + 4 * 0x21: return ((wrong_gen ? 2u : 1u) << 17) | 0x3f;
    default: CHECK(0); return 0;
    }
}

/* Golden x86 little-endian fixture for all 192 bytes. See INTEGRATION.md request table for
 * each store at .text 0x65718..0x6584f, and FUN_00195f54 for the position formula.
 * Stub(player xyz=10,20,30; forward=3,4; owner=0x12345678). Port distance=3. */
static const unsigned char expected[192] = {
    /* +00 */ 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    /* +10 */ 0xcd,0xcc,0x4c,0x3f,0x9a,0x99,0x19,0xbf,0,0,0,0,0,0,0,0,
    /* +20 */ 0x9a,0x99,0x19,0x3f,0xcd,0xcc,0x4c,0x3f,0,0,0,0,0,0,0,0,
    /* +30 */ 0,0,0,0,0,0,0,0,0,0,0x80,0x3f,0,0,0,0,
    /* +40 */ 0xcd,0xcc,0x3c,0x41,0x33,0x33,0xb3,0x41,0xcd,0xcc,0xe8,0x41,0xcd,0xcc,0x3c,0x41,
    /* +50 */ 2,0,0,0,0xff,0xff,0x3f,0,0xff,0xff,0xff,0xff,0xff,0xff,0x3f,0,
    /* +60 */ 0x65,0xb2,0x72,0xa5,0xb3,0xa6,0x0d,0x6c,0xff,0xff,1,0,0,0,0,0,
    /* +70 */ 5,0,0,0,0,0,0,0,0,0,0x80,0x3f,0x78,0x56,0x34,0x12,
    /* +80 */ 0,0,0,0,0,0,0,0,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,
    /* +90 */ 0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x0d,0,0,0,
    /* +a0 */ 0,0x21,0x08,0,0,0,0,0,0,0,0,0,0,0,0,0,
    /* +b0 */ 0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,
};

uint64_t fx_call(uintptr_t fn, const uint64_t *a, int n)
{
    switch (fn) {
    case 0x561a70: /* .text 0x65709/0x657ed/0x657ef: pointer, result read from memory */
        ++owner_calls;
        CHECK(n == 1 && a[0] && *(uint32_t *)(uintptr_t)a[0] == 0);
        *(uint32_t *)(uintptr_t)a[0] = 0x12345678;
        return 0xdeadbeef;
    case 0x1fd8210: { /* .text 0x657f9..0x65877: rdi,rsi,rdx,rcx,r8 */
        ++creates;
        const unsigned char input[16] = {0};
        const unsigned char result[16] = {[4]=0xff,[5]=0xff,[6]=0xff,[7]=0xff};
        CHECK(n == 5 && a[0] == 0x20000 && a[2] == 0);
        CHECK(a[1] && !(a[1] & 31) && memcmp((const void *)(uintptr_t)a[1], expected, sizeof(expected)) == 0);
        CHECK(a[3] && !(a[3] & 15) && memcmp((const void *)(uintptr_t)a[3], input, sizeof(input)) == 0);
        CHECK(a[4] && !(a[4] & 15) && memcmp((const void *)(uintptr_t)a[4], result, sizeof(result)) == 0);
        CHECK(a[1] != a[3] && a[1] != a[4] && a[3] != a[4]);
        pending = (SpoonerSpawnResult *)(uintptr_t)a[4];
        return ticket;
    }
    case 0xc962f0: /* .text 0x5ce39..0x5ce46 */
        ++conversions;
        CHECK(fx_host_count == 3); /* after model load, before release and both post-create natives */
        CHECK(n == 3 && a[0] == OBJECT_PTR && a[1] && a[2] == 0);
        CHECK(!((FxEntity *)(uintptr_t)a[1])->slot[0] && !((FxEntity *)(uintptr_t)a[1])->slot[1]);
        *(FxEntity *)(uintptr_t)a[1] = (FxEntity){{0xaaaa, 0xbbbb}};
        return 0;
    default: CHECK(0); return 0;
    }
}

int32_t g_spoonerFreeze;
static void check_finish(int freeze);

int spooner_effects_adopt_manual(FxEntity e, int frozen)
{
    CHECK(frozen == (g_spoonerFreeze != 0));
    check_finish(frozen); /* complete before the roster receives the handle */
    return spooner_effects_adopt(e, SPOONER_KIND_OBJECT);
}

int spooner_effects_adopt(FxEntity e, int kind)
{
    ++adoptions;
    CHECK(e.slot[0] == 0xaaaa && e.slot[1] == 0xbbbb && kind == SPOONER_KIND_OBJECT);
    return !refuse;
}

static void reset(int valid, int loaded)
{
    CHECK(spooner_spawn_state() == SPOONER_SPAWN_IDLE);
    fx_host_reset(); owner_calls = creates = conversions = adoptions = full = wrong_gen = refuse = 0;
    pending = NULL; ticket = 0x81234;
    fx_host_rules = 2;
    fx_host_rule_handler[0] = 0x70d1c90; fx_host_rule_result[0][0] = valid;
    fx_host_rule_handler[1] = 0x70d0cd0; fx_host_rule_result[1][0] = loaded;
}

static void tick(int n) { while (n--) spooner_spawn_tick(); }
static void appear(void)
{
    CHECK(pending != NULL);
    if (pending) { pending->object_id = OBJECT_ID; pending->built = 1; }
}
static int count_native(uint64_t h)
{
    int n = 0;
    for (int i = 0; i < fx_host_count; ++i) {
        CHECK(fx_host_calls[i].handler != 0x1fd8210);
        CHECK(fx_host_calls[i].slots == 1 && fx_host_calls[i].args[0] == MODEL);
        n += fx_host_calls[i].handler == h;
    }
    return n;
}

static void check_finish(int freeze)
{
    CHECK(conversions == 1 && fx_host_count == 5 + freeze);
    for (int i = 0; i < 4; ++i) {
        static const uint64_t handlers[] = {0x70d1c90, 0x70d1e10, 0x70d0cd0, 0x70d6590};
        CHECK(fx_host_calls[i].handler == handlers[i]);
        CHECK(fx_host_calls[i].slots == 1 && fx_host_calls[i].args[0] == MODEL);
    }
    CHECK(fx_host_calls[4].handler == 0x701cdb0 && fx_host_calls[4].slots == 4);
    CHECK(!memcmp(fx_host_calls[4].args, (uint64_t[]){0xaaaa, 0xbbbb, 0, 0}, 4 * sizeof(uint64_t)));
    if (freeze) {
        CHECK(fx_host_calls[5].handler == 0x6f641e0 && fx_host_calls[5].slots == 3);
        CHECK(!memcmp(fx_host_calls[5].args, (uint64_t[]){0xaaaa, 0xbbbb, 1}, 3 * sizeof(uint64_t)));
    }
}

int main(void)
{
    reset(1,1);
    CHECK(!spooner_spawn_request(0) && spooner_spawn_request(MODEL) && !spooner_spawn_request(MODEL));
    CHECK(!fx_host_count); tick(3);
    CHECK(fx_host_count == 3 && fx_host_calls[0].handler == 0x70d1c90 &&
          fx_host_calls[1].handler == 0x70d1e10 && fx_host_calls[2].handler == 0x70d0cd0);
    CHECK(owner_calls == 1 && creates == 1 && !conversions && !adoptions);
    CHECK(pending && pending->ticket == ticket && spooner_spawn_last_status() == (int)ticket);
    tick(2); CHECK(!adoptions && !count_native(0x70d6590));
    appear(); wrong_gen = 1; tick(1); CHECK(!conversions && !adoptions);
    wrong_gen = 0; tick(1);
    CHECK(conversions == 1 && adoptions == 1 && fx_host_ok == 1 && !fx_host_fail);
    check_finish(0);

    reset(1,1); g_spoonerFreeze = 5; CHECK(spooner_spawn_request(MODEL)); tick(3); appear(); tick(1);
    CHECK(adoptions == 1 && fx_host_ok == 1 && !fx_host_fail);
    check_finish(1);
    g_spoonerFreeze = 0;

    reset(1,1); refuse = 1; CHECK(spooner_spawn_request(MODEL)); tick(3); appear(); tick(1);
    CHECK(adoptions == 1 && !fx_host_ok && fx_host_fail == 1);
    check_finish(0);

    reset(0,0); CHECK(spooner_spawn_request(MODEL)); tick(1);
    CHECK(!creates && !count_native(0x70d1e10) && !count_native(0x70d6590) && fx_host_fail == 1);

    reset(1,0); CHECK(spooner_spawn_request(MODEL)); tick(181);
    CHECK(!creates && !fx_host_fail && count_native(0x70d0cd0) == 180 && count_native(0x70d1e10) == 7);
    tick(1); CHECK(fx_host_fail == 1 && count_native(0x70d0cd0) == 181 && count_native(0x70d6590) == 1);

    reset(1,1); full = 1; CHECK(spooner_spawn_request(MODEL)); tick(302);
    CHECK(!creates && !fx_host_fail && spooner_spawn_last_status() == -2);
    tick(1); CHECK(fx_host_fail == 1 && count_native(0x70d6590) == 1);

    reset(1,1); ticket = UINT32_MAX; CHECK(spooner_spawn_request(MODEL)); tick(4);
    CHECK(creates == 1 && fx_host_fail == 1 && count_native(0x70d6590) == 1);

    reset(1,1); CHECK(spooner_spawn_request(MODEL)); tick(603);
    CHECK(creates == 1 && !fx_host_fail && !adoptions && !count_native(0x70d6590));
    tick(1); CHECK(fx_host_fail == 1 && count_native(0x70d6590) == 1 && !spooner_spawn_request(MODEL));
    appear(); tick(1); CHECK(!adoptions && !spooner_spawn_request(MODEL));
    printf("%d checks failed\n", checks_failed);
    return checks_failed != 0;
}
