#include "spooner_files.h"

static const SpoonerFilesRow k_maps[3] = {
	{0, 0x43, 0x41, "Save all spawned as a map"},   /* ELF 0xd1670 row 0, string rodata 0xe784f */
	{4, 0, 0, "Cross on a map"},
	{0, 0x43, 0x40, "Reload folder"},
};
static const SpoonerFilesRow k_vehicles[3] = {
	{0, 0x43, 0x51, "Save my car + attachments"},   /* ELF 0xd1730 row 0 */
	{4, 0, 0, "Cross on a build"},
	{0, 0x43, 0x50, "Reload folder"},
};

int spooner_files_static_rows(int page, const SpoonerFilesRow** rows)
{
	if (page == SPOONER_FILES_PAGE_MAPS) { if (rows) *rows = k_maps; return 3; }
	if (page == SPOONER_FILES_PAGE_VEHICLES) { if (rows) *rows = k_vehicles; return 3; }
	return 0;
}

int spooner_files_decode(int page, int32_t arg, SpoonerFilesAction* out)
{
	if (!out) return 0;
	out->op = SPOONER_FILES_OP_NONE; out->group = 0; out->file = -1;
	if (page != SPOONER_FILES_PAGE_MAPS && page != SPOONER_FILES_PAGE_VEHICLES) return 0;
	int want = page == SPOONER_FILES_PAGE_MAPS ? SPOONER_FILES_GROUP_MAPS : SPOONER_FILES_GROUP_VEHICLES;
	if (arg < 0) return 0;
	if (arg >= SPOONER_FILES_OPEN_BASE) {
		out->op = SPOONER_FILES_OP_OPEN; out->group = want; out->file = arg - SPOONER_FILES_OPEN_BASE;
		return out->file < SPOONER_FILES_INDEX_MAX;
	}
	out->group = (arg >> 4) & 7;
	if (out->group != want) return 0;
	if ((arg & 0xf) == 1) out->op = SPOONER_FILES_OP_SAVE;
	else if ((arg & 0xf) == 0) out->op = SPOONER_FILES_OP_RELOAD;
	else return 0;
	return 1;
}

int spooner_files_name_ok(const char* name)
{
	if (!name) return 0;
	unsigned n = 0;
	while (name[n] && n < 96 && name[n] != '.') {
		char c = name[n++];
		if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ' ')) return 0;
	}
	return n && n <= 92 && name[0] != ' ' && name[n - 1] != ' ' &&
	       name[n] == '.' && name[n + 1] == 'x' && name[n + 2] == 'm' && name[n + 3] == 'l' && !name[n + 4];
}

int spooner_files_path(int page, const char* name, char* out, size_t cap)
{
	const char* dir = page == SPOONER_FILES_PAGE_MAPS ? SPOONER_FILES_FOLDER_MAPS :
	                  page == SPOONER_FILES_PAGE_VEHICLES ? SPOONER_FILES_FOLDER_VEHICLES : 0;
	if (!dir || !name || !out) return SPOONER_FILES_BAD_ARG;
	size_t n = 0;
	for (; dir[n]; n++) { if (n + 1 >= cap) return SPOONER_FILES_NO_SPACE; out[n] = dir[n]; }
	size_t k = 0, stem = 0;
	for (; name[k]; k++) { if (n + k + 5 >= cap) return SPOONER_FILES_NO_SPACE; out[n + k] = name[k]; }
	out[n + k] = 0;
	(void)stem;
	int has_ext = k > 4 && name[k - 4] == '.' && name[k - 3] == 'x' && name[k - 2] == 'm' && name[k - 1] == 'l';
	if (!has_ext) { out[n + k++] = '.'; out[n + k++] = 'x'; out[n + k++] = 'm'; out[n + k++] = 'l'; out[n + k] = 0; }
	if (!spooner_files_name_ok(out + n)) return SPOONER_FILES_BAD_ARG;
	return (int)(n + k);
}

static int has_name(const char* names, unsigned len, const char* cand)
{
	for (unsigned i = 0; i < len;) {
		unsigned j = 0;
		while (cand[j] && i + j < len && names[i + j] == cand[j]) j++;
		if (!cand[j] && (i + j >= len || !names[i + j])) return 1;
		while (i < len && names[i]) i++;
		i++;
	}
	return 0;
}

int spooner_files_next_name(const char* prefix, const char* names, unsigned names_len, char* out, size_t cap)
{
	if (!prefix || !out) return SPOONER_FILES_BAD_ARG;
	size_t p = 0;
	while (prefix[p]) p++;
	if (p + 8 >= cap) return SPOONER_FILES_NO_SPACE;
	for (unsigned num = 1; num < 1000; num++) {
		size_t k = 0;
		for (; k < p; k++) out[k] = prefix[k];
		char d[4]; int nd = 0; unsigned v = num;
		while (v) { d[nd++] = (char)('0' + v % 10); v /= 10; }
		while (nd) out[k++] = d[--nd];
		out[k++] = '.'; out[k++] = 'x'; out[k++] = 'm'; out[k++] = 'l'; out[k] = 0;
		if (!has_name(names, names_len, out)) return (int)k;
	}
	return SPOONER_FILES_NO_SPACE;
}

