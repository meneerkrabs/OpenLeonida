#include "community_favorites.h"

#include <stdbool.h>

typedef struct { const char* p; size_t n; } Span;
typedef struct { const char* p; const char* end; } Scan;

static bool space(char c) { return c == ' ' || c == '	' || c == '\n' || c == '\r'; }
static bool digit(char c) { return c >= '0' && c <= '9'; }

static bool starts(Scan s, const char* literal)
{
	while (*literal) if (s.p == s.end || *s.p++ != *literal++) return false;
	return true;
}

static bool take(Scan* s, const char* literal)
{
	if (!starts(*s, literal)) return false;
	while (*literal++) ++s->p;
	return true;
}

static bool equal(Span a, const char* literal)
{
	for (size_t i = 0; i < a.n; ++i)
		if (!literal[i] || a.p[i] != literal[i]) return false;
	return literal[a.n] == 0;
}

static bool same(Span a, Span b)
{
	if (a.n != b.n) return false;
	for (size_t i = 0; i < a.n; ++i) if (a.p[i] != b.p[i]) return false;
	return true;
}

static bool skip_space(Scan* s)
{
	const char* start = s->p;
	while (s->p < s->end && space(*s->p)) ++s->p;
	return s->p != start;
}

static uint32_t utf8_next(Scan* s);

/* XML 1.0 NameStartChar / NameChar, including extension names in UTF-8. */
static bool first_name_char(uint32_t c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == ':' ||
	       (c >= 0xc0 && c <= 0xd6) || (c >= 0xd8 && c <= 0xf6) || (c >= 0xf8 && c <= 0x2ff) ||
	       (c >= 0x370 && c <= 0x37d) || (c >= 0x37f && c <= 0x1fff) || (c >= 0x200c && c <= 0x200d) ||
	       (c >= 0x2070 && c <= 0x218f) || (c >= 0x2c00 && c <= 0x2fef) || (c >= 0x3001 && c <= 0xd7ff) ||
	       (c >= 0xf900 && c <= 0xfdcf) || (c >= 0xfdf0 && c <= 0xfffd) || (c >= 0x10000 && c <= 0xeffff);
}

static Span xml_name(Scan* s)
{
	const char* start = s->p;
	Scan next = *s;
	if (next.p < next.end && first_name_char(utf8_next(&next))) {
		s->p = next.p;
		while (next.p < next.end) {
			uint32_t c = utf8_next(&next);
			if (!(first_name_char(c) || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
			      c == 0xb7 || (c >= 0x300 && c <= 0x36f) || (c >= 0x203f && c <= 0x2040))) break;
			s->p = next.p;
		}
	}
	Span name = {start, (size_t)(s->p - start)};
	return name;
}

static bool attribute(Scan* s, Span* key, Span* value)
{
	*key = xml_name(s);
	if (!key->n) return false;
	skip_space(s);
	if (!take(s, "=")) return false;
	skip_space(s);
	if (s->p == s->end || (*s->p != '\'' && *s->p != '"')) return false;
	char quote = *s->p++;
	value->p = s->p;
	while (s->p < s->end && *s->p != quote) {
		if (*s->p == '<' || !*s->p) return false;
		++s->p;
	}
	if (s->p == s->end) return false;
	value->n = (size_t)(s->p++ - value->p);
	return true;
}

static unsigned digit_value(char c)
{
	if (digit(c)) return (unsigned)(c - '0');
	if (c >= 'A' && c <= 'F') return (unsigned)(c - 'A') + 10u;
	if (c >= 'a' && c <= 'f') return (unsigned)(c - 'a') + 10u;
	return 16u;
}

static bool positive_integer(Span text, uint64_t* result)
{
	size_t i = 0;
	unsigned base = 10;
	if (text.n >= 2 && text.p[0] == '0' && (text.p[1] == 'x' || text.p[1] == 'X')) {
		i = 2;
		base = 16;
	}
	uint64_t v = 0;
	for (; i < text.n; ++i) {
		unsigned d = digit_value(text.p[i]);
		if (d >= base || v > (UINT64_MAX - d) / base) return false;
		v = v * base + d;
	}
	if (!v) return false;
	*result = v;
	return true;
}

