/* Stubs voor hosttests die fx_write16/32, fx_read32/64 en fx_entity_from_handle nodig hebben.
 * Staat los van fx_host_stub.c, zodat tests die hun eigen versies meeleveren geen dubbele symbolen
 * krijgen. Klein nagebootst spelgeheugen op een vaste basis. */
#include <stdint.h>
#include <string.h>
#include "fx.h"

static uint8_t g_mem[1 << 16];
static uintptr_t g_base;
int g_fx_stub_writes;

void fx_stub_map(uintptr_t base)
{
	g_base = base;
	memset(g_mem, 0, sizeof g_mem);
	g_fx_stub_writes = 0;
}

static void* at(uintptr_t addr, unsigned n)
{
	if (addr < g_base) return 0;
	if (addr - g_base + n > sizeof g_mem) return 0;
	return g_mem + (addr - g_base);
}

uint64_t fx_read64(uintptr_t addr) { uint64_t v = 0; void* p = at(addr, 8); if (p) memcpy(&v, p, 8); return v; }
uint32_t fx_read32(uintptr_t addr) { uint32_t v = 0; void* p = at(addr, 4); if (p) memcpy(&v, p, 4); return v; }
/* Host stand-ins for the call shapes added for the v0.6 ten-argument and rax:rdx call sites.
 * They record nothing: modules that use them pin the argument lists in their own workers. */
uint64_t fx_call10(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; return 0; }
FxPair fx_call_pair(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; return (FxPair){0, 0}; }
uint64_t fx_call_tail20(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; return 0; }
uint64_t fx_call_tail60(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; return 0; }
void fx_write8(uintptr_t addr, uint8_t v) { void* p = at(addr, 1); if (!p) return; memcpy(p, &v, 1); ++g_fx_stub_writes; }
void fx_write16(uintptr_t addr, uint16_t v) { void* p = at(addr, 2); if (!p) return; memcpy(p, &v, 2); ++g_fx_stub_writes; }
void fx_write32(uintptr_t addr, uint32_t v) { void* p = at(addr, 4); if (!p) return; memcpy(p, &v, 4); ++g_fx_stub_writes; }
/* bodyguard_effects.c calls this hook; bodyguard_more.c is not part of every harness that links
 * this stub, so the delete sweep is a no-op here. */
int bodyguard_more_delete_spawned(void) { return 0; }

uintptr_t fx_entity_from_handle(const uint64_t* handle)
{
	if (!handle || !(handle[0] | handle[1])) return 0;
	return (uintptr_t)(handle[0] | 1u);
}
