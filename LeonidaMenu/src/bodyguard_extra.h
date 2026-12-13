#ifndef OL_BODYGUARD_EXTRA_H
#define OL_BODYGUARD_EXTRA_H
#include <stdint.h>

/* Script-thread implementation and pad/MCP mailbox for the additional Bodyguard rows. */
int bodyguard_extra_action(int32_t page, uint8_t action, int32_t arg);
int bodyguard_extra_post(int32_t page, uint8_t action, int32_t arg);
void bodyguard_extra_tick(void);
/* Set OSK availability before tick; the callbacks are the existing shared OSK bridge. */
void bodyguard_extra_keyboard(int available, int (*open)(const char*, const char*),
                              int (*poll)(char*, unsigned));
int bodyguard_extra_keyboard_busy(void);
#ifdef BODYGUARD_EXTRA_TEST
void bodyguard_extra_reset(void);
#endif
#endif