static bool xml_char(uint32_t c)
{
	return c == 9 || c == 10 || c == 13 || (c >= 32 && c <= 0xd7ff) ||
	       (c >= 0xe000 && c <= 0xfffd) || (c >= 0x10000 && c <= 0x10ffff);
}

/* On an invalid UTF-8 byte, consume just that byte. The caller decides whether
 * to reject it or use the menu's '?' replacement for labels. */
static uint32_t utf8_next(Scan* s)
{
	unsigned lead = (unsigned char)*s->p++;
	if (lead < 128) return lead;
	unsigned extra;
	uint32_t c, min;
	if (lead >= 0xc2 && lead <= 0xdf) { extra = 1; c = lead & 31u; min = 0x80; }
	else if (lead >= 0xe0 && lead <= 0xef) { extra = 2; c = lead & 15u; min = 0x800; }
	else if (lead >= 0xf0 && lead <= 0xf4) { extra = 3; c = lead & 7u; min = 0x10000; }
	else return UINT32_MAX;
	if ((size_t)(s->end - s->p) < extra) return UINT32_MAX;
	for (unsigned i = 0; i < extra; ++i) {
		unsigned b = (unsigned char)s->p[i];
		if (b < 0x80 || b > 0xbf) return UINT32_MAX;
		c = (c << 6) | (b & 63u);
	}
	if (c < min || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) return UINT32_MAX;
	s->p += extra;
	return c;
}

static unsigned utf8_encode(uint32_t c, char out[4])
{
	if (c < 0x80) { out[0] = (char)c; return 1; }
	unsigned n = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
	for (unsigned i = n - 1; i; --i) {
		out[i] = (char)(0x80 | (c & 63u));
		c >>= 6;
	}
	out[0] = (char)((n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0) | c);
	return n;
}

static const struct { char c; const char* text; } escapes[] = {
	{'&', "&amp;"}, {'<', "&lt;"}, {'>', "&gt;"}, {'"', "&quot;"}, {'\'', "&apos;"}
};

/* Called at '&'. Only XML's built-ins and numeric character references exist. */
static bool entity(Scan* s, uint32_t* code)
{
	if (take(s, "&#")) {
		unsigned base = take(s, "x") ? 16 : 10;
		const char* start = s->p;
		uint32_t v = 0;
		while (s->p < s->end && *s->p != ';') {
			unsigned d = digit_value(*s->p++);
			if (d >= base || v > (0x10ffffu - d) / base) return false;
			v = v * base + d;
		}
		if (s->p == start || !take(s, ";") || !xml_char(v)) return false;
		*code = v;
		return true;
	}
	for (unsigned i = 0; i < sizeof escapes / sizeof *escapes; ++i) {
		if (take(s, escapes[i].text)) { *code = (unsigned char)escapes[i].c; return true; }
	}
	return false;
}

/* Always validate the full attribute, even if the display label was cut. */
static bool read_value(Span value, char* label)
{
	Scan s = {value.p, value.p + value.n};
	unsigned used = 0;
	bool cut = false;
	while (s.p < s.end) {
		uint32_t c;
		if (*s.p == '&') {
			if (!entity(&s, &c)) return false;
		} else {
			c = utf8_next(&s);
			if (c == UINT32_MAX && label) c = '?';
			if (!xml_char(c)) return false;
			if (c == '\r') take(&s, "\n");
			if (c == '\n' || c == '\r' || c == '	') c = ' ';
		}
		if (label && !cut) {
			char bytes[4];
			unsigned n = utf8_encode(c, bytes);
			if (used + n >= COMMUNITY_FAVORITES_TEXT_CAP) cut = true;
			else for (unsigned i = 0; i < n; ++i) label[used++] = bytes[i];
		}
	}
	if (label) label[used] = '\0';
	return true;
}

enum TagKind { ROOT, MODEL, OTHER };

/* A fingerprint avoids rescanning for typical short tags. Resolve collisions
 * against original keys so extension attributes need no separate count limit. */
