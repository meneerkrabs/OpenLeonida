/* Tick watchdog of the resident loader: decides, once a second, whether the menu's tick is alive and what to do about it.
 *
 * The menu publishes counters in the control page (LeonidaMenu/src/types.h, OL_CTRL_*): completed script ticks, pad_hook calls that
 * passed its gate, and every pad_hook call. The loader samples them and the two hook slots in the game and hands the sample to
 * tick_watch_step(), which answers with a verdict and the actions to take. Nothing in here touches the console: main.c reads the
 * sample, performs the actions and logs the verdict, so this file builds and is tested on the host.
 *
 * A tick that has not completed for TICKW_STALL_S seconds is a stall. Why, in the order it is checked:
 *   SLOT    the pad or acquire slot no longer points into the menu: the game put its own callback back.
 *   SILENT  the slots are ours, but pad_hook is not called at all (calls standing still). Nothing to do from here but report it.
 *   GATE    pad_hook is called but never passes its gate (calls rise, passed does not): the pad handle latch is wrong, or the game
 *           returns no pad data. Action: ask the menu to latch again, and force a tick so the RPC keeps working.
 *   FEW     the gate passes, but fewer than two dividers of pad frames went by since the last tick: the menu's own divider is too
 *           coarse for a tick to be due yet. Not a fault; a tick is forced, which makes TICKW_FORCE_EVERY_S the slowest rate.
 *   STUCK   frames pass, plenty of them, but no tick completes: the tick itself hangs or throws. Action: force a tick.
 * The slots are repaired whatever the tick does: with the pad slot ours the tick runs, but a reset acquire slot silences the drawing.
 * A tick that completes because the watchdog forced it does not clear the verdict: the fault is still there, only worked around. */
#ifndef OL_TICK_WATCH_H
#define OL_TICK_WATCH_H
#include <stdint.h>

#define TICKW_STALL_S 3          /* seconds without a new completed tick before the watchdog calls it stalled */
#define TICKW_FORCE_EVERY_S 3    /* while stalled in GATE, FEW or STUCK: force a tick every this many seconds */
#define TICKW_RETRY_SLOTS_S 5    /* while a slot stays wrong: write it back every this many seconds */
#define TICKW_RELATCH_EVERY_S 15 /* while the gate stays blocked: ask for a new latch every this many seconds */
#define TICKW_OK_STREAK 2        /* seconds in a row with a tick of its own before a standing fault verdict is dropped */

enum tickw_verdict { TICKW_UNKNOWN, TICKW_OK, TICKW_SLOT, TICKW_SILENT, TICKW_GATE, TICKW_STUCK, TICKW_FEW, TICKW_NOREAD, TICKW_BLIND };
enum tickw_action { TICKW_NONE = 0, TICKW_FIX_SLOTS = 1, TICKW_RELATCH = 2, TICKW_FORCE = 4 };  /* a bit set */

struct tickw_sample {
	int read_ok;          /* the control page was readable */
	int has_watch;        /* the menu in the game keeps these counters (decided by the loader); when not, nothing can be judged */
	uint32_t ticks, passed, calls;
	uint32_t div;         /* the menu's pad tick divider (0 = unknown) */
	int slots_ok;         /* pad and acquire slot both point into the menu image */
};
struct tickw {
	uint32_t last_ticks, last_passed, last_calls, passed_at_tick;
	int have_last;
	unsigned stalled_s;           /* seconds since the last tick that the watchdog did not make itself */
	unsigned ok_streak;           /* consecutive seconds with a tick of its own; a standing fault verdict clears at TICKW_OK_STREAK */
	unsigned slot_bad_s;          /* consecutive seconds a hook slot was wrong */
	unsigned force_age;           /* seconds since the watchdog last forced a tick (saturates) */
	enum tickw_verdict verdict;   /* the standing verdict */
	int changed;                  /* the verdict differs from the previous step: log it */
	uint32_t forced, fixed, relatched;  /* actions taken so far, for the log */
};

/* One second of observation. Returns the action bits to perform; tw->verdict / tw->changed describe the situation. */
unsigned tick_watch_step(struct tickw *tw, const struct tickw_sample *s);
/* The verdict as a sentence for an error answer; "" for the verdicts that are not a fault. */
const char *tick_watch_text(enum tickw_verdict v);

#endif
