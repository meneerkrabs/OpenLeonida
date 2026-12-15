/* Host harness for the pad-hook bookkeeping (LeonidaMenu/src/pad_watch.h): handle latch, counters, forced tick.
 * One command per line, one answer line per command:
 *   call <handle> [<build>]   one pad_hook call -> "<forced> <latched>"
 *   passed                    the call passed the gate
 *   noctl | ctl               run without / with the control block (g_args not set yet / set)
 *   word <hexoff> [<value>]   read (or write) a u32 of the control block -> value
 *   state                     -> "<calls> <passed> <foreign> <relatch> <latched>" */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pad_watch.h"
int main(void)
{
	static uint32_t ctl[0x220 / 4];
	PadWatch pw;
	int32_t latched = 0;
	int use_ctl = 1;
	char in[256];
	memset(&pw, 0, sizeof pw);
	while (fgets(in, sizeof in, stdin)) {
		unsigned h = 0, b = 0, off = 0, val = 0;
		int n;
		if ((n = sscanf(in, "call %u %u", &h, &b)) >= 1) printf("%d %d\n", pad_watch_call(&pw, use_ctl ? (volatile uint32_t*)ctl : 0, &latched, (int32_t)h, n == 2 ? b : 0xb1d), latched);
		else if (!strncmp(in, "passed", 6)) { pad_watch_passed(&pw, use_ctl ? (volatile uint32_t*)ctl : 0); puts("ok"); }
		else if (!strncmp(in, "noctl", 5)) { use_ctl = 0; puts("ok"); }
		else if (!strncmp(in, "ctl", 3)) { use_ctl = 1; puts("ok"); }
		else if ((n = sscanf(in, "word %x %u", &off, &val)) >= 1) { if (n == 2) ctl[off / 4] = val; printf("%u\n", ctl[off / 4]); }
		else if (!strncmp(in, "state", 5)) printf("%u %u %u %u %d\n", pw.calls, pw.passed, pw.foreign, pw.relatch, latched);
		else puts("?");
		fflush(stdout);
	}
	return 0;
}
