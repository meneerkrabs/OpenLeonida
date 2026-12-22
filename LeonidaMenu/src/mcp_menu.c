/* Menu MCP tools that read and drive menu rows without a controller (see mcp_menu.h).
 *
 *   menu_page  {page, first?}     -> "page=<n> title=<title> count=<n>" and one line per row
 *                                    "\n<row>|<type>|<action>|<arg>|<value>|<label>"
 *   menu_set   {page, row, value} -> "row=<r> value=<v>"          (toggle, slider and choice rows)
 *   menu_run   {page, row}        -> "ran action=<a> arg=<arg>"   (action rows, choice rows with an action)
 *   menu_state {}                 -> "open=<0|1> page=<n> sel=<n> depth=<n>"
 *
 * Nothing here touches the game: rows are read through get_item/page_items, values are written through
 * MenuItem.value (the same pointer change() in pad.c writes through) and actions go through run_action, exactly
 * as an OK press on that row would. No allocation, no libc. */
#include <stdbool.h>
#include "mdsl_runtime.h"
#include <stdint.h>

#include "mcp_json.h"
#include "mcp_menu.h"
#include "spooner_browser.h"
#include "objectbrowser.h"
#include "types.h"
#include "items.h"       /* get_item, page_items */
#include "pad.h"         /* go, run_action */
#include "tables.h"      /* kPages: only its declared length is used */
#include "self_menu.h"
#include "teleport_rest_menu.h"
#include "world_rest_menu.h"
#include "debug_menu.h"
#include "community_presets_menu.h"
#include "camera_menu.h"
#include "playermodel_menu.h"
#include "esp_menu.h"
#include "vehsub_menu.h"
#include "vehx_menu.h"
#include "patches_menu.h"   /* self_menu_page */
#include "weapon_menu.h" /* WEAPON_MENU_PAGE..WEAPON_GUNMODES_PAGE */
#include "anim_effects.h" /* Quick preset rows on pages 54..58 */

/* Declared here instead of through globals.h so the host test needs none of the menu's other state. */
extern int32_t g_open, g_page, g_sel, g_depth, g_valRev, g_maxVisible;
extern bool g_lblQuiet;

#define MM_OK   ",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\""
#define MM_ERR  ",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\""
#define MM_END  "\"}]}}"
#define MM_MORE "\\n...truncated"
/* A label or title is copied up to this many bytes, cut on a character boundary. */
#define MM_LABEL_MAX 512

static unsigned mm_len(const char *s){ unsigned n = 0; while(s[n]) n++; return n; }

/* A page id page_items/get_item can take: the kPages table, the Self pages and the Weapon pages (the two
 * ranges pad.c's page_items and items.c's get_item route to their own modules above the table). Anything else
 * would index kPages out of bounds. */
static int mm_page_ok(int32_t page)
{
	/* Only page ids that really exist. A range that reaches past a module's pages made menu_page read a table it
	 * does not own; on the console that killed the game through the MCP API. Keep every range on its header's enum. */
#ifdef OL_MDSL
	if(mdsl_page(page)) return mdsl_count(page) != 0;
#endif
	if(page >= 0 && page < (int32_t)(sizeof kPages / sizeof *kPages)) return 1;
	if(page == OL_DEBUG_NAV_PAGE) return 1;
	if(page == COMMUNITY_MAP_INDEX_PAGE || page == COMMUNITY_VEHICLE_INDEX_PAGE) return 1;
	if(page == 96 || page == 97) return 1;                     /* Wanted / Stats */
	if(page == 171 || page == 172) return 1;                   /* settings_hotkeys: Layout, Hotkeys */
	if(page >= 136 && page <= 140) return 1;                   /* playermodel: 5 pages */
	if(page >= 98 && page <= 101) return 1;                    /* camera: CAMERA_PAGE_COUNT 4 */
	if(page >= 90 && page <= 95) return 1;                     /* weapon: 6 pages */
	if(page >= 149 && page <= 153) return 1;                   /* world_rest: 5 pages */
	if(page >= 165 && page <= 170) return 1;                   /* esp: 6 pages */
	if(page == 159) return 1;                                  /* teleport_rest: vehicles */
	if(page >= 185 && page <= 189) return 1;                   /* xml_slots: 5 pages */
	if(page >= 130 && page <= 134) return 1;                   /* vehsub: 5 pages */
	if(page == 123 || page == 124) return 1;                   /* vehx */
	if(page >= 104 && page <= 107) return 1;                   /* patches: 4 pages */
	if(page >= 113 && page <= 121) return 1;                   /* ipl 113/114/120, particles 115/116, gamemods 117/118/119/121 */
	if(page >= 143 && page <= 145) return 1;                   /* viceonline: 3 pages */
	if (spooner_browser_page(page)) return 1;
	if (objectbrowser_page(page)) return 1;
	return self_menu_page(page) != 0;
}

