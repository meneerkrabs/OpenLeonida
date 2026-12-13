/* Host-only stand-ins for what mcp_menu.c calls in the menu: a few fixed pages, the globals it reads and
 * writes, and counters so test_mcp_menu.py can see every call. No game, no real menu tables. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "types.h"
#include "mcp_menu.h"

/* The dispatcher test also links mcp_host_stub.c, which already defines g_page. */
#ifdef MCP_MENU_STUB_NO_PAGE
extern int32_t g_page;
#else
int32_t g_page;
#endif
int32_t g_sel, g_open, g_depth, g_valRev, g_maxVisible = 18;
bool g_lblQuiet;

int32_t host_toggle = 1, host_slider = 10, host_choice = 2, host_choice_run = 0, host_font = 9;
int host_run_n, host_run_action, host_run_arg, host_run_page, host_run_sel, host_run_label_ok;
int host_go_n, host_go_page, host_go_sel;
/* anim_effects.c stand-in: records what the Quick preset rows (pages 54..58) hand over. */
int32_t g_animTarget;
int host_anim_n, host_anim_group, host_anim_row, host_anim_target, host_anim_accept = 1;
int anim_effects_quick(int group, int row, int target_mode)
{
	++host_anim_n; host_anim_group = group; host_anim_row = row; host_anim_target = target_mode;
	return host_anim_accept;
}
int host_loud_items, host_bad_page, host_title_loud;

static const char *const kNames[] = {"a", "b", "c", "d"};
static const MenuItem kOne[] = {
	{.type = 0, .action = 12, .arg = 7, .label = "Do thing"},
	{.type = 1, .page = 9, .arg = 3, .label = "Sub > menu"},
	{.type = 2, .label = "Toggle", .value = &host_toggle},
	{.type = 3, .label = "Slider", .value = &host_slider, .min = -5, .max = 50, .step = 5},
	{.type = 4, .label = "Choice", .value = &host_choice, .max = 3, .names = kNames},
	{.type = 4, .action = 21, .arg = -4, .label = "Choice+run", .value = &host_choice_run, .max = 2, .names = kNames},
	{.type = 5, .label = "Info", .text = "x"},
	{.type = 6, .label = "Separator"},
	{.type = MENU_ITEM_BROWSE, .label = "Browse"},
	{.type = 0, .action = 200, .arg = INT32_MIN, .label = "He said \"hi\" \\ a|b\n\ttab \xc3\xa9"},
	{0}, /* row 10 is built in get_item with a label in the caller's buffer */
	{.type = 2, .label = "No value"},
	{.type = 3, .label = "Rows", .value = &g_maxVisible, .min = 6, .max = 18, .step = 1},
	{.type = 1, .page = 2, .label = "Font", .value = &host_font},
};
static char kLong[602];

static int known(int page)
{
	return (page >= 0 && page < 84) || page == 84 || (page >= 90 && page <= 95);
}

int self_menu_page(int32_t page) { return page == 84; }
int world_rest_menu_page(int32_t page) { return page >= 149 && page <= 153; }
int vehsub_menu_page(int32_t page) { (void)page; return 0; }
int camera_menu_page(int32_t page) { return page >= 98 && page <= 101; }
int playermodel_menu_page(int32_t page) { return page >= 136 && page <= 140; }
int patches_menu_page(int32_t page) { return page >= 104 && page <= 107; }
int teleport_rest_menu_page(int32_t page) { return page == 159; }
int esp_menu_page(int32_t page) { return page >= 165 && page <= 170; }
int32_t esp_menu_route(int32_t page) { return page; }

int32_t page_items(int32_t page)
{
	if (!known(page)) { ++host_bad_page; return 0; }
	switch (page) {
	case 1: return 14;
	case 2: return 600;
	case 4: return 3;
	case 6: return 3;
	case 55: return 2;
	case 84: return 1;
	case 90: return 1;
	default: return 0;
	}
}

int get_item(int page, int index, MenuItem *item, char *label)
{
	if (!known(page)) { ++host_bad_page; return 0; }
	if (!g_lblQuiet) ++host_loud_items;
	if (index < 0 || index >= page_items(page)) return 0;
	switch (page) {
	case 1:
		*item = kOne[index];
		if (index == 10) {
			snprintf(label, 256, "Dyn %d", index);
			*item = (MenuItem){.action = 5, .arg = index, .label = label};
		}
		return 1;
	case 2: {
		int n = snprintf(label, 256, "Row %d ", index);
		for (int i = 0; i < index % 40; ++i) label[n++] = 'x';
		label[n] = 0;
		*item = (MenuItem){.action = 5, .arg = index * 1000 - 5, .label = label};
		return 1;
	}
	case 4:
		if (index == 1) return 0;
		*item = (MenuItem){.type = 2, .label = "Four", .value = &host_toggle};
		return 1;
	case 55:
		*item = (MenuItem){.type = MENU_ITEM_BROWSE, .label = "Preset"};
		return 1;
	case 6:
		if (!kLong[0]) {
			kLong[0] = 'a';
			for (int i = 0; i < 300; ++i) { kLong[1 + 2 * i] = (char)0xc3; kLong[2 + 2 * i] = (char)0xa9; }
		}
		*item = (MenuItem){.type = 5, .label = kLong};
		return 1;
	default:
		*item = (MenuItem){.action = 3, .arg = page, .label = "Area row"};
		return 1;
	}
}

const char *menu_page_title(int page)
{
	if (!g_lblQuiet) ++host_title_loud;
	switch (page) {
	case 1: return "Test \"Page\"";
	case 2: return "Big";
	case 3: return "Empty";
	case 4: return 0;
	default: return "Main Menu";
	}
}

void go(int32_t page, int32_t selection)
{
	++host_go_n; host_go_page = page; host_go_sel = selection;
	g_page = page; g_sel = selection;
}

void run_action(const MenuItem *item)
{
	++host_run_n; host_run_action = item->action; host_run_arg = item->arg;
	host_run_page = g_page; host_run_sel = g_sel;
	host_run_label_ok = item->label && item->label[0];
}

/* What ol_mcp_dispatch does around a tool: the reply prefix first, one byte kept for the terminator.
 * name is the JSON string token ("\"menu_page\""), args the JSON value or NULL when the request had none.
 * Returns the reply length, -1 when the tool did not answer, -2 when it did not answer but moved the cursor. */
int host_call(const char *name, const char *args, char *out, unsigned cap)
{
	static const char pre[] = "{\"jsonrpc\":\"2.0\",\"id\":7";
	char *p = out, *end = out + cap - 1;
	for (const char *s = pre; *s; ++s) *p++ = *s;
	char *before = p;
	int ok = ol_mcp_menu(name, name + strlen(name), args, args ? args + strlen(args) : 0, &p, end);
	if (!ok) return p == before ? -1 : -2;
	*p = 0;
	return (int)(p - out);
}

/* Generated Spooner pages are covered by test_spooner_browse.py. */
int spooner_browser_page(int page) { (void)page; return 0; }
int spooner_browser_enter(int page, int arg) { (void)page; (void)arg; return 0; }
int objectbrowser_page(int page) { (void)page; return 0; }
