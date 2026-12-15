/* Pad-hook bookkeeping for the loader's tick watchdog, kept apart from pad.c so a host test can drive it.
 *
 * Every pad_hook call is counted, whatever its handle or result, so "pad_hook is not called any more" (the game moved the slot
 * back) is told apart from "it is called but the gate blocks" (wrong handle or failing pad read). The handle latch follows the
 * first handle the game ever used; when only other handles show up for OL_HANDLE_STALE calls in a row, the latched one went silent
 * (controller reconnected, Remote Play, another user) and the latch moves to the handle that is being polled. The loader can ask for
 * the same through OL_CTRL_RELREQ when it sees pad calls that never pass the gate. A handle of 0 is "not latched": the first call
 * latches whatever handle it has, exactly as pad_hook always did. */
#ifndef OL_PAD_WATCH_H
#define OL_PAD_WATCH_H
#include <stdint.h>
#include "types.h"

/* About 4 s of polling at 60 Hz with a handle that is not the latched one, and no call of the latched one in between. */
#define OL_HANDLE_STALE 240

typedef struct PadWatch {
	uint32_t calls, passed, foreign, relatch;
} PadWatch;

/* One pad_hook call. ctl is the control block as u32 words (NULL before the loader set g_args), latched the latch (g_handle0).
 * Returns 1 when the loader asked for a tick (OL_CTRL_FORCE): pad_hook then runs one, whatever the gate and the divider say. */
static inline int pad_watch_call(PadWatch* pw, volatile uint32_t* ctl, int32_t* latched, int32_t handle, uint32_t build_flags)
{
	++pw->calls;
	if (ctl && ctl[OL_CTRL_RELREQ / 4]) {
		ctl[OL_CTRL_RELREQ / 4] = 0;
		*latched = 0;
		++pw->relatch;
	}
	if (!*latched) *latched = handle;
	if (handle == *latched) {
		pw->foreign = 0;
	} else if (++pw->foreign >= OL_HANDLE_STALE) {
		*latched = handle;
		pw->foreign = 0;
		++pw->relatch;
	}
	if (!ctl) return 0;
	ctl[OL_CTRL_CALLS / 4] = pw->calls;
	ctl[OL_CTRL_HANDLE / 4] = (uint32_t)*latched;
	ctl[OL_CTRL_RELATCH / 4] = pw->relatch;
	ctl[OL_CTRL_LASTH / 4] = (uint32_t)handle;
	if (ctl[OL_CTRL_MAGIC / 4] != OL_WATCH_MAGIC) {
		ctl[OL_CTRL_BUILD / 4] = build_flags;
		ctl[OL_CTRL_MAGIC / 4] = OL_WATCH_MAGIC;
	}
	if (ctl[OL_CTRL_FORCE / 4]) {
		ctl[OL_CTRL_FORCE / 4] = 0;
		return 1;
	}
	return 0;
}

/* The call passed the gate and counts as a frame. */
static inline void pad_watch_passed(PadWatch* pw, volatile uint32_t* ctl)
{
	++pw->passed;
	if (ctl) ctl[OL_CTRL_PASSED / 4] = pw->passed;
}
#endif
