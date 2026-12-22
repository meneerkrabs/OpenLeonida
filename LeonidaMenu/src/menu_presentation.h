#ifndef OL_MENU_PRESENTATION_H
#define OL_MENU_PRESENTATION_H
#include "types.h"
#include "mdsl_runtime.h"

/* The three GFx fields share the strip, never the same horizontal space. */
enum {
    OL_CONTEXT_X = 2822, OL_CONTEXT_W = 152,
    OL_TITLE_X = 2982, OL_TITLE_W = 449,
    OL_COUNTER_X = 3439, OL_COUNTER_W = 152,
    OL_CAPTION_BYTES = 128
};

static inline const char *ol_menu_context(bool dsl)
{
    return dsl ? "Menu DSL" : "v0.1 beta";
}

static inline bool ol_virtual_page(int page)
{
#ifdef OL_MDSL
    return mdsl_page(page);
#else
    (void)page;
    return false;
#endif
}

/* Presentation only: a virtual link is still a type-0 command, not a
 * uint8_t page. An identically numbered static command is not a link. */
static inline bool ol_menu_link(int page, const MenuItem *item)
{
    if (item->type == 1) return true;
    if (item->type) return false;
#ifdef OL_MDSL
    if (!page && item->action == MDSL_OPEN) return mdsl_view() != NULL;
#endif
    return ol_virtual_page(page) && (item->action == MD_SUBMENU ||
           item->action == MD_OWNER_LINK || item->action == MD_OWNER_BROWSER);
}

static inline const char *ol_menu_summary(int rows, int total)
{
    return total ? NULL : rows ? "Info" : "Empty";
}

typedef struct {
    unsigned label_width, value_x, value_end, label_chars, value_chars;
} OlRowColumns;

/* Fixed field edges keep a long label out of the value, slider and icon.
 * Character budgets are estimates, not metrics for every selectable font. */
static inline OlRowColumns ol_row_columns(const MenuItem *item)
{
    switch (item->type) {
    case 1:
        if (item->value) return (OlRowColumns){305, 3143, 3531, 17, 22};
        /* fall through */
    case 2: return (OlRowColumns){660, 3498, 3591, 37, 5};
    case 3: return (OlRowColumns){351, 3498, 3591, 20, 0};
    case 4: return (OlRowColumns){289, 3127, 3432, 16, 11};
    case 5:
        if (!item->label || !*item->label) return (OlRowColumns){769, 2822, 3591, 0, 48};
        if (item->text && *item->text) return (OlRowColumns){377, 3215, 3591, 21, 22};
        break;
    }
    return (OlRowColumns){769, 2822, 3591, 42, 42};
}

/* Plain captions only. Count UTF-8 characters and the escaped ampersands
 * used by the source tables, not bytes. Never edit a borrowed label. */
static inline const char *ol_caption(char out[OL_CAPTION_BYTES], const char *text, unsigned limit)
{
    if (!text) return "";
    unsigned n = 0, cut = 0;
    for (unsigned i = 0; text[n]; ++i) {
        if (i == limit) break;
        if (i + 3 == limit) cut = n;
        const char *p = text + n;
        unsigned len = 1;
        if (*p == '&' && p[1] == 'a' && p[2] == 'm' && p[3] == 'p' && p[4] == ';') len = 5;
        else while (len < 4 && (p[len] & 0xc0) == 0x80) ++len;
        if (n + len > OL_CAPTION_BYTES - 4) {
            if (i + 3 < limit) cut = n;
            break;
        }
        n += len;
    }
    if (!text[n]) return text;
    for (unsigned i = 0; i < cut; ++i) out[i] = text[i];
    out[cut] = out[cut + 1] = out[cut + 2] = '.';
    out[cut + 3] = 0;
    return out;
}
#endif