/* Appends a decimal int32 at q (at most 11 bytes); returns the new end. */
static char *mm_int(char *q, int32_t v)
{
	char d[10]; int n = 0;
	uint32_t u = v < 0 ? 0u - (uint32_t)v : (uint32_t)v;
	do { d[n++] = (char)('0' + u % 10); u /= 10; } while(u);
	if(v < 0) *q++ = '-';
	while(n) *q++ = d[--n];
	return q;
}

static char *mm_str(char *q, const char *s){ while(*s) *q++ = *s++; return q; }

/* Length of the well-formed UTF-8 sequence at s (1..4), or 0 when the bytes there are not one. */
static unsigned mm_utf8(const unsigned char *s)
{
	unsigned c = s[0], n;
	if(c < 0x80) return 1;
	if(c >= 0xc2 && c <= 0xdf) n = 2;
	else if(c >= 0xe0 && c <= 0xef) n = 3;
	else if(c >= 0xf0 && c <= 0xf4) n = 4;
	else return 0;
	for(unsigned i = 1; i < n; i++) if((s[i] & 0xc0) != 0x80) return 0;   /* a NUL ends the scan here too */
	if(c == 0xe0 && s[1] < 0xa0) return 0;   /* overlong */
	if(c == 0xed && s[1] > 0x9f) return 0;   /* surrogates */
	if(c == 0xf0 && s[1] < 0x90) return 0;   /* overlong */
	if(c == 0xf4 && s[1] > 0x8f) return 0;   /* above U+10FFFF */
	return n;
}

/* Appends menu text as the inside of a JSON string: quote and backslash escaped, control bytes as a space (so
 * a row stays one line), bytes that are not UTF-8 as '?'. Reads at most MM_LABEL_MAX bytes and writes at most
 * twice that. A null text is empty. */
static char *mm_text(char *q, const char *s)
{
	const unsigned char *u = (const unsigned char *)s;
	unsigned used = 0;
	if(!u) return q;
	while(*u){
		unsigned n = mm_utf8(u), take = n ? n : 1;
		if(used + take > MM_LABEL_MAX) break;
		if(!n) *q++ = '?';
		else if(n > 1) for(unsigned i = 0; i < n; i++) *q++ = (char)u[i];
		else if(*u == '"' || *u == '\\'){ *q++ = '\\'; *q++ = (char)*u; }
		else *q++ = *u < 0x20 || *u == 0x7f ? ' ' : (char)*u;
		u += take; used += take;
	}
	return q;
}

/* A JSON integer that fits int32: -?(0|[1-9][0-9]*), nothing else (no fraction, exponent, sign or quotes). */
static int mm_i32(Slice v, int32_t *out)
{
	const char *p = v.s, *e = v.e;
	if(!p || p >= e) return 0;
	int neg = *p == '-'; if(neg) p++;
	if(p >= e || (*p == '0' && e - p > 1)) return 0;
	uint32_t x = 0;
	for(; p < e; p++){
		if(*p < '0' || *p > '9' || x > 214748364u) return 0;
		x = x * 10 + (uint32_t)(*p - '0');
		if(x > 2147483648u) return 0;
	}
	if(!neg && x > 2147483647u) return 0;
	*out = neg ? (int32_t)(0u - x) : (int32_t)x;
	return 1;
}

/* Reads the arguments object into out[0..n) by key name. Bit i of the result says keys[i] was present.
 * -1 when the arguments are not one object, carry a key outside keys[], repeat a key, or hold a value that is
 * not an int32. Absent arguments count as an empty object. */
static int mm_args(Slice args, const char *const *keys, int n, int32_t *out)
{
	int seen = 0;
	if(!args.s || args.s == args.e) return 0;
	Reader r = {args.s, args.e};
	if(!eat(&r, '{')) return -1;
	if(!eat(&r, '}')){
		do {
			ws(&r); Slice k = {r.p, 0}; if(!string(&r)) return -1; k.e = r.p;
			if(!eat(&r, ':')) return -1;
			ws(&r); Slice v = {r.p, 0}; if(!val(&r, 0)) return -1; v.e = r.p;
			int i = 0; while(i < n && !eq(k, keys[i])) i++;
			if(i == n || (seen >> i & 1) || !mm_i32(v, &out[i])) return -1;
			seen |= 1 << i;
		} while(eat(&r, ','));
		if(!eat(&r, '}')) return -1;
	}
	ws(&r);
	return r.p == r.end ? seen : -1;
}

