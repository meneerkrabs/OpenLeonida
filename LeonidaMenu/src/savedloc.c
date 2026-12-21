/* Teleport > Saved locations (contract: savedloc.h). Freestanding: no libc, static buffers only. */
#include "savedloc.h"
#include "tp_safety.h"
#include "fs_client.h"
#include "rpc_box.h"
#include "osk.h"
#include <stddef.h>
#include <stdint.h>
extern void *malloc(unsigned long);

/* ---- pure XML scan ---------------------------------------------------------------------------------------- */
static bool space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static bool digit(char c) { return c >= '0' && c <= '9'; }
/* text -> double for [-]digits[.digits][(e|E)[-]digits]; *end gets the first unread byte. */
static double number(const char* s, const char** end)
{
	bool neg = false;
	if (*s == '-') { neg = true; ++s; } else if (*s == '+') ++s;
	double v = 0; bool any = false;
	while (digit(*s)) { v = v * 10 + (*s - '0'); ++s; any = true; }
	if (*s == '.') {
		double f = 0.1; ++s;
		while (digit(*s)) { v += (*s - '0') * f; f *= 0.1; ++s; any = true; }
	}
	if (!any) { *end = NULL; return 0; }
	if (*s == 'e' || *s == 'E') {
		const char* q = s + 1; bool eneg = false;
		if (*q == '-') { eneg = true; ++q; } else if (*q == '+') ++q;
		if (digit(*q)) {
			int ex = 0;
			while (digit(*q)) {
				if (ex > (308 - (*q - '0')) / 10) { *end = NULL; return 0; }
				ex = ex * 10 + (*q - '0'); ++q;
			}
			double m = 1;
			for (int i = 0; i < ex; ++i) m *= 10;
			v = eneg ? v / m : v * m;
			s = q;
		}
	}
	*end = s;
	return neg ? -v : v;
}
/* Copies a quoted attribute value into out (cut to cap-1, NUL-terminated) with the five XML entities decoded. */
static void copy_text(const char* s, const char* e, char* out, unsigned cap)
{
	unsigned o = 0;
	while (s < e && o + 1 < cap) {
		char c = *s++;
		if (c == '&' && e - s >= 3 && s[0] == '#') { /* numeric entity: &#65; or &#x41; */
			unsigned v = 0; const char* q = s + 1; bool hex = *q == 'x' || *q == 'X';
			if (hex) ++q;
			while (q < e && (digit(*q) || (hex && ((*q | 32) >= 'a' && (*q | 32) <= 'f')))) { v = v * (hex ? 16 : 10) + (digit(*q) ? (unsigned)(*q - '0') : (unsigned)((*q | 32) - 'a' + 10)); ++q; }
			if (q < e && *q == ';') { out[o++] = (v && v < 128) ? (char)v : '?'; s = q + 1; continue; }
		}
		if (c == '&' && s < e) {
			const char* names[] = {"amp;", "lt;", "gt;", "quot;", "apos;"}; const char repl[] = {'&', '<', '>', '"', '\''};
			bool hit = false;
			for (unsigned i = 0; i < 5 && !hit; ++i) {
				unsigned l = 0; while (names[i][l]) ++l;
				if ((unsigned)(e - s) >= l) {
					bool same = true;
					for (unsigned k = 0; k < l; ++k) same = same && s[k] == names[i][k];
					if (same) { out[o++] = repl[i]; s += l; hit = true; }
				}
			}
			if (hit) continue;
		}
		out[o++] = c;
	}
	out[o] = 0;
}
int savedloc_parse(const char* buf, unsigned len, SavedLoc* out, unsigned max)
{
	int n = 0;
	for (unsigned i = 0; i + 9 < len && n < (int)max; ++i) {
		if (buf[i] != '<' || __builtin_memcmp(buf + i + 1, "Location", 8) != 0) continue;
		unsigned p = i + 9;
		if (p >= len || !(space(buf[p]) || buf[p] == '/' || buf[p] == '>')) continue;
		/* inside the start tag only: find its end, respecting quotes */
		unsigned e = p; char q = 0;
		while (e < len && (q || buf[e] != '>')) { if (!q && (buf[e] == '"' || buf[e] == '\'')) q = buf[e]; else if (q && buf[e] == q) q = 0; ++e; }
		if (e >= len) break; /* truncated tag */
		SavedLoc loc = {{0}, 0, 0, 0};
		bool have[3] = {false, false, false}, have_name = false;
		while (p < e) {
			while (p < e && (space(buf[p]) || buf[p] == '/')) ++p;
			if (p >= e || buf[p] == '>') break;
			unsigned a0 = p;
			while (p < e && !space(buf[p]) && buf[p] != '=') ++p;
			unsigned al = p - a0;
			while (p < e && space(buf[p])) ++p;
			if (p >= e || buf[p] != '=') continue;
			++p;
			while (p < e && space(buf[p])) ++p;
			if (p >= e || (buf[p] != '"' && buf[p] != '\'')) continue;
			char quote = buf[p++];
			unsigned v0 = p;
			while (p < e && buf[p] != quote) ++p;
			const char* end = 0;
			if (al == 1) {
				double d = number(buf + v0, &end);
				if (end == buf + p && tp_coord(d) && (buf[a0] != 'z' || tp_coord(d + 1))) {
					if (buf[a0] == 'x') { loc.x = (float)d; have[0] = true; }
					else if (buf[a0] == 'y') { loc.y = (float)d; have[1] = true; }
					else if (buf[a0] == 'z') { loc.z = (float)d; have[2] = true; }
				}
			} else if (al == 4 && __builtin_memcmp(buf + a0, "name", 4) == 0) {
				copy_text(buf + v0, buf + p, loc.name, SAVEDLOC_NAME); have_name = true;
			}
			if (p < e) ++p;
		}
		if (have[0] && have[1] && have[2] && have_name) out[n++] = loc;
		i = e;
	}
	return n;
}

