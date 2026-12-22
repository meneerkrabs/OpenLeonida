#ifndef OL_MENU_CONFIRM_H
#define OL_MENU_CONFIRM_H
#include "bodyguard_menu.h"
#include "spooner_menu.h"
#include "mdsl_runtime.h"

typedef struct {
    int page, row, action, arg;
    uint32_t started;
    bool armed;
} OlDeletePrompt;

static inline bool ol_delete_pending(const OlDeletePrompt *p)
{
    return __atomic_load_n(&p->armed, __ATOMIC_ACQUIRE);
}

static inline void ol_delete_cancel(OlDeletePrompt *p)
{
    __atomic_store_n(&p->armed, false, __ATOMIC_RELEASE);
}

static inline bool ol_bulk_delete(int page, int row, const MenuItem *item)
{
    if (!item || item->type) return false;
    int action = item->action, arg = item->arg;
#ifdef OL_MDSL
    /* Reuse the authorized owner, never a translated label or virtual ordinal. */
    if (mdsl_page(page)) {
        md_row descriptor;
        if (action != MD_OWNER_ACTION || !md_row_at(mdsl_view(), page - MDSL_BASE, row, &descriptor)) return false;
        const mdsl_binding *b = mdsl_resolve(&descriptor, NULL);
        if (!b) return false; /* unbound rows cannot dispatch */
        page = b->owner;
        action = b->action;
        arg = b->arg;
    }
#else
    (void)row;
#endif
    if (page == SPOONER_MENU_PAGE_REMOVE && action == SPOONER_MENU_ACTION_DELETE)
        return arg == 2 || arg == 5 || arg == 13;
    if (page == BODYGUARD_MENU_PAGE)
        return action == BODYGUARD_ACTION_PEDS && arg == BODYGUARD_PEDS_DELETE;
    return action == BODYGUARD_ACTION_EXTRA &&
           ((page == BODYGUARD_ATTACKERS_PAGE && arg == BODYGUARD_PED_DELETE_ATTACKERS) ||
            (page == BODYGUARD_OTHER_PEDS_PAGE && arg == BODYGUARD_PED_DELETE_SPAWNED));
}

static inline bool ol_delete_filter(OlDeletePrompt *p, int page, int row, const MenuItem *item,
                                    uint32_t frame, uint32_t buttons, bool ok, bool back)
{
    /* Pad owns the details; the renderer reads only the atomic flag.
     * Returning true consumes an edge, never a held-button repeat. */
    bool active = ol_delete_pending(p);
    if (active && (!item || page != p->page || row != p->row || frame - p->started >= 120u)) {
        ol_delete_cancel(p);
        active = false;
    }
    if (back || (buttons & 0xbfffu)) { /* anything besides Cross */
        if (active) ol_delete_cancel(p);
        return (back && active) || (ok && ol_bulk_delete(page, row, item));
    }
    if (!ok) return false;
    if (active) {
        ol_delete_cancel(p);
        return !ol_bulk_delete(page, row, item) || p->action != item->action || p->arg != item->arg;
    }
    if (!ol_bulk_delete(page, row, item)) return false;
    p->action = item->action;
    p->arg = item->arg;
    p->page = page;
    p->row = row;
    p->started = frame;
    __atomic_store_n(&p->armed, true, __ATOMIC_RELEASE);
    return true;
}
#endif
