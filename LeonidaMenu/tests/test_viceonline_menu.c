/* Host shim for the ViceOnline module: a scripted keyboard (osk.h) and small accessors for the ctypes test.
 * Built together with viceonline_menu.c, vo_wire.c, tables/menu_viceonline.c, vo_net_mem.c and fx_host_stub.c
 * into one shared library; the test loads it twice to get two independent menu instances. */
#include "osk.h"
#include "fx.h"
#include "offsets.h"
#include "viceonline_menu.h"
#include "vo_wire.h"
#include <string.h>

/* Scripted keyboard. */
char osk_host_title[8][64]; int osk_host_opens;
char osk_host_answer[160]; int osk_host_result; int osk_host_refuse;
static int s_open;
int ol_osk_open(const char* title, const char* def)
{
	(void)def;
	if (osk_host_refuse || s_open) return 0;
	if (osk_host_opens < 8) { strncpy(osk_host_title[osk_host_opens], title, 63); }
	++osk_host_opens;
	s_open = 1;
	return 1;
}
int ol_osk_poll(char* out, unsigned cap)
{
	int r = osk_host_result;
	if (!s_open || !r) return 0;
	s_open = 0;
	osk_host_result = 0;
	if (r == 1) { strncpy(out, osk_host_answer, cap - 1); out[cap - 1] = 0; }
	return r;
}
void osk_host_type(const char* text, int result) { strncpy(osk_host_answer, text, sizeof osk_host_answer - 1); osk_host_result = result; }

/* Simulate the waypoint pointer and the v0.6 blip fields, not host memory at game addresses. */
float vo_test_waypoint[2];
int vo_test_waypoint_present, vo_test_waypoint_disabled;
uint64_t fx_read64(uintptr_t addr)
{
	if (addr == GAME_WAYPOINT_BLIP) return vo_test_waypoint_present ? 0x1000 : 0;
	return addr == 0x10d0 ? fx_xy(vo_test_waypoint[0], vo_test_waypoint[1]) : 0;
}
uint32_t fx_read32(uintptr_t addr)
{
	return addr == 0x1148 && vo_test_waypoint_disabled ? 1u << 16 : 0;
}

/* Row dump for the comparison with the v0.6 list. */
int probe_row(int page, int row, int* type, int* target, int* action, int* arg, char* label, int* min, int* max, int* step,
              int* value, char* text)
{
	MenuItem it;
	char scratch[160];
	if (!viceonline_menu_item(page, row, &it, scratch)) return 0;
	*type = it.type; *target = it.page; *action = it.action; *arg = it.arg;
	strcpy(label, it.label);
	*min = it.min; *max = it.max; *step = it.step;
	*value = it.value ? *it.value : -1;
	text[0] = 0;
	if (it.text) strcpy(text, it.text);
	return 1;
}
int probe_toggle(int page, int row, int set)
{
	MenuItem it;
	char scratch[160];
	if (!viceonline_menu_item(page, row, &it, scratch) || !it.value) return -1;
	*it.value = set;
	return *it.value;
}
int probe_sizes(void) { return VO_REC_SIZE * 1000 + VO_EV_SIZE; }
int probe_text_ok(int page, int row)
{
	MenuItem it;
	char scratch[160];
	if (!viceonline_menu_item(page, row, &it, scratch)) return 0;
	return it.type != 5 || it.text != 0;
}
