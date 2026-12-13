#include "fx.h"
#include <assert.h>
#include <stddef.h>

int32_t g_statsCashAdd = 2;
int money_test_inventory_present = 1, money_test_accepted = 1;
int money_test_ok, money_test_fail;
unsigned money_test_count;
uint32_t money_test_amount;

uint64_t fx_read64(uintptr_t addr)
{
    if (addr == 0xe0dbcb0) return money_test_inventory_present ? 0x10000 : 0;
    assert(addr == 0x20018);
    return 0x30000;
}

uint32_t fx_read32(uintptr_t addr)
{
    if (addr == 0x1009c) return 7;
    assert(addr == 0xdb96260);
    return 99;
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
    if (fn == 0x1edff60) {
        assert(n == 1 && args[0] == 7);
        return 0x20000;
    }
    assert(fn == 0x24d8e20 && n == 4 && args[1] == 0x30000 && args[3] == 2);
    uint64_t* req = (uint64_t*)(uintptr_t)args[2];
    uint32_t* dst = (uint32_t*)(uintptr_t)args[0];
    assert(args[0] == args[2] + 0x4c);
    assert(req[0] == 0xa647ff0 && req[1] == 0 && req[2] == 0xbc9403c8 && req[3] == 0xe9458527);
    assert(req[4] == 0x100000001 && req[5] == args[2] + 0x40 && !req[6] && !req[7]);
    assert((uint32_t)req[8] == 0x64c35a35 && !req[9] && !req[47]);
    money_test_amount = req[8] >> 32;
    ++money_test_count;
    *dst = money_test_accepted ? 17 : 99;
    return 0; /* The transaction ID is returned through slot 0's pointer. */
}

uint64_t fx_float(float val)
{
    union {float f; uint32_t u;} bits = {.f = val};
    return bits.u;
}
void fx_sound_ok(void) { ++money_test_ok; }
void fx_sound_fail(void) { ++money_test_fail; }
