/* Host test: the on-screen keyboard protocol of Leonida v0.6 with a fake game. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/osk.h"

static OlOskParam last;
static int calls, mode;
static int32_t state;
static char text[200];
static uint8_t ready = 0;            /* the game's "blocked" flag: clear = allowed */
static int fake_open(const OlOskParam* p) { last = *p; ++calls; state = mode == 2 ? 5 : 0; return 0; }
static int eq16(const uint16_t* u, const char* ascii) { for (unsigned i = 0; ; ++i) { if (u[i] != (uint16_t)(unsigned char)ascii[i]) return 0; if (!ascii[i]) return 1; } }
static void fake_feed(int new_state, const char* s) { state = new_state; snprintf(text, sizeof text, "%s", s); }

static uint16_t g_text16[160];   /* the game's UTF-16 input buffer (normally zero: the byte copy is used) */
int main(void)
{
	g_osk_open_fn = fake_open; g_osk_state = &state; g_osk_text = text; g_osk_text16 = g_text16; g_osk_ready = &ready;
	/* UTF-8 -> UTF-16: ASCII, two-byte (é), three-byte (€), broken lead byte, and the 39-unit cap */
	uint16_t u[64];
	unsigned n = ol_osk_utf16("A\xC3\xA9\xE2\x82\xAC", u, 64);
	assert(n == 3 && u[0] == 'A' && u[1] == 0xE9 && u[2] == 0x20AC && u[3] == 0);
	assert(ol_osk_utf16("\xFFx", u, 64) == 2 && u[0] == '?' && u[1] == 'x');
	memset(u, 0x55, sizeof u);
	assert(ol_osk_utf16("0123456789012345678901234567890123456789", u, OL_OSK_UNITS) == OL_OSK_UNITS - 1 && u[OL_OSK_UNITS - 1] == 0 && u[OL_OSK_UNITS] == 0x5555);
	/* a two-byte unit that would straddle the cap is dropped whole */
	assert(ol_osk_utf16("01234567890123456789012345678901234567\xC3\xA9z", u, OL_OSK_UNITS) == OL_OSK_UNITS - 1 && u[OL_OSK_UNITS - 2] == 0xE9);   /* 38 digits + é fill the 39 units, z is dropped */
	assert(ol_osk_utf16("0123456789012345678901234567890123456789\xC3\xA9z", u, OL_OSK_UNITS) == OL_OSK_UNITS - 1 && u[OL_OSK_UNITS - 2] == '8');   /* a unit that would straddle the cap is dropped whole */
	printf("utf16 ok\n");

	char out[64];
	/* open: struct layout, title/default, and the game's accept/refuse */
	state = 0; calls = 0; mode = 0;
	assert(ol_osk_open("Location name", "Pier 14") == 1 && calls == 1);
	assert(last.a == 0 && last.b == -1 && last.c == 0 && last.max_len == 159 && last.e == -1 && last.f == -1 && last.g == 2);
	assert(last.title && last.title[0] == 'L' && eq16(last.title, "Location name"));   /* whole title, NUL included */
	assert(last.def && last.def[0] == 'P' && eq16(last.def, "Pier 14"));
	assert(ol_osk_open("Second", 0) == 0 && calls == 1);               /* state != 0: a dialog is already open */
	/* refused by the game: state not 0 after the call */
	state = 3; mode = 2; assert(ol_osk_open("Third", 0) == 0 && calls == 2);
	state = 0; mode = 0; ready = 0; assert(ol_osk_open("Fourth", 0) == 1 && calls == 3);   /* flag clear: allowed */
	state = 3; ready = 1; assert(ol_osk_open("Fifth", 0) == 0 && calls == 3); ready = 0;                /* flag set (blocked): refused, nothing called */
	state = 0;
	/* poll: 0 = open, 1 = text (trimmed), 2 = empty, -1 = cancelled; text longer than the cap is cut */
	assert(ol_osk_poll(out, sizeof out) == 0);
	fake_feed(1, "  Deck  fourteen  "); assert(ol_osk_poll(out, sizeof out) == 1 && !strcmp(out, "Deck  fourteen"));
	fake_feed(1, "   "); assert(ol_osk_poll(out, sizeof out) == 2);
	fake_feed(4, "ignored"); assert(ol_osk_poll(out, sizeof out) == -1);
	fake_feed(1, "0123456789"); char small[5]; assert(ol_osk_poll(small, sizeof small) == 1 && !strcmp(small, "0123"));
	fake_feed(1, "a\xC3\xA9" "bc"); char cut[3]; assert(ol_osk_poll(cut, sizeof cut) == 1 && !strcmp(cut, "a"));
	/* the game left its byte copy empty: the UTF-16 input buffer 0xc00 bytes before the state is converted */
	fake_feed(1, ""); g_text16[0] = 'g'; g_text16[1] = 'h'; g_text16[2] = 0xe9; g_text16[3] = 0x20ac; g_text16[4] = 0xd83d; g_text16[5] = 0xde00; g_text16[6] = ' '; g_text16[7] = ' '; g_text16[8] = 0;
	assert(ol_osk_poll(out, sizeof out) == 1 && !strcmp(out, "gh\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80"));
	fake_feed(1, ""); g_text16[0] = ' '; g_text16[1] = ' '; g_text16[2] = 0;   /* only spaces: empty */
	assert(ol_osk_poll(out, sizeof out) == 2);
	g_text16[0] = 0;
	printf("osk ok\n");
	return 0;
}
