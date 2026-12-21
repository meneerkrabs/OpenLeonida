#ifndef LEONIDA_FS_FRAME_H
#define LEONIDA_FS_FRAME_H
/* File-service frame, shared by the menu (freestanding, inside the game) and the resident loader.
 *   frame = u32 hdr_len (little endian) | header (flat JSON object) | payload (raw bytes)
 * Request header:  {"op":"read","path":"...","offset":N,"max":N}
 *                  {"op":"write","path":"...","offset":N,"len":N,"truncate":true|false}
 * Response header: {"ok":true,"len":N,"total":N}  or  {"ok":false,"error":"..."}
 * No allocation, no libc. */
#include <stddef.h>
#include <stdint.h>

typedef struct { unsigned char* buf; unsigned cap; unsigned n; int overflow; } OlFfBuf;

static inline void ol_ff_raw(OlFfBuf* b, const void* p, unsigned n)
{
	if (b->overflow || b->n + n > b->cap) { b->overflow = 1; return; }
	const unsigned char* s = (const unsigned char*)p;
	for (unsigned i = 0; i < n; ++i) b->buf[b->n + i] = s[i];
	b->n += n;
}
static inline void ol_ff_lit(OlFfBuf* b, const char* s) { unsigned n = 0; while (s[n]) ++n; ol_ff_raw(b, s, n); }
static inline void ol_ff_uint(OlFfBuf* b, unsigned long v)
{
	char d[20]; unsigned n = 0;
	do { d[n++] = (char)('0' + v % 10); v /= 10; } while (v);
	while (n) { --n; ol_ff_raw(b, &d[n], 1); }
}
/* JSON string with the mandatory escapes; anything below 0x20 or above 0x7e marks overflow (paths are ASCII). */
static inline void ol_ff_json_str(OlFfBuf* b, const char* s)
{
	ol_ff_raw(b, "\"", 1);
	for (; *s; ++s) {
		unsigned char c = (unsigned char)*s;
		if (c == '"' || c == '\\') { char e[2] = {'\\', (char)c}; ol_ff_raw(b, e, 2); }
		else if (c < 0x20 || c > 0x7e) { b->overflow = 1; return; }
		else ol_ff_raw(b, &c, 1);
	}
	ol_ff_raw(b, "\"", 1);
}
/* Leaves room for the length field; call ol_ff_end when the header and payload are complete. */
static inline void ol_ff_begin(OlFfBuf* b) { b->n = 4; b->overflow = 0; }
static inline int ol_ff_end(OlFfBuf* b, const void* payload, unsigned len)
{
	if (b->overflow) return 0;
	const unsigned hdr = b->n - 4;
	ol_ff_raw(b, payload, len);
	if (b->overflow || hdr > 0xffffu) return 0;
	b->buf[0] = (unsigned char)hdr; b->buf[1] = (unsigned char)(hdr >> 8);
	b->buf[2] = (unsigned char)(hdr >> 16); b->buf[3] = (unsigned char)(hdr >> 24);
	return 1;
}
static inline unsigned ol_ff_hdr_len(const unsigned char* frame)
{
	return (unsigned)frame[0] | ((unsigned)frame[1] << 8) | ((unsigned)frame[2] << 16) | ((unsigned)frame[3] << 24);
}

/* Flat JSON lookup. Every getter bounds itself to the header's length: a NUL-terminated header for the
 * convenience getters, or an explicit length for a header inside a frame. */
static inline unsigned ol_ff_len(const char* h) { unsigned n = 0; while (h[n]) ++n; return n; }
static inline const char* ol_ff_find(const char* h, unsigned hl, const char* key, unsigned* vlen)
{
	unsigned kl = 0; while (key[kl]) ++kl;
	for (unsigned i = 0; i + kl + 2 < hl; ++i) {
		if (h[i] != '"' || h[i + kl + 1] != '"') continue;
		unsigned j = 0;
		while (j < kl && h[i + 1 + j] == key[j]) ++j;
		if (j != kl) continue;
		unsigned p = i + kl + 2;
		while (p < hl && (h[p] == ' ' || h[p] == ':')) ++p;
		if (p >= hl || p == i + kl + 2) continue; /* no colon */
		if (h[p] == '"') {
			unsigned e = p + 1;
			while (e < hl && h[e] != '"') { if (h[e] == '\\') ++e; ++e; }
			if (e >= hl) return 0;
			*vlen = e - p - 1; return h + p + 1;
		}
		unsigned e = p;
		while (e < hl && h[e] != ',' && h[e] != '}') ++e;
		while (e > p && h[e - 1] == ' ') --e;
		*vlen = e - p; return h + p;
	}
	return 0;
}
static inline int ol_ff_get_int(const char* h, const char* key, long* out)
{
	unsigned n; const char* v = ol_ff_find(h, ol_ff_len(h), key, &n);
	if (!v || !n) return 0;
	/* Lengths and offsets cross the menu boundary as unsigned 32-bit fields.
	 * Reject before multiplying: a wrapped total must not validate a file prefix. */
	uint32_t r = 0;
	for (unsigned i = 0; i < n; ++i) {
		unsigned digit = (unsigned)(v[i] - '0');
		if (digit > 9 || r > (UINT32_MAX - digit) / 10u) return 0;
		r = r * 10u + digit;
	}
	*out = r; return 1;
}
static inline int ol_ff_get_bool(const char* h, const char* key, int* out)
{
	unsigned n; const char* v = ol_ff_find(h, ol_ff_len(h), key, &n);
	if (!v || (n != 4 && n != 5)) return 0;
	if (n == 4 && __builtin_memcmp(v, "true", 4) == 0) { *out = 1; return 1; }
	if (n == 5 && __builtin_memcmp(v, "false", 5) == 0) { *out = 0; return 1; }
	return 0;
}
static inline int ol_ff_get_str(const char* h, const char* key, const char** out, unsigned* len)
{
	const char* v = ol_ff_find(h, ol_ff_len(h), key, len);
	if (!v) return 0;
	*out = v; return 1;
}
/* Copy a (possibly escaped) JSON string body into out; out must hold at least cap bytes incl. NUL. */
static inline int ol_ff_unescape(const char* s, unsigned n, char* out, unsigned cap)
{
	unsigned o = 0;
	for (unsigned i = 0; i < n; ++i) {
		char c = s[i];
		if (c == '\\' && i + 1 < n) c = s[++i];
		if (o + 1 >= cap) return 0;
		out[o++] = c;
	}
	if (o + 1 > cap) return 0;
	out[o] = 0; return 1;
}
#endif
