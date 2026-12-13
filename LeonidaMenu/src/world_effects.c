#include "world_effects.h"
#include "stats_menu.h"
#include "fx.h"

/* v0.6 action 42 at 0xabc88, amount table 0xfb6b0, consumer 0x8b98. */
static const uint32_t amounts[] = {1000, 10000, 100000, 1000000, 10000000};
static uint32_t pending, remaining;
static uintptr_t owner;

static int is_cash(int32_t page, uint8_t action, int32_t arg)
{
    return page == STATS_MENU_PAGE && action == 42 && arg == 1;
}

static uint32_t selected_amount(void)
{
    unsigned index = (unsigned)g_statsCashAdd;
    return index < sizeof amounts / sizeof *amounts ? amounts[index] : 0;
}

int world_money_queue(int32_t page, uint8_t action, int32_t arg)
{
    if (!is_cash(page, action, arg)) return 0;
    /* Zero is no pending event. An invalid selection yields refusal on the script thread. */
    const uint32_t amount = selected_amount();
    __atomic_store_n(&pending, amount ? amount : UINT32_MAX, __ATOMIC_RELEASE);
    return 1;
}

static uintptr_t game_ptr(uintptr_t p)
{
    /* FUN_0015b09c and FUN_00165f22: aligned, canonical user-space pointer. */
    return !(p & 7) && p >= 0x10000 && p < UINT64_C(0x800000000000) ? p : 0;
}

static uintptr_t inventory(void)
{
    /* FUN_00165f22 @ 0x65f28..0x65f76: local context, object ID at 0x9c,
     * game function 0x1edff60 resolves the ID, inventory is object+0x18. */
    const uintptr_t context = game_ptr(fx_read64(0xe0dbcb0));
    if (!context) return 0;
    const uint64_t args[] = {fx_read32(context + 0x9c)};
    const uintptr_t object = game_ptr(fx_call(0x1edff60, args, 1));
    return object ? game_ptr(fx_read64(object + 0x18)) : 0;
}

static int submit_cash(uintptr_t inv, uint32_t amount)
{
    /* FUN_00167716: ring of 16 zeroed descriptors, stride 0x180. The
     * payload at +0x40 is referenced by the request header at +0x28.
     * FUN_00165f90 @ 0x65fb5..0x66049: cash branch, float amount,
     * result written to +0x4c, call (result*, inventory, request*, 2). */
    static _Alignas(32) union CashPacket {
        uint64_t q[0x180 / 8];
        uint32_t d[0x180 / 4];
    } ring[16];
    static unsigned cursor;
    union CashPacket* pkt = &ring[cursor++ & 15];
    for (unsigned i = 0; i < sizeof pkt->q / sizeof *pkt->q; ++i) pkt->q[i] = 0;
    pkt->q[0] = 0xa647ff0;
    pkt->q[2] = 0xbc9403c8;
    pkt->q[3] = 0xe9458527;
    pkt->q[4] = UINT64_C(0x100000001);
    pkt->q[5] = (uintptr_t)&pkt->d[0x40 / 4];
    pkt->d[0x40 / 4] = 0x64c35a35;
    pkt->d[0x44 / 4] = (uint32_t)fx_float((float)amount);
    const uint64_t args[] = {(uintptr_t)&pkt->d[0x4c / 4], inv, (uintptr_t)pkt, 2};
    fx_call(0x24d8e20, args, 4);
    /* FUN_00165f90 @ 0x66039..0x66049: zero or the game's sentinel is refusal. */
    const uint32_t id = pkt->d[0x4c / 4];
    return id && id != fx_read32(0xdb96260);
}

static int cash_step(void)
{
    const uintptr_t inv = inventory();
    /* v0.6 0x9517/0x9561 uses 100000 per cash call. Cap the last
     * chunk to the selection, rather than overcrediting by a full chunk. */
    const uint32_t chunk = remaining < 100000 ? remaining : 100000;
    if (!inv || (owner && owner != inv) || !submit_cash(inv, chunk)) {
        remaining = 0;
        owner = 0;
        fx_sound_fail();
        return 0;
    }
    owner = inv;
    remaining -= chunk;
    if (!remaining) {
        owner = 0;
        fx_sound_ok();
    }
    return 1;
}

static int start_cash(uint32_t amount)
{
    if (remaining || !amount || amount == UINT32_MAX) {
        fx_sound_fail();
        return 0;
    }
    remaining = amount;
    return cash_step();
}

int world_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    return is_cash(page, action, arg) && start_cash(selected_amount());
}

void world_effects_tick(void)
{
    const uint32_t amount = __atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL);
    if (remaining) {
        if (amount) fx_sound_fail(); /* Do not replace an in-flight batch. */
        (void)cash_step();
    } else if (amount) {
        (void)start_cash(amount);
    }
}
