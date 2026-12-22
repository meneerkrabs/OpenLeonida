/* MCP action: call one game native by handler address with raw 64-bit slots.
 * Runs on the script tick, where natives are callable. No arguments means a zeroed slot. */
#include "natives.h"

int ol_action_native(uintptr_t handler, const uint64_t *args, int slots, uint64_t out[4])
{
	if (!handler || slots < 0 || slots > OL_NATIVE_MAX_SLOTS || (slots && !args) || !out) return 0;
	NativeResult r = nat_result(handler, args, slots);
	for (int i = 0; i < 4; ++i) out[i] = r.slot[i];
	return 1;
}
