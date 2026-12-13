#ifndef LEONIDA_OSK_H
#define LEONIDA_OSK_H
/* The game's own on-screen keyboard, used the way Leonida v0.6 uses it (OSK-REPORT.md): one dialog at a time,
 * opened through a game function with a 0x30-byte parameter struct (UTF-16 title, optional UTF-16 default text,
 * max length 159); the game reports progress in a state dword (0 = open, 1 = closed with text, other = closed
 * without text) and leaves the typed text as a NUL-terminated byte string (UTF-8) next to it. The addresses are
 * GTA VI PPSA38500 01.002.001 and live in offsets.h; the host tests replace the globals below. */
#include <stdint.h>
#define OL_OSK_UNITS 40   /* 39 UTF-16 code units + NUL, as in v0.6 */
typedef struct OlOskParam {
	int32_t a;           /* 0 */
	int32_t b;           /* -1 */
	uint16_t* title;     /* UTF-16 */
	int64_t c;           /* 0 */
	uint16_t* def;       /* UTF-16 default text or 0 */
	int32_t max_len;     /* 159 */
	int32_t e, f;        /* -1, -1 */
	int32_t g;           /* 2 */
} OlOskParam;
extern int (*g_osk_open_fn)(const OlOskParam* param);
extern volatile int32_t* g_osk_state;
extern const char* g_osk_text;
/* The game's UTF-16 input buffer of the same keyboard block (0xc00 bytes before the state dword): it holds the
 * typed text while the dialog is open and after Done. The game copies it to g_osk_text itself only when its own
 * flag at GAME_OSK_READY is clear at that moment; the menu converts it when g_osk_text stayed empty. */
extern const uint16_t* g_osk_text16;
extern const uint8_t* g_osk_ready;
/* Converts UTF-8 to UTF-16 (BMP only; anything else becomes '?'): at most max_units-1 code units plus NUL.
 * Returns the number of code units written (without the NUL). */
unsigned ol_osk_utf16(const char* src, uint16_t* dst, unsigned max_units);
/* Opens the dialog. Returns 1 when the game accepted it (state stays 0), 0 when refused. */
int ol_osk_open(const char* title, const char* def);
/* Polls. Returns 0 while open, 1 when text was copied to out (spaces trimmed, cut to cap-1 bytes at a UTF-8
 * boundary), 2 when closed with an empty text, -1 when closed without text. */
int ol_osk_poll(char* out, unsigned cap);
/* The game's state dword as it is now (0 = open, 1 = text ready, other = closed); for status texts. */
int32_t ol_osk_state_value(void);
/* The first bytes of the game's result buffer as they are now (diagnostics): byte i of the raw buffer. */
#endif
