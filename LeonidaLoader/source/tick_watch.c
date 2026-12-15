#include "tick_watch.h"

const char *tick_watch_text(enum tickw_verdict v)
{
	switch (v) {
	case TICKW_SLOT: return "the game reset the pad/acquire hook slot";
	case TICKW_SILENT: return "pad_hook is not being called (no pad polling)";
	case TICKW_GATE: return "pad_hook is called but does not pass its gate (pad handle latch, or no pad data)";
	case TICKW_STUCK: return "pad_hook passes frames but the menu tick does not complete";
	case TICKW_NOREAD: return "the control page is unreadable (game memory)";
	default: return "";
	}
}

static int fault_verdict(enum tickw_verdict v) { return v == TICKW_GATE || v == TICKW_STUCK || v == TICKW_FEW; }

unsigned tick_watch_step(struct tickw *tw, const struct tickw_sample *s)
{
	enum tickw_verdict prev = tw->verdict, v = prev;
	unsigned act = TICKW_NONE;
	tw->changed = 0;
	if (tw->force_age < 1000u) ++tw->force_age;
	if (!s->read_ok) {
		/* an unreadable control page says nothing about the tick: keep the standing verdict unless there is none yet */
		if (v == TICKW_UNKNOWN) v = TICKW_NOREAD;
		goto out;
	}
	if (!s->has_watch) {           /* a menu that does not keep the counters: judging zeros would be judging nothing */
		v = TICKW_BLIND;
		tw->have_last = 0;
		goto out;
	}
	/* A wrong hook slot is repaired whatever the tick does: with the pad slot ours the tick runs, but a reset acquire slot
	 * silences the drawing, and the menu then looks dead to anyone who watches the screen. */
	if (!s->slots_ok) {
		if (++tw->slot_bad_s >= TICKW_STALL_S && (tw->slot_bad_s - TICKW_STALL_S) % TICKW_RETRY_SLOTS_S == 0) act |= TICKW_FIX_SLOTS;
	} else {
		tw->slot_bad_s = 0;
	}
	if (!tw->have_last) {          /* first sample: nothing to compare with */
		tw->have_last = 1;
		tw->stalled_s = 0;
		tw->passed_at_tick = s->passed;
		v = TICKW_UNKNOWN;
		goto keep;
	}
	{
		int advanced = s->ticks != tw->last_ticks;
		/* a tick that completed in the second after the watchdog forced one is that tick: the fault is worked around, not gone */
		int by_force = advanced && tw->force_age <= 1 && fault_verdict(prev);
		if (advanced) tw->passed_at_tick = s->passed;
		if (advanced && !by_force) {
			/* a fault verdict needs a few ticks of its own in a row before it is dropped: a tick that is only just
			 * often enough (a coarse divider plus the forced ones) must not flip the verdict on and off */
			if (fault_verdict(prev) && ++tw->ok_streak < TICKW_OK_STREAK) {
				++tw->stalled_s;
			} else {
				tw->stalled_s = 0;
				v = TICKW_OK;
			}
		} else {
			tw->ok_streak = 0;
			++tw->stalled_s;
			if (!advanced && tw->stalled_s >= TICKW_STALL_S) {
				unsigned since = tw->stalled_s - TICKW_STALL_S;      /* seconds spent stalled */
				if (!s->slots_ok) {
					v = TICKW_SLOT;
				} else if (s->calls == tw->last_calls) {
					v = TICKW_SILENT;
				} else if (s->passed == tw->last_passed) {
					v = TICKW_GATE;
					if (since % TICKW_RELATCH_EVERY_S == 0) act |= TICKW_RELATCH;
					if (since % TICKW_FORCE_EVERY_S == 0) act |= TICKW_FORCE;
				} else {
					/* frames pass: a tick is only overdue when more than two dividers of frames went by since the last one */
					v = (s->div && (uint32_t)(s->passed - tw->passed_at_tick) < 2u * s->div) ? TICKW_FEW : TICKW_STUCK;
					if (since % TICKW_FORCE_EVERY_S == 0) act |= TICKW_FORCE;
				}
			}
		}
	}
keep:
	tw->last_ticks = s->ticks; tw->last_passed = s->passed; tw->last_calls = s->calls;
out:
	if (act & TICKW_FORCE) tw->force_age = 0;
	if (act & TICKW_FIX_SLOTS) ++tw->fixed;
	if (act & TICKW_RELATCH) ++tw->relatched;
	if (act & TICKW_FORCE) ++tw->forced;
	tw->verdict = v;
	tw->changed = v != prev;
	return act;
}
