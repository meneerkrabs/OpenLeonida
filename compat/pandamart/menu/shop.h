#pragma once
#include <lua.h>
#include <stdbool.h>

/* Single trusted VM on the script thread. No game hooks in the host build. */
void pm_register(lua_State *L);
int pm_button(void *ctx, const char *name, size_t len);
bool pm_focused(void);
