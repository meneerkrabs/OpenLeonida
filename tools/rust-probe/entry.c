#include <stdint.h>

extern uint32_t rust_probe(uint32_t x);

static volatile uint32_t result;

void menu_entry(uint32_t x)
{
    result = rust_probe(x);
}

#ifdef HOST_TEST
int main(void)
{
    menu_entry(41);
    if (result != 42) return 1;
    menu_entry(UINT32_MAX);
    return result != 0;
}
#endif
