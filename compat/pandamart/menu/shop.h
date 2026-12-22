#pragma once
#include <stdbool.h>
#include <stdint.h>

#define PM_SCRIPT "@builtin/pandamart"
struct lua_State;
struct vise_lua_bindings;
/* Only the built-in manager slot may own this private API. */
void pm_register(struct lua_State *L, struct vise_lua_bindings *bindings);
void pm_installed(bool enabled);
bool pm_available(void);
bool pm_open(int page, int row);
bool pm_focused(void);
const char *pm_status(void);
const char *pm_heading(void);
uint32_t pm_pad_filter(uint32_t buttons);
void pm_cancel(void);
void pm_sample(void);