static bool unique_attribute(const char* attributes, Span key, uint64_t* seen)
{
	uint32_t mix = 2166136261u;
	for (size_t i = 0; i < key.n; ++i) mix = (mix ^ (unsigned char)key.p[i]) * 16777619u;
	uint64_t bit = UINT64_C(1) << (mix >> 26);
	if (*seen & bit) {
		Scan earlier = {attributes, key.p};
		while (skip_space(&earlier) && earlier.p < earlier.end) {
			Span prior, ignored;
			if (!attribute(&earlier, &prior, &ignored) || same(prior, key)) return false;
		}
	}
	*seen |= bit;
	return true;
}

static bool open_tail(Scan* s, enum TagKind kind, bool* closed, CommunityFavorites* out)
{
	const char* attributes = s->p;
	uint64_t seen = 0;
	uint64_t hash = 0;
	for (;;) {
		bool separated = skip_space(s);
		if (take(s, "/>")) { *closed = true; break; }
		if (take(s, ">")) { *closed = false; break; }
		Span key, value;
		if (!separated || !attribute(s, &key, &value) || !unique_attribute(attributes, key, &seen)) return false;
		char* label = 0;
		if (kind == ROOT && equal(key, "version")) {
			uint64_t version;
			if (!positive_integer(value, &version) || version != 1) return false;
		} else if (kind == ROOT && equal(key, "name")) {
			label = out->name;
		} else if (kind == ROOT && equal(key, "author")) {
			label = out->author;
		} else if (kind == MODEL && equal(key, "hash")) {
			if (!positive_integer(value, &hash)) return false;
		}
		if (!read_value(value, label)) return false;
	}
	if (kind == MODEL) {
		if (!*closed || !hash || out->count == COMMUNITY_FAVORITES_MAX_MODELS) return false;
		out->hashes[out->count++] = hash;
	}
	return true;
}

static bool close_tail(Scan* s, Span open)
{
	if (!same(xml_name(s), open)) return false;
	skip_space(s);
	return take(s, ">");
}

/* No DTD, external entities or encoding conversion. XML declaration is optional. */
static bool declaration(Scan* s)
{
	if (!take(s, "<?xml")) return true;
	Span key, value;
	if (!skip_space(s) || !attribute(s, &key, &value) ||
	    !equal(key, "version") || !equal(value, "1.0")) return false;
	unsigned stage = 0;
	for (;;) {
		bool separated = skip_space(s);
		if (take(s, "?>")) return true;
		if (!separated || !attribute(s, &key, &value)) return false;
		if (!stage && equal(key, "encoding")) {
			if (value.n != 5 || (value.p[0] | 32) != 'u' || (value.p[1] | 32) != 't' ||
			    (value.p[2] | 32) != 'f' || value.p[3] != '-' || value.p[4] != '8') return false;
			stage = 1;
		} else if (stage < 2 && equal(key, "standalone")) {
			if (!equal(value, "yes") && !equal(value, "no")) return false;
			stage = 2;
		} else return false;
	}
}

static bool comment_tail(Scan* s)
{
	while (s->p < s->end && !starts(*s, "--"))
		if (!xml_char(utf8_next(s))) return false;
	return take(s, "-->");
}

static bool misc(Scan* s)
{
	for (;;) {
		skip_space(s);
		if (!take(s, "<!--")) return true;
		if (!comment_tail(s)) return false;
	}
}

static bool read_favorites(Scan* s, CommunityFavorites* out)
{
	bool closed;
	take(s, "\xef\xbb\xbf");
	if (!declaration(s) || !misc(s) || !take(s, "<")) return false;
	Span stack[COMMUNITY_FAVORITES_MAX_DEPTH];
	stack[0] = xml_name(s);
	if (!equal(stack[0], "Favorites") || !open_tail(s, ROOT, &closed, out) || closed) return false;
	unsigned depth = 1;
	while (depth) {
		if (take(s, "<!--")) {
			if (!comment_tail(s)) return false;
		} else if (take(s, "</")) {
			if (!close_tail(s, stack[--depth])) return false;
		} else if (take(s, "<")) {
			Span child = xml_name(s);
			if (!child.n || depth == COMMUNITY_FAVORITES_MAX_DEPTH) return false;
			enum TagKind kind = depth == 1 && equal(child, "Model") ? MODEL : OTHER;
			if (!open_tail(s, kind, &closed, out)) return false;
			if (!closed) stack[depth++] = child;
		} else {
			if (s->p == s->end || starts(*s, "]]>")) return false;
			if (*s->p == '&') {
				uint32_t ignored;
				if (!entity(s, &ignored)) return false;
			} else if (!xml_char(utf8_next(s))) return false;
		}
	}
	return out->count && misc(s) && s->p == s->end;
}