/* ---- folder state machine --------------------------------------------------------------------------------- */
enum { ST_IDLE, ST_LISTING, ST_READING, ST_DONE };
static int state;
static int nlocs;
static SavedLoc locs[SAVEDLOC_MAX];
static char status[SAVEDLOC_NAME] = "(not loaded)";
static char curpath[160];
static char *names, *filebuf;
static char *sc_buf(char **slot) { if (!*slot) *slot = (char *)malloc(OL_FS_CAP); return *slot; }
static unsigned names_len, names_pos;
static void set_status(const char* s)
{
	unsigned i = 0;
	for (; s[i] && i + 1 < sizeof status; ++i) status[i] = s[i];
	status[i] = 0;
	/* the status row is cached per revision by gfx_tick.c: make it redraw (g_page lives in globals.c) */
	extern int32_t g_page;
	extern int32_t g_rev;
	if (g_page == 47) ++g_rev;
}
static char saved_msg[SAVEDLOC_NAME];   /* "Saved: <name>" survives the reload that follows a save */
static void finish(void)
{
	state = ST_DONE;
	if (nlocs >= SAVEDLOC_MAX) set_status("64 locations (folder cut)");
	else if (!nlocs) set_status("(no saved locations)");
	else {
		char t[40] = "Locations: "; unsigned o = 11; int v = nlocs; char d[12]; int m = 0;
		do { d[m++] = (char)('0' + v % 10); v /= 10; } while (v);
		while (m) t[o++] = d[--m];
		t[o] = 0; set_status(t);
	}
	if (saved_msg[0]) { set_status(saved_msg); saved_msg[0] = 0; }
}
static void next_file(void);
static void file_read(const OlFsResult* r, void* user)
{
	(void)user;
	if (r->ok && r->total <= r->len && r->len < OL_FS_CAP && sc_buf(&filebuf)) {
		/* the bytes live in the mailbox until this callback returns: take them now */
		__builtin_memcpy(sc_buf(&filebuf), r->data, r->len);
		sc_buf(&filebuf)[r->len] = 0;
		int k = savedloc_parse(sc_buf(&filebuf), r->len, locs + nlocs, SAVEDLOC_MAX - (unsigned)nlocs);
		if (k < 0) k = 0;
		nlocs += k;
	}
	next_file();
}
static void next_file(void)
{
	while (names_pos < names_len) {
		const char* name = sc_buf(&names) + names_pos;
		unsigned l = 0; while (names_pos + l < names_len && name[l]) ++l;
		names_pos += l + 1;
		if (l < 5 || name[l - 4] != '.' || name[l - 3] != 'x' || name[l - 2] != 'm' || name[l - 1] != 'l') continue;
		if (nlocs >= SAVEDLOC_MAX) break;
		unsigned o = 0; const char* dir = SAVEDLOC_PATH;
		for (; dir[o] && o + 1 < sizeof curpath; ++o) curpath[o] = dir[o];
		if (o + 1 + l + 1 >= sizeof curpath) continue;
		curpath[o++] = '/';
		for (unsigned k = 0; k < l; ++k) curpath[o++] = name[k];
		curpath[o] = 0;
		state = ST_READING;
		if (!ol_fs_read(curpath, 0, OL_FS_CAP - 1, file_read, 0)) { set_status("Read refused"); state = ST_DONE; }
		return;
	}
	finish();
}
static void listed(const OlFsResult* r, void* user)
{
	(void)user;
	if (!r->ok || r->len >= OL_FS_CAP || !sc_buf(&names)) {
		set_status(!r->ok ? "Folder failed" : "Folder too large");
		state = ST_DONE;
		return;
	}
	__builtin_memcpy(sc_buf(&names), r->data, r->len ? r->len : 0);
	names_len = r->len; names_pos = 0;
	next_file();
}
void savedloc_reset(void) { state = ST_IDLE; nlocs = 0; set_status("(not loaded)"); }
int savedloc_reload(void)
{
	if (state == ST_LISTING || state == ST_READING) return 0;
	nlocs = 0; set_status("(listing)");
	state = ST_LISTING;
	if (!ol_fs_list(SAVEDLOC_PATH, listed, 0)) { set_status("Folder refused"); state = ST_DONE; return 0; }
	return 1;
}
int savedloc_ready(void) { return state == ST_DONE; }
int savedloc_count(void) { return 2 + nlocs + 1; }
int savedloc_get(int row, SavedLoc* out)
{
	if (row < 2 || row > nlocs + 1 || !out) return 0;
	*out = locs[row - 2];
	return 1;
}
const char* savedloc_status(void) { return status; }

