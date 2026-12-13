/* Settings page (settings.h). Top: the JSON builder and parser, pure functions of menu rows and bytes. Bottom: the
 * menu glue, which runs on the menu tick and talks to the loader through the asynchronous file client. Freestanding:
 * no libc, __builtin_* only. */
#include "settings.h"
#include "tables.h"
#include "globals.h"
#include "fs_client.h"
#include "menu_lifecycle.h"
#include "pad.h"
#include "settings_hotkeys_menu.h"
#include "teleport_rest_menu.h"

/* ---- pure functions -------------------------------------------------------------------------------------------------- */

static bool text_eq(const char* a, const char* b)
{
	unsigned i = 0;
	while (a[i] && a[i] == b[i]) ++i;
	return a[i] == b[i];
}

unsigned settings_collect(const MenuPage* pages, unsigned page_count, const MenuItem** out, unsigned max)
{
	unsigned n = 0;
	for (unsigned p = 0; p < page_count; ++p) {
		const MenuItem* items = pages[p].items;
		if (!items) continue; /* a generated page (blips, places, ...): its rows are built at run time and hold no setting */
		for (uint64_t i = 0; i < pages[p].count; ++i) {
			const MenuItem* row = &items[i];
			if ((row->type != 2 && row->type != 3 && row->type != 4) || !row->value || !row->label) continue;
			if (n < max) out[n] = row;
			++n;
		}
	}
	return n;
}

int32_t settings_clamp(const MenuItem* row, int32_t value)
{
	if (row->min == 0 && row->max == 0) return value;
	return value < row->min ? row->min : (value > row->max ? row->max : value);
}

typedef struct {
	char* out;
	unsigned cap, n;
	bool full;
} Buf;

static void put(Buf* b, char c)
{
	if (b->n + 1 < b->cap) b->out[b->n++] = c; /* the last byte stays for the terminator */
	else b->full = true;
}

static void put_text(Buf* b, const char* s)
{
	while (*s) put(b, *s++);
}

static void put_int(Buf* b, int32_t v)
{
	char digits[10];
	unsigned n = 0;
	uint32_t mag = v < 0 ? (put(b, '-'), 0u - (uint32_t)v) : (uint32_t)v;
	do {
		digits[n++] = (char)('0' + mag % 10);
		mag /= 10;
	} while (mag);
	while (n) put(b, digits[--n]);
}

/* A JSON string with the characters that cannot stand alone escaped; labels are ASCII, the \u form covers the rest. */
static void put_json_string(Buf* b, const char* s)
{
	put(b, '"');
	for (; *s; ++s) {
		unsigned char c = (unsigned char)*s;
		if (c == '"' || c == '\\') {
			put(b, '\\');
			put(b, (char)c);
		} else if (c < 0x20) {
			static const char hex[] = "0123456789abcdef";
			put_text(b, "\\u00");
			put(b, hex[c >> 4]);
			put(b, hex[c & 15]);
		} else
			put(b, (char)c);
	}
	put(b, '"');
}

unsigned settings_build_json(const MenuItem* const* rows, unsigned n, char* out, unsigned cap)
{
	Buf b = {out, cap, 0, false};
	put(&b, '{');
	for (unsigned i = 0; i < n; ++i) {
		if (i) put(&b, ',');
		put_json_string(&b, rows[i]->label);
		put(&b, ':');
		put_int(&b, *rows[i]->value);
	}
	put(&b, '}');
	if (b.full) return 0;
	out[b.n] = 0;
	return b.n;
}

typedef struct {
	const char* s;
	unsigned len, p;
	char key[128];
	unsigned key_n;
	bool key_over; /* the key did not fit: it cannot be the label of a row */
} Parse;

static void skip_space(Parse* t)
{
	while (t->p < t->len) {
		char c = t->s[t->p];
		if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
		++t->p;
	}
}

static void key_char(Parse* t, char c)
{
	if (t->key_n + 1 < sizeof t->key) t->key[t->key_n++] = c;
	else t->key_over = true;
}

