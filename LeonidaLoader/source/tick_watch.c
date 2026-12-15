#include "tick_watch.h"

const char *tick_watch_text(enum tickw_verdict v)
{
	switch (v) {
	case TICKW_OK: return "";
	case TICKW_SLOT: return "the game reset the pad/acquire hook slot";
	case TICKW_SILENT: return "pad_hook is not being called (no pad polling)";
	case TICKW_GATE: return "pad_hook runs but its pad handle gate blocks (handle latch)";
	case TICKW_STUCK: return "pad_hook passes frames but the menu tick does not complete";
	case TICKW_FEW: return "";
	case TICKW_NOREAD: return "the control page is unreadable (game memory)";
	case TICKW_BLIND: return "";
	default: return "";
	}
}

unsigned tick_watch_step(struct tickw *tw, const struct tickw_sample *s)
{
	enum tickw_verdict prev = tw->verdict, v = prev;
	unsigned act = TICKW_NONE;
	tw->changed = 0;
	if (!s->read_ok) {
		/* an unreadable control page says nothing about the tick; keep the standing verdict unless there is none yet */
		if (v == TICKW_UNKNOWN) v = TICKW_NOREAD;
		goto out;
	}
	if (!s->has_watch) {           /* a menu that does not publish the counters: judging zeros would be judging nothing */
		v = TICKW_BLIND;
		tw->have_last = 0;
		goto out;
	}
	if (!tw->have_last) {          /* first sample: nothing to compare with */
		tw->have_last = 1; tw->last_ticks = s->ticks; tw->last_passed = s->passed; tw->last_calls = s->calls;
		goto out;
	}
	if (s->ticks != tw->last_ticks) {
		tw->stalled_s = 0;
		v = TICKW_OK;
		/* tick rate: a tick or two in a long window means the divider is too coarse for an RPC that waits for a tick */
		tw->slow_ticks += s->ticks - tw->last_ticks;
		if (++tw->slow_window_s >= TICKW_SLOW_S * 2) {
			if (tw->slow_ticks < 2) v = TICKW_FEW;
			tw->slow_ticks = 0; tw->slow_window_s = 0;
		} else if (prev == TICKW_FEW) v = TICKW_FEW;
	} else {
		++tw->stalled_s;
		if (tw->stalled_s >= TICKW_STALL_S) {
			if (!s->slots_ok) {
				v = TICKW_SLOT;
				if (tw->stalled_s == TICKW_STALL_S || prev != TICKW_SLOT) act |= TICKW_FIX_SLOTS;
			} else if (s->calls == tw->last_calls) {
				v = TICKW_SILENT;
			} else if (s->passed == tw->last_passed) {
				v = TICKW_GATE;
				/* relatch first, and keep forcing: the RPC must work while the latch settles */
				if (tw->stalled_s == TICKW_STALL_S) act |= TICKW_RELATCH;
				if ((tw->stalled_s - TICKW_STALL_S) % TICKW_FORCE_EVERY_S == 0) act |= TICKW_FORCE;
			} else {
				v = TICKW_STUCK;
				if ((tw->stalled_s - TICKW_STALL_S) % TICKW_FORCE_EVERY_S == 0) act |= TICKW_FORCE;
			}
		}
	}
	tw->last_ticks = s->ticks; tw->last_passed = s->passed; tw->last_calls = s->calls;
out:
	if (act & TICKW_FIX_SLOTS) ++tw->fixed;
	if (act & TICKW_RELATCH) ++tw->relatched;
	if (act & TICKW_FORCE) ++tw->forced;
	tw->verdict = v;
	tw->changed = v != prev;
	return act;
}
