/* Host harness for the Settings page. Links the real settings glue (settings.c), the real row tables (tables/menu_pages.c,
 * tables/menu_tp_move.c, tables/menu_settings.c), globals.c and menu_lifecycle.c, with tests/fs_client_stub.c instead of
 * fs_client.c. Commands on stdin, one line of answer each; the file root is $OL_FS_ROOT.
 * "tick" repeats the order of teleport_tick(): settings_tick(), then the end-of-tick call that marks the menu ready. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings.h"
#include "settings_hotkeys_menu.h"
#include "tables.h"
#include "globals.h"
#include "menu_lifecycle.h"
#include "fs_client.h"

/* tests/fs_client_stub.c */
extern int fs_stub_defer, fs_stub_busy, fs_stub_calls;
extern const char* fs_stub_fail;
extern OlFsResult fs_stub_last;
void fs_stub_deliver(void);

/* settings.c re-places the window after a load (pad.c's go on the target). */
void go(int32_t page, int32_t sel) { (void)page; (void)sel; }

/* Hand rows for the pure functions: a toggle whose label holds a quote and a backslash, a slider 1..10, a list 0..2. */
static int32_t q_toggle, q_slider = 4, q_list = 1;
static const char* const q_names[3] = {"A", "B", "C"};
static const MenuItem q_rows[3] = {
	{2, 0, 0, 0, 0, "Say \"hi\"\\path", &q_toggle, 0, 0, 0, 0, 0, 0},
	{3, 0, 0, 0, 0, "Q slider", &q_slider, 1, 10, 1, 0, 0, 0},
	{4, 0, 0, 0, 0, "Q list", &q_list, 0, 2, 0, 0, q_names, 0},
};

static char line[16384], fail_reason[64];   /* fail_reason outlives the command line it came from */
static const MenuItem* rows[256];

static unsigned page_count(void) { return (unsigned)(sizeof kPages / sizeof *kPages); }

int main(void)
{
	unsigned n = settings_collect_menu(rows, 256);
	while (fgets(line, sizeof line, stdin)) {
		size_t l = strlen(line);
		while (l && line[l - 1] == '\n') line[--l] = 0;
		if (!strcmp(line, "count")) {
			printf("count %u\n", n);
		} else if (!strcmp(line, "keys")) {
			fputs("keys ", stdout);
			for (unsigned i = 0; i < n; ++i) printf("%s%s", i ? "|" : "", rows[i]->label);
			putchar('\n');
		} else if (!strcmp(line, "values")) {
			fputs("values", stdout);
			for (unsigned i = 0; i < n; ++i) printf(" %d", *rows[i]->value);
			putchar('\n');
		} else if (!strcmp(line, "status")) {
			printf("status %s\n", g_settings_status);
		} else if (!strcmp(line, "json")) {
			char text[8192];
			unsigned len = settings_build_json(rows, n, text, sizeof text);
			printf("json %.*s\n", (int)len, text);
		} else if (!strcmp(line, "save")) {
			printf("save %d\n", settings_save());
		} else if (!strcmp(line, "load")) {
			printf("load %d\n", settings_load());
		} else if (!strcmp(line, "tick")) {
			settings_tick();
			ol_menu_tick_completed();
			printf("tick ready %d\n", ol_menu_ready());
		} else if (!strcmp(line, "calls")) {
			printf("calls %d\n", fs_stub_calls);
		} else if (!strcmp(line, "busy")) {
			printf("busy %d\n", ol_fs_busy());
		} else if (!strcmp(line, "last")) {
			printf("last ok %d error %s\n", fs_stub_last.ok, fs_stub_last.error ? fs_stub_last.error : "-");
		} else if (!strcmp(line, "deliver")) {
			int was = fs_stub_busy;
			fs_stub_deliver();
			printf("deliver %d\n", was);
		} else if (!strcmp(line, "wiring")) {
			/* Follow the actual link; other root rows and pages can be added. */
			const MenuItem* link = NULL;
			for (uint64_t i = 0; i < kPages[0].count; ++i) {
				const MenuItem* row = &kPages[0].items[i];
				if (row->type == 1 && !strcmp(row->label, "Settings Menu")) link = row;
			}
			if (!link || link->page >= page_count() || kPages[link->page].items != kSettings) {
				puts("missing settings link");
				continue;
			}
			const MenuPage* p = &kPages[link->page];
			printf("wiring %u %u %s settings %u rows", link->type, link->page, link->label, (unsigned)p->count);
			for (uint64_t i = 0; i < p->count; ++i) {   /* type:action, "-" for rows that are not actions */
				const MenuItem* r = &p->items[i];
				if (r->type == 0) printf(" %u:%u", r->type, r->action);
				else printf(" %u:-", r->type);
			}
			putchar('\n');
		} else if (!strncmp(line, "set ", 4)) {
			int i = 0, v = 0;
			if (sscanf(line + 4, "%d %d", &i, &v) == 2 && i >= 0 && i < (int)n) *rows[i]->value = v;
			puts("set ok");
		} else if (!strncmp(line, "choices ", 8)) {
			int i = atoi(line + 8);
			fputs("choices", stdout);
			if (i >= 0 && i < (int)n && rows[i]->type == 4 && rows[i]->names)
				for (int j = 0; j <= rows[i]->max; ++j) printf(" %s", rows[i]->names[j]);
			putchar('\n');
		} else if (!strncmp(line, "range ", 6)) {
			int i = 0;
			if (sscanf(line + 6, "%d", &i) == 1 && i >= 0 && i < (int)n) printf("range %d %d %d\n", rows[i]->min, rows[i]->max, rows[i]->step);
			else puts("range -");
		} else if (!strncmp(line, "defer ", 6)) {
			fs_stub_defer = atoi(line + 6) != 0;
			printf("defer %d\n", fs_stub_defer);
		} else if (!strncmp(line, "fail ", 5)) {
			snprintf(fail_reason, sizeof fail_reason, "%s", line + 5);
			fs_stub_fail = fail_reason;
			printf("fail %s\n", fs_stub_fail);
		} else if (!strcmp(line, "qbuild")) {
			const MenuItem* qr[3] = {&q_rows[0], &q_rows[1], &q_rows[2]};
			char text[256];
			unsigned len = settings_build_json(qr, 3, text, sizeof text);
			printf("qbuild %.*s\n", (int)len, text);
		} else if (!strncmp(line, "qset ", 5)) {
			int a = 0, b = 0, c = 0;
			if (sscanf(line + 5, "%d %d %d", &a, &b, &c) == 3) q_toggle = a, q_slider = b, q_list = c;
			printf("qvalues %d %d %d\n", q_toggle, q_slider, q_list);
		} else if (!strcmp(line, "qvalues")) {
			printf("qvalues %d %d %d\n", q_toggle, q_slider, q_list);
		} else if (!strncmp(line, "qapply ", 7)) {
			const MenuItem* qr[3] = {&q_rows[0], &q_rows[1], &q_rows[2]};
			printf("qapply %d\n", settings_apply_json(qr, 3, line + 7, (unsigned)strlen(line + 7)));
		} else if (!strcmp(line, "purecount")) {
			const MenuPage pages[2] = {{q_rows, 3}, {0, 9}};
			const MenuItem* out[8];
			printf("purecount %u\n", settings_collect(pages, 2, out, 8));
		} else {
			puts("bad-command");
		}
		fflush(stdout);
	}
	return 0;
}
