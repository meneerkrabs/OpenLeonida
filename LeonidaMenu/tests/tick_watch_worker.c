/* Host harness for the tick watchdog decision logic (LeonidaLoader/source/tick_watch.c). One command per line, one answer line per command:
 *   s <read_ok> <has_watch> <ticks> <passed> <calls> <slots_ok>   one second of observation
 *   -> "<verdict> <action bits> <changed> <stalled_s> <forced> <fixed> <relatched>"
 * verdicts are the enum numbers of tick_watch.h. */
#include <stdio.h>
#include <string.h>
#include "tick_watch.h"
int main(void)
{
	struct tickw tw;
	char in[256];
	memset(&tw, 0, sizeof tw);
	while (fgets(in, sizeof in, stdin)) {
		struct tickw_sample s;
		unsigned ro, hw, t, p, c, so;
		memset(&s, 0, sizeof s);
		if (!strncmp(in, "reset", 5)) { memset(&tw, 0, sizeof tw); puts("ok"); fflush(stdout); continue; }
		if (sscanf(in, "s %u %u %u %u %u %u", &ro, &hw, &t, &p, &c, &so) != 6) { puts("?"); fflush(stdout); continue; }
		s.read_ok = (int)ro; s.has_watch = (int)hw; s.ticks = t; s.passed = p; s.calls = c; s.slots_ok = (int)so;
		unsigned act = tick_watch_step(&tw, &s);
		printf("%d %u %d %u %u %u %u\n", (int)tw.verdict, act, tw.changed, tw.stalled_s, tw.forced, tw.fixed, tw.relatched);
		fflush(stdout);
	}
	return 0;
}
