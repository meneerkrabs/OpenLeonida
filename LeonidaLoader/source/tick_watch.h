/* Tick watchdog of the resident loader: decides, once a second, whether the menu's tick is alive and what to do about it.
 *
 * The menu publishes counters in the control page (LeonidaMenu/src/types.h, OL_CTRL_*): completed script ticks, pad_hook calls that
 * passed its gate, every pad_hook call, and the latched pad handle. The loader samples them and the two hook slots in the game and
 * hands the sample to tick_watch_step(), which answers with a verdict and at most one action. Nothing in here touches the console:
 * main.c reads the sample, performs the action and logs the verdict, so this file builds and is tested on the host.
 *
 * Verdicts (in the order they are checked once the tick has stood still for TICKW_STALL_S seconds):
 *   SLOT    the pad or acquire slot no longer points into the menu: the game put its own callback back. Action: write the slots again.
 *   SILENT  the slots are ours but pad_hook is not called at all (calls standing still): nothing to do from here but report it.
 *   GATE    pad_hook is called but never passes its gate (calls rise, passed does not): the handle latch is wrong. Action: relatch,
 *           and force one tick so the RPC keeps working while the latch settles.
 *   STUCK   frames pass the gate but the tick does not complete: the tick itself hangs or throws. Action: force a tick now and then.
 *   FEW     the tick runs, but slower than one per TICKW_SLOW_S: reported once, no action (a divider that is set too high).
 *   OK      ticks rise.
 *   BLIND   the menu does not publish the counters (an older menu in the game): the watchdog can judge nothing and does nothing.
 * The verdict is also the text the relay appends to its error answers, so a client that gets "menu did not answer" learns why. */
#ifndef OL_TICK_WATCH_H
#define OL_TICK_WATCH_H
#include <stdint.h>

#define TICKW_STALL_S 3   /* seconds without a new completed tick before the watchdog calls it stalled */
#define TICKW_FORCE_EVERY_S 3   /* while stalled in GATE/STUCK: force a tick every this many seconds */
#define TICKW_SLOW_S 5    /* a tick rate below one per this many seconds is reported as FEW */

enum tickw_verdict { TICKW_UNKNOWN, TICKW_OK, TICKW_SLOT, TICKW_SILENT, TICKW_GATE, TICKW_STUCK, TICKW_FEW, TICKW_NOREAD, TICKW_BLIND };
enum tickw_action { TICKW_NONE = 0, TICKW_FIX_SLOTS = 1, TICKW_RELATCH = 2, TICKW_FORCE = 4 };  /* a bit set */

struct tickw_sample {
	int read_ok;          /* the control page was readable */
	int has_watch;        /* the menu publishes the counters (OL_WATCH_MAGIC); a menu from before the watchdog does not, and then nothing can be judged */
	uint32_t ticks, passed, calls, handle, lasth, relatch;
	int slots_ok;         /* pad and acquire slot both point into the menu image */
};
struct tickw {
	uint32_t last_ticks, last_passed, last_calls;
	int have_last;
	unsigned stalled_s;           /* consecutive seconds the completed-tick counter did not move */
	unsigned slow_ticks;          /* ticks seen in the current slow window */
	unsigned slow_window_s;
	enum tickw_verdict verdict;   /* the standing verdict */
	int changed;                  /* verdict differs from the previous step: log it */
	uint32_t forced, fixed, relatched;  /* actions taken so far, for the log */
};

/* One second of observation. Returns the action bits to perform; tw->verdict / tw->changed describe the situation. */
unsigned tick_watch_step(struct tickw *tw, const struct tickw_sample *s);
const char *tick_watch_text(enum tickw_verdict v);

#endif
