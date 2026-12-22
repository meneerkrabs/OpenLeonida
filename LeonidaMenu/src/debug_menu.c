#include "debug_menu.h"
#include "fx.h"

/* v0.6 ELF: .data 0x11a114/0x11a118 = 1; .bss 0x184f80 = 0. */
int32_t g_debugRememberRows = 1, g_debugSearchPage = 1, g_debugButtonHints;

static const DebugPage* lookup(int32_t page)
{
    return page == OL_DEBUG_NAV_PAGE ? &kDebugPages[0] : 0;
}
int debug_menu_page(int32_t page) { return lookup(page) != 0; }
int32_t debug_menu_count(int32_t page)
{
    const DebugPage* p = lookup(page);
    return p ? p->count : 0;
}
int debug_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
    const DebugPage* p = lookup(page);
    (void)label;
    if (!p || !item || row < 0 || row >= p->count) return 0;
    *item = p->items[row];
    return 1;
}
const char* debug_menu_title(int32_t page)
{
    const DebugPage* p = lookup(page);
    return p ? p->title : 0;
}
bool debug_menu_action(int32_t page, uint8_t action, int32_t arg)
{
    return debug_effects_action(page, action, arg) != 0;
}
void debug_menu_tick(void) { debug_effects_tick(); }
int debug_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    /* p177 only has toggles. Existing action 18 stays with hooks.c. */
    (void)page; (void)action; (void)arg;
    return 0;
}
void debug_effects_tick(void) {} /* Navigation runs on the input/render paths. */

/* v0.6 0x499b9 records row+1 by page; 0x4b08a..0x4b0c0 checks the
 * originating page, toggle and bounds. Open dynamic pages also key on arg. */
static struct { int32_t parent, arg, row; bool valid; } remembered[256];
void debug_remember_row(int32_t page, int32_t parent, int32_t arg, int32_t row)
{
    if ((uint32_t)page >= 256 || row < 0) return;
    remembered[page].parent = parent;
    remembered[page].arg = arg;
    remembered[page].row = row;
    remembered[page].valid = true;
}
int32_t debug_recalled_row(int32_t page, int32_t parent, int32_t arg, int32_t count)
{
    if (!g_debugRememberRows || (uint32_t)page >= 256 || !remembered[page].valid ||
        remembered[page].parent != parent || remembered[page].arg != arg || remembered[page].row >= count) return -1;
    return remembered[page].row;
}

/* v0.6 0x4f426 gates context-dependent GFx hints. Use plain text in the
 * existing open layout rather than addressing v0.6-only GFx storage. */
const char* debug_menu_hints(int visible, int search_available)
{
    if (!visible || !g_debugButtonHints) return 0;
    return g_debugSearchPage && search_available ?
           "D-pad: Move  X: Select  O: Back  R3: Find  L3+Square: Close" :
           "D-pad: Move / adjust  X: Select  O: Back  L3+Square: Close";
}

bool debug_search_release(uint32_t buttons, int enabled)
{
    static bool armed, held;
    bool r3 = (buttons & DEBUG_R3_MASK) != 0;
    /* v0.6 0x49f72..0x4a1b6: short unmodified release, not a held repeat. */
    static unsigned samples;
    if (!enabled || (buttons & UINT32_C(0xfffb))) armed = false;
    else if (r3 && !held) { armed = true; samples = 0; }
    if (r3 && armed && ++samples > 12) armed = false;
    bool fire = armed && held && !r3;
    if (!r3) armed = false;
    held = r3;
    return fire;
}

static unsigned fold(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? (unsigned)c + ('a' - 'A') : c;
}
static bool contains(const char* label, const char* query)
{
    if (!label || !query || !*query) return false;
    for (; *label; ++label) {
        const char* a = label;
        const char* b = query;
        while (*a && *b && fold((unsigned char)*a) == fold((unsigned char)*b)) { ++a; ++b; }
        if (!*b) return true;
    }
    return false;
}
int32_t debug_search_next(int32_t page, int32_t row, int32_t count, const char* query, DebugRow get)
{
    /* FUN_00146718 starts at selected+1, wraps, and jumps to a selectable
     * substring match (FUN_00171c4c). No filtered or renumbered rows. */
    if (!query || !*query || !get || count < 2) return -1;
    if (row < -1 || row >= count) row = -1;
    for (int32_t i = 0; i < count; ++i) {
        if (++row == count) row = 0;
        MenuItem item;
        char label[256] = "";
        if (get(page, row, &item, label) && item.type != 5 && item.type != 6 && contains(item.label, query)) return row;
    }
    return -1;
}

/* A single mailbox: pad writes request fields before POSTED; script writes
 * result before READY. Neither side writes while the other owns the slot. */
enum { SEARCH_IDLE, SEARCH_POSTED, SEARCH_OSK, SEARCH_READY };
static int phase;
static int32_t search_page, search_row;
static char query[64]; /* v0.6 0x1f128..0x1f147 copies at most 63 bytes. */
static int load_phase(void) { return __atomic_load_n(&phase, __ATOMIC_ACQUIRE); }
static void set_phase(int n) { __atomic_store_n(&phase, n, __ATOMIC_RELEASE); }
bool debug_search_busy(void) { return load_phase() != SEARCH_IDLE; }
bool debug_search_post(int32_t page, int32_t row, int32_t count)
{
    if (!g_debugSearchPage || (uint32_t)page >= 256 || count < 2 || debug_search_busy()) return false;
    search_page = page;
    search_row = row;
    set_phase(SEARCH_POSTED);
    return true;
}
void debug_search_tick(int visible, int keyboard_available, int32_t page, DebugOskOpen open, DebugOskPoll poll)
{
    int state = load_phase();
    if (state == SEARCH_POSTED) {
        if (!visible || page != search_page) { set_phase(SEARCH_IDLE); return; }
        if (!keyboard_available) return;
        /* v0.6 .text 0x1f094..0x1f0c3 invokes its OSK wrapper for
         * "Search this page" with the last result as optional default. */
        if (open("Search this page", *query ? query : 0)) set_phase(SEARCH_OSK);
        else { fx_sound_fail(); set_phase(SEARCH_IDLE); }
    } else if (state == SEARCH_OSK) {
        int result = poll(query, sizeof query);
        if (result != 0) set_phase(result == 1 && *query ? SEARCH_READY : SEARCH_IDLE);
    }
}
int32_t debug_search_take(int32_t page, int32_t count, DebugRow get)
{
    if (load_phase() != SEARCH_READY) return -1;
    int32_t row = -1;
    if (page == search_page && g_debugSearchPage) {
        row = debug_search_next(page, search_row, count, query, get);
        if (row >= 0) fx_sound_ok();
        else fx_sound_fail();
    }
    set_phase(SEARCH_IDLE);
    return row;
}
