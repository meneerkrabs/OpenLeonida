#include "ipl_menu.h"

/* v0.6 action 70 sets 0x135e88 = arg+2 (0xabec3). The preset table
 * 0xf8f10 has coordinates then two map hashes per 32-byte record; v0.6
 * requests by hash at 0x6909, after querying prior stream state. Its
 * cleanup at 0x62542 restores that state, not an unconditional unload.
 * Do not issue an unpaired request or teleport without that state machine. */
int ipl_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    (void)page; (void)action; (void)arg;
    return 0;
}

void ipl_effects_tick(void) {}
