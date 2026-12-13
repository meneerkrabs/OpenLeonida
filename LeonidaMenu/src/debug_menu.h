#ifndef OL_DEBUG_MENU_H
#define OL_DEBUG_MENU_H
#include "types.h"

#define OL_DEBUG_NAV_PAGE 177 /* v0.6 p169 */
#define DEBUG_R3_MASK UINT32_C(0x0004) /* raw pad_hook buttons, v0.6 .text 0x49f72; not the latched mask */
extern int32_t g_debugRememberRows, g_debugSearchPage, g_debugButtonHints;

typedef struct DebugPage {
    int32_t page, count;
    const char* title;
    const MenuItem* items;
} DebugPage;
extern const DebugPage kDebugPages[1];
int debug_menu_page(int32_t page);
int32_t debug_menu_count(int32_t page);
int debug_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* debug_menu_title(int32_t page);
bool debug_menu_action(int32_t page, uint8_t action, int32_t arg);
void debug_menu_tick(void);
int debug_effects_action(int32_t page, uint8_t action, int32_t arg);
void debug_effects_tick(void);

/* The caller takes care of row selectability and existing special-entry initialisation. */
void debug_remember_row(int32_t page, int32_t parent, int32_t arg, int32_t row);
int32_t debug_recalled_row(int32_t page, int32_t parent, int32_t arg, int32_t count);
const char* debug_menu_hints(int visible, int search_available);

typedef int (*DebugRow)(int page, int row, MenuItem*, char*);
typedef int (*DebugOskOpen)(const char*, const char*);
typedef int (*DebugOskPoll)(char*, unsigned);
/* Post/take on the pad path only. Tick/open/poll on the script path only. */
bool debug_search_post(int32_t page, int32_t row, int32_t count);
bool debug_search_busy(void);
void debug_search_tick(int visible, int keyboard_available, int32_t page, DebugOskOpen open, DebugOskPoll poll);
int32_t debug_search_take(int32_t page, int32_t count, DebugRow get);
int32_t debug_search_next(int32_t page, int32_t row, int32_t count, const char* query, DebugRow get);
/* Call on every successful raw pad sample. Only an unmodified R3 release can fire. */
bool debug_search_release(uint32_t buttons, int enabled);
#endif