int spooner_files_index_build(SpoonerFilesIndex* idx, const char* names, unsigned len)
{
	if (!idx) return 0;
	idx->count = idx->dropped = 0;
	for (unsigned i = 0; i < len;) {
		unsigned n = 0;
		while (i + n < len && names[i + n]) n++;
		if (n && spooner_files_name_ok(names[i] ? &names[i] : "")) {
			if (idx->count >= SPOONER_FILES_INDEX_MAX) idx->dropped++;
			else {
				if (n >= sizeof idx->name[0]) n = sizeof idx->name[0] - 1;
				for (unsigned k = 0; k < n; k++) idx->name[idx->count][k] = names[i + k];
				idx->name[idx->count++][n] = 0;
			}
		}
		i += n + 1;
	}
	return (int)idx->count;
}

/* ---- writer ---- */
typedef struct W { char* o; size_t cap, n; int err; } W;
static void put(W* w, const char* s) { while (*s) { if (w->n + 1 >= w->cap) { w->err = 1; return; } w->o[w->n++] = *s++; } }
static void putc_(W* w, char c) { char s[2] = {c, 0}; put(w, s); }
static void put_u(W* w, uint64_t v, int hex, int width)
{
	char b[20]; int n = 0;
	do { unsigned d = (unsigned)(hex ? v & 15 : v % 10); b[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v = hex ? v >> 4 : v / 10; } while (v);
	while (n < width) b[n++] = '0';
	while (n) putc_(w, b[--n]);
}
/* d.dddddddd e+-x, 9 significant digits. Non finite -> 0. */
static void put_f(W* w, float f)
{
	double v = f;
	if (!(v == v) || v > 3.4e38 || v < -3.4e38) v = 0;
	if (v < 0) { putc_(w, '-'); v = -v; }
	if (v == 0) { put(w, "0"); return; }
	int e = 0;
	while (v >= 10.0) { v /= 10.0; e++; }
	while (v < 1.0) { v *= 10.0; e--; }
	uint64_t m = (uint64_t)(v * 1e8 + 0.5);
	if (m >= 1000000000ull) { m /= 10; e++; }
	char d[10]; for (int i = 8; i >= 0; i--) { d[i] = (char)('0' + m % 10); m /= 10; } d[9] = 0;
	putc_(w, d[0]); putc_(w, '.'); put(w, d + 1);
	if (e) { putc_(w, 'e'); if (e < 0) { putc_(w, '-'); e = -e; } put_u(w, (uint64_t)e, 0, 0); }
}
static void tag_f(W* w, const char* ind, const char* t, float v)
{
	put(w, ind); putc_(w, '<'); put(w, t); putc_(w, '>'); put_f(w, v); put(w, "</"); put(w, t); put(w, ">\n");
}

int spooner_files_write_xml(const float ref[3], const MapPlacement* p, unsigned n, char* out, size_t cap)
{
	if (!ref || (n && !p) || !out || !cap || n > MAP_MAX_PLACEMENTS) return SPOONER_FILES_BAD_ARG;
	W w = {out, cap, 0, 0};
	put(&w, "<?xml version=\"1.0\"?>\n<SpoonerPlacements>\n  <ReferenceCoords>\n");
	tag_f(&w, "    ", "X", ref[0]); tag_f(&w, "    ", "Y", ref[1]); tag_f(&w, "    ", "Z", ref[2]);
	put(&w, "  </ReferenceCoords>\n");
	for (unsigned i = 0; i < n; i++) {
		put(&w, "  <Placement>\n    <ModelHash>0x"); put_u(&w, p[i].model, 1, 1); put(&w, "</ModelHash>\n    <HashName>");
		unsigned kept = 0;
		for (const char* s = p[i].hash_name; *s && s < p[i].hash_name + MAP_XML_TEXT - 1; s++) {
			char c = *s; /* markup characters would break the parser: drop them */
			if (c == '<' || c == '>' || c == '&' || c == '"' || c == '\'' || (unsigned char)c < 32) continue;
			putc_(&w, c); kept++;
		}
		if (!kept) put(&w, "unknown"); /* map_xml.c rejects an empty HashName */
		put(&w, "</HashName>\n    <InitialHandle>"); put_u(&w, p[i].initial_handle, 0, 1);
		put(&w, "</InitialHandle>\n    <FrozenPos>"); put(&w, p[i].frozen ? "true" : "false");
		put(&w, "</FrozenPos>\n    <IsCollisionProof>"); put(&w, p[i].collision_proof ? "true" : "false");
		put(&w, "</IsCollisionProof>\n    <PositionRotation>\n");
		tag_f(&w, "      ", "X", p[i].pos[0]); tag_f(&w, "      ", "Y", p[i].pos[1]); tag_f(&w, "      ", "Z", p[i].pos[2]);
		tag_f(&w, "      ", "Pitch", p[i].rot[0]); tag_f(&w, "      ", "Roll", p[i].rot[1]); tag_f(&w, "      ", "Yaw", p[i].rot[2]);
		put(&w, "    </PositionRotation>\n  </Placement>\n");
	}
	put(&w, "</SpoonerPlacements>\n");
	if (w.err || w.n >= cap) return SPOONER_FILES_NO_SPACE;
	out[w.n] = 0;
	return (int)w.n;
}

int spooner_files_collect(MapPlacement* out, unsigned cap, unsigned* n)
{
	(void)out; (void)cap;
	if (n) *n = 0;
	return SPOONER_FILES_BLOCKED_COLLECT;
}

const char* spooner_files_blocker_name(int page)
{
	if (page == SPOONER_FILES_PAGE_MAPS) return "live placement read: no entity->model native in native_handlers.tsv";
	if (page == SPOONER_FILES_PAGE_VEHICLES) return "vehicle + attachment XML schema is loader side (menu posts 'cxml: op kind'); no schema in the menu ELF";
	return 0;
}
