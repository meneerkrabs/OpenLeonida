#ifndef LEONIDA_FUN_EXTRA_H
#define LEONIDA_FUN_EXTRA_H
#include <stdint.h>

/* Thread-safe post from the pad hook. Returns 1 for an accepted command;
 * the script tick owns all game calls and acknowledges the result by sound. */
int fun_extra_action(int32_t page, uint8_t action, int32_t arg);
void fun_extra_tick(void);
/* Initialization/test reset, not a way to interrupt the script hook. */
void fun_extra_reset(void);
#endif