static int hex_value(char c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* Reads the string that starts on the quote at t->p into t->key (escapes decoded, a code point as UTF-8). */
static int read_key(Parse* t)
{
	if (t->p >= t->len || t->s[t->p] != '"') return -1;
	++t->p;
	t->key_n = 0;
	t->key_over = false;
	for (;;) {
		if (t->p >= t->len) return -1;
		unsigned char c = (unsigned char)t->s[t->p++];
		if (c == '"') break;
		if (c == '\\') {
			if (t->p >= t->len) return -1;
			char e = t->s[t->p++];
			if (e == 'u') {
				uint32_t cp = 0;
				for (int i = 0; i < 4; ++i) {
					if (t->p >= t->len) return -1;
					int h = hex_value(t->s[t->p++]);
					if (h < 0) return -1;
					cp = cp * 16 + (uint32_t)h;
				}
				if (cp < 0x80)
					key_char(t, (char)cp);
				else if (cp < 0x800) {
					key_char(t, (char)(0xc0 | cp >> 6));
					key_char(t, (char)(0x80 | (cp & 0x3f)));
				} else {
					key_char(t, (char)(0xe0 | cp >> 12));
					key_char(t, (char)(0x80 | ((cp >> 6) & 0x3f)));
					key_char(t, (char)(0x80 | (cp & 0x3f)));
				}
				continue;
			}
			switch (e) {
			case '"': case '\\': case '/': c = (unsigned char)e; break;
			case 'b': c = '\b'; break;
			case 'f': c = '\f'; break;
			case 'n': c = '\n'; break;
			case 'r': c = '\r'; break;
			case 't': c = '\t'; break;
			default: return -1;
			}
		} else if (c < 0x20)
			return -1;
		key_char(t, (char)c);
	}
	t->key[t->key_n] = 0;
	return 0;
}

/* Reads [-]digits into *out; -1 when the text is not an integer or does not fit in int32_t. */
static int read_int(Parse* t, int32_t* out)
{
	bool negative = false;
	if (t->p < t->len && t->s[t->p] == '-') {
		negative = true;
		++t->p;
	}
	if (t->p >= t->len || t->s[t->p] < '0' || t->s[t->p] > '9') return -1;
	uint32_t magnitude = 0;
	while (t->p < t->len && t->s[t->p] >= '0' && t->s[t->p] <= '9') {
		uint32_t digit = (uint32_t)(t->s[t->p++] - '0');
		if (magnitude > (UINT32_MAX - digit) / 10) return -1;
		magnitude = magnitude * 10 + digit;
	}
	if (magnitude > (negative ? UINT32_C(0x80000000) : UINT32_C(0x7fffffff))) return -1;
	*out = negative ? (int32_t)(0u - magnitude) : (int32_t)magnitude;
	return 0;
}

/* Walks the whole object; stores the values only when apply is set (the caller validates first, so a malformed file
 * never changes half of the settings). Returns how many keys named a row, -1 when the text is not the expected form. */
static int parse(const MenuItem* const* rows, unsigned n, const char* s, unsigned len, bool apply)
{
	Parse t = {s, len, 0, {0}, 0, false};
	int found = 0;
	if (!s) return -1;
	skip_space(&t);
	if (t.p >= t.len || t.s[t.p] != '{') return -1;
	++t.p;
	skip_space(&t);
	if (t.p < t.len && t.s[t.p] == '}') {
		++t.p;
		skip_space(&t);
		return t.p == t.len ? 0 : -1;
	}
	for (;;) {
		skip_space(&t);
		if (read_key(&t)) return -1;
		skip_space(&t);
		if (t.p >= t.len || t.s[t.p] != ':') return -1;
		++t.p;
		skip_space(&t);
		int32_t value;
		if (read_int(&t, &value)) return -1;
		if (!t.key_over) {
			for (unsigned i = 0; i < n; ++i) {
				if (text_eq(rows[i]->label, t.key)) {
					++found;
					if (apply) *rows[i]->value = settings_clamp(rows[i], value);
					break;
				}
			}
		}
		skip_space(&t);
		if (t.p >= t.len) return -1;
		if (t.s[t.p] == '}') break;
		if (t.s[t.p] != ',') return -1;
		++t.p;
	}
	++t.p;
	skip_space(&t);
	return t.p == t.len ? found : -1;
}

int settings_apply_json(const MenuItem* const* rows, unsigned n, const char* json, unsigned len)
{
	int found = parse(rows, n, json, len, false);
	if (found < 0) return -1;
	return parse(rows, n, json, len, true);
}

/* ---- menu side ------------------------------------------------------------------------------------------------------- */

enum { ROWS_MAX = 192, FILE_MAX = 4096, PENDING_NONE = 0, PENDING_SAVE = 1, PENDING_LOAD = 2 };

static const MenuItem* rows[ROWS_MAX];
static unsigned rows_n;     /* collected once: the tables are const, so the set never changes */
static unsigned saved_count; /* settings in the serialized object of the outstanding or last save */
static char text[FILE_MAX];  /* the serialized object; the client copies it into its frame, it stays here regardless */
static unsigned pending;     /* what the outstanding file request is */
static bool started;         /* the load-on-start read was started for this game session */
static bool start_load;      /* the outstanding read is that read */

/* The rows of the runtime set, in file order: the page tables with the Settings > Layout descriptors in place
 * of the five old kSettings rows and the new Layout/Hotkeys settings appended, then p159 (the Teleport slider and
 * choices), which is not registered in kPages. Its keys stay in the file unchanged. */
unsigned settings_collect_menu(const MenuItem** out, unsigned max)
{
	unsigned n = settings_hotkeys_collect(kPages, (unsigned)(sizeof kPages / sizeof *kPages), out, max);
	/* Preserve the keys of the moved slider and choices without registering p159 in kPages. */
	const MenuPage vehicles = {kTeleportRestPages[0].items, (uint64_t)kTeleportRestPages[0].count};
	return n + settings_collect(&vehicles, 1, n < max ? out + n : out, n < max ? max - n : 0);
}

/* Collects once (the tables are const). False when the set does not fit: the caller refuses instead of
 * silently writing a cut-off file. */
static bool collect(void)
{
	if (!rows_n) rows_n = settings_collect_menu(rows, ROWS_MAX);
	return rows_n <= ROWS_MAX;
}

/* The status row shows g_settings_status; a changed g_rev redraws the menu. */
static void show(const char* message)
{
	Buf b = {g_settings_status, sizeof g_settings_status, 0, false};
	put_text(&b, message);
	g_settings_status[b.n] = 0;
	++g_rev;
}

static void show_count(const char* head, int count, const char* tail)
{
	Buf b = {g_settings_status, sizeof g_settings_status, 0, false};
	put_text(&b, head);
	put_int(&b, count);
	put_text(&b, tail);
	g_settings_status[b.n] = 0;
	++g_rev;
}

static void show_error(const char* head, const char* error)
{
	Buf b = {g_settings_status, sizeof g_settings_status, 0, false};
	put_text(&b, head);
	put_text(&b, error && *error ? error : "unknown");
	g_settings_status[b.n] = 0;
	++g_rev;
}

static void saved(const OlFsResult* result, void* user)
{
	(void)user;
	pending = PENDING_NONE;
	if (result->ok)
		show_count("Saved (", (int)saved_count, " settings)");
	else
		show_error("Save failed: ", result->error);
}

static void loaded(const OlFsResult* result, void* user)
{
	(void)user;
	int applied;
	pending = PENDING_NONE;
	if (!result->ok) {
		/* "open": there is no file, nothing changes; any other failure is worth showing. */
		if (result->error && text_eq(result->error, "open"))
			show("Nothing saved yet");
		else
			show_error("Load failed: ", result->error);
		return;
	}
	if (result->total > result->len) { /* more bytes than the read asked for: do not apply half an object */
		show("Load failed: too large");
		return;
	}
	/* The bytes are only valid until this callback returns: apply them now. */
	if (start_load) {
		/* The toggle that gates this load is itself in the file (a new session starts with it off), so the file
		 * decides: off means nothing changes. A file without the key predates the toggle and is applied. */
		start_load = false;
		int32_t on = 1;
		const MenuItem* toggle[1] = {0};
		for (unsigned i = 0; i < rows_n && !toggle[0]; ++i)
			if (rows[i]->value == &g_settingsLoadOnStart) toggle[0] = rows[i];
		if (toggle[0]) {
			MenuItem probe = *toggle[0];
			probe.value = &on;
			toggle[0] = &probe;
			int present = parse(toggle, 1, (const char*)result->data, result->len, true);
			if (present < 0) {
				show("Load failed: malformed");
				return;
			}
			if (present && !on) {
				show("Skipped: Load on start is off");
				return;
			}
		}
	}
	applied = settings_apply_json(rows, rows_n, (const char*)result->data, result->len);
	if (applied < 0) {
		show("Load failed: malformed");
		return;
	}
	if (g_open) go(g_page, g_sel); /* a changed row cap or header/row height moves the window: re-place it */
	++g_valRev; /* the values on screen follow */
	show_count("Loaded (", applied, " settings)");
}

/* A refused request: the client sends nothing when its frame is taken ("busy") or too large. */
static int refused(const char* failure)
{
	if (ol_fs_busy())
		show("Busy");
	else
		show(failure);
	return 0;
}

int settings_save(void)
{
	unsigned len;
	if (pending) {
		show("Busy");
		return 0;
	}
	if (!collect()) {
		show("Too many settings");
		return 0;
	}
	len = settings_build_json(rows, rows_n, text, sizeof text);
	if (!len) {
		show("Save failed: too large");
		return 0;
	}
	saved_count = rows_n;
	pending = PENDING_SAVE;
	if (ol_fs_write(OL_SETTINGS_PATH, (const unsigned char*)text, len, 0, true, saved, 0)) return 1;
	pending = PENDING_NONE;
	return refused("Save failed: frame");
}

int settings_load(void)
{
	if (pending) {
		show("Busy");
		return 0;
	}
	if (!collect()) {
		show("Too many settings");
		return 0;
	}
	pending = PENDING_LOAD;
	if (ol_fs_read(OL_SETTINGS_PATH, 0, sizeof text, loaded, 0)) return 1;
	pending = PENDING_NONE;
	return refused("Load failed: frame");
}

void settings_tick(void)
{
	if (started || !ol_menu_ready()) return; /* the menu reports ready at the end of a tick: the next one reads */
	started = true;
	if (!collect()) return;
	start_load = true;
	pending = PENDING_LOAD;
	if (ol_fs_read(OL_SETTINGS_PATH, 0, sizeof text, loaded, 0)) return;
	start_load = false;
	pending = PENDING_NONE;
	refused("Load failed: frame");
}