/* Writes one complete reply (prefix, text, closing) or nothing. 1 when it fitted. */
static int mm_reply(char **pp, char *end, const char *pre, const char *text)
{
	char *p = *pp;
	if((unsigned long)(end - p) < (unsigned long)mm_len(pre) + mm_len(text) + mm_len(MM_END)) return 0;
	add(&p, end, pre); add(&p, end, text); add(&p, end, MM_END);
	*pp = p; return 1;
}

/* get_item without queueing label requests: listing a page from here must not fill the 64-slot label ring the
 * drawn page uses (pad.c does the same around its own row scans). */
static int mm_item(int32_t page, int32_t row, MenuItem *item, char *label)
{
	bool quiet = g_lblQuiet;
	g_lblQuiet = true;
	int ok = get_item(page, row, item, label);
	g_lblQuiet = quiet;
	return ok;
}

static int mm_count(int32_t page){ int32_t n = page_items(page); return n < 0 ? 0 : n; }

/* The rows whose value pointer the menu itself reads when it draws them (draw_row in layout_rows.c: submenu
 * rows with a value, toggles, sliders, choices). */
static int mm_has_value(const MenuItem *item){ return item->value && item->type >= 1 && item->type <= 4; }

static int mm_page(Slice args, char **pp, char *end)
{
	static const char *const keys[] = {"page", "first"};
	/* One row: "\n" + four numbers and separators (at most 40 bytes) + an escaped label. */
	static char line[2 * MM_LABEL_MAX + 64];
	static char label[256];
	int32_t a[2] = {0, 0};
	int seen = mm_args(args, keys, 2, a);
	if(seen < 0 || !(seen & 1))
		return mm_reply(pp, end, MM_ERR, "menu_page needs integer page and optional integer first; no other fields");
	if(!mm_page_ok(a[0])) return mm_reply(pp, end, MM_ERR, "menu_page: page out of range");
	int32_t page = a[0], first = a[1], count = mm_count(page);
	if(first < 0 || first > count) return mm_reply(pp, end, MM_ERR, "menu_page: first out of range");

	bool quiet = g_lblQuiet;
	g_lblQuiet = true;
	const char *title = menu_page_title(page);
	g_lblQuiet = quiet;
	char *q = mm_str(line, "page="); q = mm_int(q, page);
	q = mm_str(q, " title="); q = mm_text(q, title);
	q = mm_str(q, " count="); q = mm_int(q, count);
	/* Every step keeps room for the truncation line and the closing, so the reply always ends well formed. */
	const unsigned long tail = (unsigned long)mm_len(MM_MORE) + mm_len(MM_END);
	char *p = *pp;
	if((unsigned long)(end - p) < (unsigned long)mm_len(MM_OK) + (unsigned long)(q - line) + tail) return 0;
	add(&p, end, MM_OK); addn(&p, end, line, q);
	for(int32_t row = first; row < count; row++){
		MenuItem item;
		label[0] = 0;
		q = mm_str(line, "\\n"); q = mm_int(q, row);
		if(!mm_item(page, row, &item, label)){
			q = mm_str(q, "|-|-|-|-|");   /* the menu has no row here right now; the line keeps the numbering */
		} else {
			*q++ = '|'; q = mm_int(q, item.type);
			*q++ = '|'; q = mm_int(q, item.action);
			*q++ = '|'; q = mm_int(q, item.arg);
			*q++ = '|';
			if(mm_has_value(&item)) q = mm_int(q, *item.value); else *q++ = '-';
			*q++ = '|'; q = mm_text(q, item.label);
		}
		if((unsigned long)(end - p) < (unsigned long)(q - line) + tail){ add(&p, end, MM_MORE); break; }
		addn(&p, end, line, q);
	}
	add(&p, end, MM_END);
	*pp = p; return 1;
}

/* Shared front of menu_set and menu_run: page and row checked, the row fetched. 0 = proceed, otherwise the
 * value to return (an error reply was attempted). */