/* ---- save current location ------------------------------------------------------------------------------- */
/* "Save cancelled (state N)": N is the game's keyboard state after the dialog closed */
static void cancelled(void)
{
	int32_t st = ol_osk_state_value();
	char t[48] = "Save cancelled (state ";
	unsigned o = 0;
	while (t[o]) ++o;
	t[o++] = (char)('0' + st % 10);
	if (st > 9) t[o - 1] = '?';
	t[o++] = ')';
	t[o] = 0;
	set_status(t);
}
static void copy_cut(const char* src, char* dst, unsigned cap)
{
	unsigned i = 0;
	for (; src[i] && i + 1 < cap; ++i) dst[i] = src[i];
	dst[i] = 0;
}
enum { SV_NONE, SV_NAME, SV_AUTHOR_OPEN, SV_AUTHOR, SV_WRITE };
static int sv_phase;
bool savedloc_osk_busy(void)
{
	return sv_phase == SV_NAME || sv_phase == SV_AUTHOR_OPEN || sv_phase == SV_AUTHOR;
}
static unsigned sv_author_wait;        /* frames waited since the name arrived before the author prompt opens */
static float sv_pos[3];
static char sv_name[40], sv_author[32], sv_path[160], sv_xml[512];
static unsigned sv_xml_len;
static char last_author[32];
static char* put_uint(char* o, unsigned v)
{
	char d[12]; int m = 0;
	do { d[m++] = (char)('0' + v % 10); v /= 10; } while (v);
	while (m) *o++ = d[--m];
	return o;
}
/* fixed two decimals with plain maths (values within +-10,000,000) */
static char* put_f2(char* o, float v)
{
	if (v < 0) { *o++ = '-'; v = -v; }
	unsigned cents = (unsigned)(v * 100.0f + 0.5f);
	o = put_uint(o, cents / 100);
	*o++ = '.';
	unsigned r = cents % 100;
	*o++ = (char)('0' + r / 10);
	*o++ = (char)('0' + r % 10);
	return o;
}
static char* put_str(char* o, const char* s, char* end) { while (*s && o + 1 < end) *o++ = *s++; return o; }
/* attribute value with &, <, > and " escaped */
static char* put_attr(char* o, const char* s, char* end)
{
	for (; *s && o + 1 < end; ++s) {
		const char* rep = *s == '&' ? "&amp;" : *s == '<' ? "&lt;" : *s == '>' ? "&gt;" : *s == '"' ? "&quot;" : 0;
		if (rep) o = put_str(o, rep, end); else *o++ = *s;
	}
	return o;
}
/* file name from the location name: ASCII letters, digits, space, '-' and '_', at most 31 characters */
static void slug(const char* name, char* out, unsigned cap)
{
	unsigned n = 0;
	for (const char* s = name; *s && n + 1 < cap; ++s) {
		char c = *s;
		bool keep = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_';
		if (keep) out[n++] = c;
	}
	out[n] = 0;
	if (!n) { put_str(out, "location", out + cap); }
}
static void write_done(const OlFsResult* r, void* user)
{
	(void)user;
	if (!r->ok) { set_status("Save failed (write)"); sv_phase = SV_NONE; return; }
	char t[SAVEDLOC_NAME] = "Saved: ";
	unsigned o = 7;
	for (const char* s = sv_name; *s && o + 1 < sizeof t; ++s) t[o++] = *s;
	t[o] = 0;
	set_status(t);
	copy_cut(t, saved_msg, sizeof saved_msg);
	sv_phase = SV_NONE;
	savedloc_reload();
}
static bool build_xml(void)
{
	char* o = sv_xml;
	char* end = sv_xml + sizeof sv_xml - 1;
	o = put_str(o, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Teleports version=\"2\">\n  <Location name=\"", end);
	o = put_attr(o, sv_name, end);
	o = put_str(o, "\" author=\"", end);
	o = put_attr(o, sv_author, end);
	o = put_str(o, "\" x=\"", end); o = put_f2(o, sv_pos[0]);
	o = put_str(o, "\" y=\"", end); o = put_f2(o, sv_pos[1]);
	o = put_str(o, "\" z=\"", end); o = put_f2(o, sv_pos[2]);
	o = put_str(o, "\" heading=\"0.0\" />\n</Teleports>\n", end);
	if (o >= end) return false;
	*o = 0;
	sv_xml_len = (unsigned)(o - sv_xml);
	return true;
}
static void start_write(void)
{
	if (!build_xml()) { set_status("Name too long"); sv_phase = SV_NONE; return; }
	unsigned o = 0;
	for (const char* dir = SAVEDLOC_PATH; dir[o] && o + 1 < sizeof sv_path; ++o) sv_path[o] = dir[o];
	sv_path[o++] = '/';
	slug(sv_name, sv_path + o, 32);
	while (sv_path[o]) ++o;
	sv_path[o++] = '.'; sv_path[o++] = 'x'; sv_path[o++] = 'm'; sv_path[o++] = 'l'; sv_path[o] = 0;
	sv_phase = SV_WRITE;
	if (!ol_fs_write(sv_path, (const unsigned char*)sv_xml, sv_xml_len, 0, true, write_done, 0)) { set_status("Save refused"); sv_phase = SV_NONE; }
}
int savedloc_save_begin(float x, float y, float z)
{
	if (sv_phase != SV_NONE || !tp_floor_target(x, y, z)) return 0;
	sv_pos[0] = x; sv_pos[1] = y; sv_pos[2] = z;
	sv_name[0] = 0;
	if (!ol_osk_open("Location name", 0)) {
		set_status("Keyboard refused");
		return 0;
	}
	sv_phase = SV_NAME;
	set_status("Type the name (keyboard)");
	return 1;
}
void savedloc_tick(void)
{
	char text[160];
	int r;
	switch (sv_phase) {
	case SV_NONE:
	case SV_WRITE:
		return;
	case SV_NAME:
		r = ol_osk_poll(text, sizeof text);
		if (r == 0) return;
		if (r != 1) { sv_phase = SV_NONE; cancelled(); return; }
		copy_cut(text, sv_name, sizeof sv_name);
		sv_phase = SV_AUTHOR_OPEN;
		sv_author_wait = 0;
		set_status("Type the author (keyboard)");
		return;
	case SV_AUTHOR_OPEN:
		/* the game closes its dialog in the frame that reports state 1: a prompt opened in that same frame took
		 * the game down on the console, so the author prompt waits a few frames */
		if (++sv_author_wait < 4) return;
		sv_phase = SV_AUTHOR;
		if (!ol_osk_open("Author (your name)", last_author)) { sv_author[0] = 0; start_write(); }
		return;
	case SV_AUTHOR:
		r = ol_osk_poll(text, sizeof text);
		if (r == 0) return;
		if (r == 1) { copy_cut(text, sv_author, sizeof sv_author); copy_cut(sv_author, last_author, sizeof last_author); }
		else sv_author[0] = 0;                        /* cancelled: saved without an author */
		start_write();
		return;
	}
}