int community_favorites_parse(const char* xml, size_t len, CommunityFavorites* out)
{
	if (!out) return 0;
	out->count = 0;
	out->name[0] = out->author[0] = '\0';
	if (!xml || len > COMMUNITY_FAVORITES_MAX_XML) return 0;
	Scan s = {xml, xml + len};
	if (read_favorites(&s, out)) return 1;
	out->count = 0;
	out->name[0] = out->author[0] = '\0';
	return 0;
}

typedef struct { char* p; size_t room; } Writer;

static bool put_bytes(Writer* w, const char* text, size_t n)
{
	if (n > w->room) return false;
	for (size_t i = 0; i < n; ++i) *w->p++ = text[i];
	w->room -= n;
	return true;
}

static bool put_literal(Writer* w, const char* text)
{
	size_t n = 0;
	while (text[n]) ++n;
	return put_bytes(w, text, n);
}

static bool put_label(Writer* w, const char* opening, const char* label)
{
	if (!label[0]) return true; /* Missing labels stay absent, including name fallback. */
	size_t n = 0;
	while (n < COMMUNITY_FAVORITES_TEXT_CAP && label[n]) ++n;
	if (n == COMMUNITY_FAVORITES_TEXT_CAP || !put_literal(w, opening)) return false;
	Scan s = {label, label + n};
	while (s.p < s.end) {
		const char* start = s.p;
		uint32_t c = utf8_next(&s);
		const char* replacement = 0;
		if (c == UINT32_MAX) replacement = "?";
		else if (!xml_char(c)) return false;
		else if (c == '\n') replacement = "&#10;";
		else if (c == '\r') replacement = "&#13;";
		else if (c == '	') replacement = "&#9;";
		else for (unsigned i = 0; i < sizeof escapes / sizeof *escapes; ++i) {
			if (c == (unsigned char)escapes[i].c) { replacement = escapes[i].text; break; }
		}
		if (replacement ? !put_literal(w, replacement) : !put_bytes(w, start, (size_t)(s.p - start)))
			return false;
	}
	return put_literal(w, "\"");
}

static bool put_model(Writer* w, uint64_t hash)
{
	static const char digits[] = "0123456789ABCDEF";
	char text[16];
	if (!hash) return false;
	for (unsigned i = sizeof text; i;) {
		text[--i] = digits[hash & 15u];
		hash >>= 4;
	}
	return put_literal(w, "  <Model hash=\"0x") && put_bytes(w, text, sizeof text) &&
	       put_literal(w, "\"/>\n");
}

size_t community_favorites_write(const CommunityFavorites* favorites, char* xml, size_t cap)
{
	if (!xml || !cap) return 0;
	xml[0] = '\0';
	if (!favorites || !favorites->count || favorites->count > COMMUNITY_FAVORITES_MAX_MODELS) return 0;
	Writer w = {xml, cap - 1};
	if (!put_literal(&w, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Favorites version=\"1\"") ||
	    !put_label(&w, " name=\"", favorites->name) || !put_label(&w, " author=\"", favorites->author) ||
	    !put_literal(&w, ">\n")) goto fail;
	for (unsigned i = 0; i < favorites->count; ++i)
		if (!put_model(&w, favorites->hashes[i])) goto fail;
	if (!put_literal(&w, "</Favorites>\n")) goto fail;
	*w.p = '\0';
	return cap - 1 - w.room;
fail:
	xml[0] = '\0';
	return 0;
}