static int mm_row(const char *tool, int32_t page, int32_t row, MenuItem *item, char *label, char **pp, char *end, int *done)
{
	char msg[48], *q = mm_str(msg, tool);
	const char *why = 0;
	if(!mm_page_ok(page)) why = ": page out of range";
	else if(row < 0 || row >= mm_count(page)) why = ": row out of range";
	else if(!mm_item(page, row, item, label)) why = ": row not available";
	if(!why) return 0;
	*mm_str(q, why) = 0;
	*done = mm_reply(pp, end, MM_ERR, msg);
	return 1;
}

static int mm_set(Slice args, char **pp, char *end)
{
	static const char *const keys[] = {"page", "row", "value"};
	static char label[256];
	int32_t a[3] = {0, 0, 0};
	MenuItem item;
	int done = 0;
	if(mm_args(args, keys, 3, a) != 7)
		return mm_reply(pp, end, MM_ERR, "menu_set needs integer page, row and value; no other fields");
	if(mm_row("menu_set", a[0], a[1], &item, label, pp, end, &done)) return done;
	if(!item.value || item.type < 2 || item.type > 4) return mm_reply(pp, end, MM_ERR, "menu_set: row has no value");
	/* The values change() in pad.c can leave behind: 0/1 for a toggle, min..max for a slider, 0..max for a choice. */
	int32_t lo = item.type == 3 ? item.min : 0, hi = item.type == 2 ? 1 : item.max, v = a[2];
	if(v > hi) v = hi;
	if(v < lo) v = lo;
	char text[40], *q = mm_str(text, "row="); q = mm_int(q, a[1]); q = mm_str(q, " value="); q = mm_int(q, v); *q = 0;
	if((unsigned long)(end - *pp) < (unsigned long)mm_len(MM_OK) + mm_len(text) + mm_len(MM_END)) return 0;   /* before the write */
#ifdef OL_MDSL
	if(mdsl_page(a[0])) {
		if(!mdsl_set(a[0], a[1], v)) return mm_reply(pp, end, MM_ERR, "menu_set: MDSL refused");
		return mm_reply(pp, end, MM_OK, text);
	}
#endif
	*item.value = v;
	if(item.value == &g_maxVisible) go(g_page, g_sel);   /* as change(): keep the selection inside the new window */
	++g_valRev;
	return mm_reply(pp, end, MM_OK, text);
}

static int mm_run(Slice args, char **pp, char *end)
{
	static const char *const keys[] = {"page", "row"};
	static char label[256];   /* item.label may point here; it has to live through run_action */
	int32_t a[2] = {0, 0};
	MenuItem item;
	int done = 0;
	if(mm_args(args, keys, 2, a) != 3)
		return mm_reply(pp, end, MM_ERR, "menu_run needs integer page and row; no other fields");
	if(mm_row("menu_run", a[0], a[1], &item, label, pp, end, &done)) return done;
	/* Quick animation presets are browse rows: the OK press in pad_hook plays them, so do the same here. */
	if(item.type == MENU_ITEM_BROWSE && a[0] >= 54 && a[0] <= 58) {
		if((unsigned long)(end - *pp) < mm_len(MM_OK "anim accepted=-2147483648" MM_END)) return 0;
		int n = anim_effects_quick(a[0] - 54, a[1], g_animTarget);
		char t2[32], *q2 = mm_str(t2, "anim accepted="); q2 = mm_int(q2, n); *q2 = 0;
		return mm_reply(pp, end, MM_OK, t2);
	}
	/* A submenu row: entering it is what an OK press does, so the MCP client can walk the whole menu. */
	if(item.type == 1){   /* submenu only: a separator (6) and a browse row (7) have no destination */
		if(g_depth >= 8) return mm_reply(pp, end, MM_ERR, "menu_run: submenu stack full");
		if((unsigned long)(end - *pp) < mm_len(MM_OK "entered page=-2147483648" MM_END)) return 0;
		if(!pad_enter(&item, a[0], a[1])) return mm_reply(pp, end, MM_ERR, "menu_run: submenu refused");
		{
			char t3[48], *q3 = mm_str(t3, "entered page="); q3 = mm_int(q3, g_page); *q3 = 0;
			return mm_reply(pp, end, MM_OK, t3);
		}
	}
	/* The rows an OK press hands to run_action (pad_hook in pad.c). */
	if(!(item.type == 0 || (item.type == 4 && item.action))) return mm_reply(pp, end, MM_ERR, "menu_run: row is not runnable");
	char text[48], *q = mm_str(text, "ran action="); q = mm_int(q, item.action); q = mm_str(q, " arg="); q = mm_int(q, item.arg); *q = 0;
	if((unsigned long)(end - *pp) < (unsigned long)mm_len(MM_OK) + mm_len(text) + mm_len(MM_END)) return 0;   /* before the action */
#ifdef OL_MDSL
	if(mdsl_page(a[0]) || (!a[0] && item.action == MDSL_OPEN)) {
		int ok = a[0] ? mdsl_run(a[0], a[1]) : mdsl_enter(0, a[1]);
		return ok ? mm_reply(pp, end, MM_OK, text) : mm_reply(pp, end, MM_ERR, "menu_run: MDSL refused");
	}
#endif
	go(a[0], a[1]);        /* run_action picks its handler by g_page; g_open and the back stack stay as they are */
	run_action(&item);
	return mm_reply(pp, end, MM_OK, text);
}

