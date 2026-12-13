#include "gamemods_menu.h"

/* TV p198: case 72 in FUN_001ab7a9 hands off to the custom-TV helper
 * protocol (v0.6 0x1c8d0..0x1c92a), not a direct TV native. The browser
 * flag is read in the v0.6 phone input filter (0xa8f87), not a native. */
int gamemods_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    (void)page; (void)action; (void)arg;
    return 0;
}

void gamemods_effects_tick(void) {}
