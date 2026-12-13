/* On-screen keyboard: the protocol of Leonida v0.6 (OSK-REPORT.md) over four game-side hooks. Freestanding. */
#include "osk.h"
#include "offsets.h"
#include <stddef.h>

/* Game side, GTA VI PPSA38500 01.002.001: the keyboard routine v0.6 calls, its state dword, its UTF-8 result
 * buffer and its ready flag. Host tests replace these pointers before use. */
static int osk_game_call(const OlOskParam* param)
{
	((void (*)(const OlOskParam*))(uintptr_t)GAME_OSK_OPEN)(param);
	return 0;
}
int (*g_osk_open_fn)(const OlOskParam* param) = osk_game_call;
volatile int32_t* g_osk_state = (volatile int32_t*)(uintptr_t)GAME_OSK_STATE;
const char* g_osk_text = (const char*)(uintptr_t)GAME_OSK_TEXT;
const uint16_t* g_osk_text16 = (const uint16_t*)(uintptr_t)(GAME_OSK_STATE - 0xc00);
const uint8_t* g_osk_ready = (const uint8_t*)(uintptr_t)GAME_OSK_READY;

unsigned ol_osk_utf16(const char* src, uint16_t* dst, unsigned max_units)
{
	unsigned n = 0;
	if (!src || !dst || max_units < 2) { if (dst && max_units) dst[0] = 0; return 0; }
	while (*src) {
		unsigned c = (unsigned char)*src, cp, len;
		if (c < 0x80) { cp = c; len = 1; }
		else if ((c & 0xe0) == 0xc0 && (src[1] & 0xc0) == 0x80) { cp = ((c & 0x1f) << 6) | ((unsigned char)src[1] & 0x3f); len = 2; }
		else if ((c & 0xf0) == 0xe0 && (src[1] & 0xc0) == 0x80 && (src[2] & 0xc0) == 0x80) {
			cp = ((c & 0x0f) << 12) | (((unsigned char)src[1] & 0x3f) << 6) | ((unsigned char)src[2] & 0x3f); len = 3;
		} else { cp = '?'; len = 1; }                      /* broken lead byte or 4-byte sequence */
		if (n + 1 >= max_units) break;                    /* a sequence never straddles the cap */
		dst[n++] = cp > 0xffff ? (uint16_t)'?' : (uint16_t)cp;
		src += len;
	}
	dst[n] = 0;
	return n;
}
static bool state_is_open(void) { return *g_osk_state == 0; }

/* The menu's own notion of "a dialog of ours is up": set when an open succeeds, cleared when a poll sees it closed. */
static bool ours_open;
int ol_osk_open(const char* title, const char* def)
{
	static OlOskParam param;
	static uint16_t title16[OL_OSK_UNITS], def16[OL_OSK_UNITS];
	/* The game's flag at GAME_OSK_READY: non-zero means the keyboard is blocked (the game's own update then drops the
	 * typed text: it copies that flag into the block and skips the conversion). v0.6 refuses in that case; the flag
	 * is never written here. */
	if (!g_osk_ready || *g_osk_ready) return 0;
	if (ours_open) {
		if (state_is_open()) return 0;                    /* ours is still up */
		ours_open = false;                                /* closed without us polling: a new one may go out */
	}
	param.a = 0; param.b = -1; param.c = 0; param.max_len = 159; param.e = -1; param.f = -1; param.g = 2;
	ol_osk_utf16(title, title16, OL_OSK_UNITS);
	param.title = title16;
	if (def && *def) {
		ol_osk_utf16(def, def16, OL_OSK_UNITS);
		param.def = def16;
	} else param.def = 0;
	g_osk_open_fn(&param);
	if (*g_osk_state != 0) return 0;                      /* the game refused */
	ours_open = true;
	return 1;
}
int ol_osk_poll(char* out, unsigned cap)
{
	int32_t st = *g_osk_state;
	if (st == 0) return 0;
	ours_open = false;
	if (st != 1) return -1;
	const char* s = g_osk_text ? g_osk_text : "";
	while (*s == ' ') ++s;
	const char* e = s;
	while (*e) ++e;
	while (e > s && e[-1] == ' ') --e;
	if (e == s && g_osk_text16 && g_osk_text16[0]) {      /* the game left its byte copy empty: convert its UTF-16 */
		const uint16_t* w = g_osk_text16;
		while (*w == ' ') ++w;
		unsigned units = 0;
		while (w[units]) ++units;
		while (units > 0 && w[units - 1] == ' ') --units;
		if (!units) { if (out && cap) out[0] = 0; return 2; }
		if (!out || cap == 0) return 1;
		unsigned n = 0;
		for (unsigned i = 0; i < units && n + 1 < cap;) {
			unsigned cp = w[i];
			unsigned need = 1;
			if (cp >= 0xd800 && cp < 0xdc00 && i + 1 < units && w[i + 1] >= 0xdc00 && w[i + 1] < 0xe000) { cp = 0x10000 + ((cp - 0xd800) << 10) + (w[i + 1] - 0xdc00); i += 2; }
			else ++i;
			if (cp < 0x80) need = 1; else if (cp < 0x800) need = 2; else if (cp < 0x10000) need = 3; else need = 4;
			if (n + need >= cap) break;
			if (need == 1) out[n++] = (char)cp;
			else {
				for (unsigned k = need - 1; k > 0; --k) { out[n + k] = (char)(0x80 | (cp & 0x3f)); cp >>= 6; }
				out[n] = (char)((need == 2 ? 0xc0 : need == 3 ? 0xe0 : 0xf0) | cp);
				n += need;
			}
		}
		out[n] = 0;
		return 1;
	}
	if (e == s) { if (out && cap) out[0] = 0; return 2; }
	if (!out || cap == 0) return 1;
	unsigned n = 0;
	while (s < e && n + 1 < cap) {
		unsigned len = (*s & 0x80) == 0 ? 1 : (*s & 0xe0) == 0xc0 ? 2 : (*s & 0xf0) == 0xe0 ? 3 : (*s & 0xf8) == 0xf0 ? 4 : 1;
		if (n + len >= cap) break;                        /* never cut inside a UTF-8 sequence */
		for (unsigned i = 0; i < len && s < e; ++i) out[n++] = *s++;
	}
	out[n] = 0;
	return 1;
}
int32_t ol_osk_state_value(void) { return g_osk_state ? *g_osk_state : 0; }