/* menu_state: no arguments reports; {"open":0|1} opens or closes the menu and {"page":N} jumps to a page, both for
 * the embedded MCP client so the player never has to press L3 + Square. Unknown fields are refused. */
static int mm_state(Slice args, char **pp, char *end)
{
	double dv = 0;
	if(args.s){                        /* only "open" and "page" may appear; anything else is a mistake */
		Reader r = {args.s, args.e};
		if(!eat(&r, '{')) return mm_reply(pp, end, MM_ERR, "menu_state takes no arguments");
		if(!eat(&r, '}')){
			for(;;){
				ws(&r);
				Slice key = {r.p, 0};
				if(!string(&r)) return mm_reply(pp, end, MM_ERR, "menu_state takes no arguments");
				key.e = r.p;
				if(!eat(&r, ':')) return mm_reply(pp, end, MM_ERR, "menu_state takes no arguments");
				ws(&r);
				Slice v = {r.p, 0};
				if(!val(&r, 0)) return mm_reply(pp, end, MM_ERR, "menu_state takes no arguments");
				v.e = r.p;
				int is_open = eq(key, "open"), is_page = eq(key, "page");
				if(!is_open && !is_page) return mm_reply(pp, end, MM_ERR, "menu_state takes no arguments");
				if(!num(v, &dv)) return mm_reply(pp, end, MM_ERR, "menu_state: open and page are numbers");
				if(is_open){
					if(dv != 0 && dv != 1) return mm_reply(pp, end, MM_ERR, "menu_state: open is 0 or 1");
					g_open = dv != 0;
				} else {
					if(dv < 0 || dv > 1000 || !mm_page_ok((int32_t)dv)) return mm_reply(pp, end, MM_ERR, "menu_state: page out of range");
					if ((int32_t)dv == OL_SPOONER_PED_LIST)
						return mm_reply(pp, end, MM_ERR, "menu_state: choose a ped category first");
					if ((int32_t)dv == OL_SPOONER_CATALOG)
						return mm_reply(pp, end, MM_ERR, "menu_state: choose an All objects category first");
					if (spooner_browser_page((int32_t)dv) && !spooner_browser_enter((int32_t)dv, 0))
						return mm_reply(pp, end, MM_ERR, "menu_state: Spooner page not ready");
					if ((int32_t)dv == OBJECTBROWSER_MODELS)
						return mm_reply(pp, end, MM_ERR, "menu_state: choose an All objects category first");
					g_page = (int32_t)dv; g_sel = 0; ++g_valRev;
				}
				if(eat(&r, '}')) break;
				if(!eat(&r, ',')) return mm_reply(pp, end, MM_ERR, "menu_state takes no arguments");
			}
		}
		ws(&r);
		if(r.p != r.end) return mm_reply(pp, end, MM_ERR, "menu_state takes no arguments");
	}
	char text[72], *q = mm_str(text, "open="); *q++ = g_open ? '1' : '0';
	q = mm_str(q, " page="); q = mm_int(q, g_page);
	q = mm_str(q, " sel="); q = mm_int(q, g_sel);
	q = mm_str(q, " depth="); q = mm_int(q, g_depth); *q = 0;
	return mm_reply(pp, end, MM_OK, text);
}

int ol_mcp_menu(const char *ns, const char *ne, const char *as, const char *ae, char **p, char *end)
{
	Slice name = {ns, ne}, args = {as, ae};
	if(!p || !*p || !end || *p > end) return 0;
	if(!as || !ae) args.s = args.e = 0;
	if(eq(name, "menu_page")) return mm_page(args, p, end);
	if(eq(name, "menu_set")) return mm_set(args, p, end);
	if(eq(name, "menu_run")) return mm_run(args, p, end);
	if(eq(name, "menu_state")) return mm_state(args, p, end);
	return 0;
}
