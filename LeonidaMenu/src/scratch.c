/* MCP helpers that need the menu's own memory: a small scratch buffer the host can fill and read,
 * and a caller for game functions that take plain 64-bit arguments (not the native context).
 * The host addresses the buffer with "@offset"; it never gets a raw game address from us. */
#include <stdint.h>

uint8_t ol_scratch[0x400];

int ol_action_scratch_write(uint32_t off, const uint8_t *p, uint32_t n)
{
	if (!p || n == 0 || off > sizeof ol_scratch || n > sizeof ol_scratch - off) return 0;
	for (uint32_t i = 0; i < n; ++i) ol_scratch[off + i] = p[i];
	return 1;
}

int ol_action_scratch_read(uint32_t off, uint8_t *p, uint32_t n)
{
	if (!p || n == 0 || off > sizeof ol_scratch || n > sizeof ol_scratch - off) return 0;
	for (uint32_t i = 0; i < n; ++i) p[i] = ol_scratch[off + i];
	return 1;
}

/* Up to six 64-bit arguments; returns rax. Used for game functions such as the creation request. */
uint64_t ol_action_call_fn(uintptr_t fn, const uint64_t *a, int n)
{
	if (!fn || n < 0 || n > 6) return 0;
	uint64_t w[6] = {0};
	for (int i = 0; i < n; ++i) w[i] = a[i];
	return ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))fn)(
	    w[0], w[1], w[2], w[3], w[4], w[5]);
}
