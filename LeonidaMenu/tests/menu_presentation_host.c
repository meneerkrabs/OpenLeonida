#include <assert.h>
#include <string.h>
#include "menu_presentation.h"
#include "menu_confirm.h"

static void confirmation(void)
{
    const int page = SPOONER_MENU_PAGE_REMOVE;
    MenuItem del = {.action = SPOONER_MENU_ACTION_DELETE, .arg = 13};
    assert(ol_bulk_delete(page, 0, &del));
    assert(!ol_bulk_delete(page + 1, 0, &del));
    del.arg = 1; /* last object, not all */
    assert(!ol_bulk_delete(page, 0, &del));
    del.arg = 2;
    assert(ol_bulk_delete(page, 0, &del));
    MenuItem guards = {.action = BODYGUARD_ACTION_PEDS, .arg = BODYGUARD_PEDS_DELETE};
    assert(ol_bulk_delete(BODYGUARD_MENU_PAGE, 0, &guards));
    guards.type = 5;
    assert(!ol_bulk_delete(BODYGUARD_MENU_PAGE, 0, &guards));

    OlDeletePrompt p = {0};
    const unsigned x = 0x4000, circle = 0x2000;
    assert(ol_delete_filter(&p, page, 0, &del, 1, x, true, false));
    assert(ol_delete_pending(&p));
    (void)ol_delete_filter(&p, page, 0, &del, 2, x, false, false); /* hold */
    assert(ol_delete_pending(&p));
    (void)ol_delete_filter(&p, page, 0, &del, 3, 0, false, false);
    assert(!ol_delete_filter(&p, page, 0, &del, 4, x, true, false)); /* dispatch once */
    assert(!ol_delete_pending(&p));
    assert(ol_delete_filter(&p, page, 0, &del, 5, x, true, false));
    assert(ol_delete_filter(&p, page, 0, &del, 6, circle, false, true));
    assert(!ol_delete_pending(&p));
    assert(!ol_delete_filter(&p, page, 0, &del, 7, circle, false, true));
    assert(ol_delete_filter(&p, page, 0, &del, 8, x, true, false));
    assert(ol_delete_filter(&p, page, 1, &del, 9, x, true, false)); /* changed row */
    assert(ol_delete_filter(&p, page, 1, &del, 129, x, true, false)); /* expired */
    assert(ol_delete_filter(&p, page, 1, &del, 130, x | 0x10, true, false));
    assert(!ol_delete_pending(&p));
    assert(ol_delete_filter(&p, page, 0, &del, 131, x, true, false));
    del.arg = 1;
    assert(ol_delete_filter(&p, page, 0, &del, 132, x, true, false)); /* no retarget */
    del.arg = 2;
    assert(ol_delete_filter(&p, page, 0, &del, UINT32_MAX, x, true, false));
    assert(!ol_delete_filter(&p, page, 0, &del, 1, x, true, false)); /* wrap */
}

int main(void)
{
    confirmation();
    assert(OL_CONTEXT_X + OL_CONTEXT_W < OL_TITLE_X);
    assert(OL_TITLE_X + OL_TITLE_W < OL_COUNTER_X);
    assert(OL_COUNTER_X + OL_COUNTER_W == 3591);
    assert(2 * OL_TITLE_X + OL_TITLE_W == 6413); /* centred on the 805-unit strip */
    assert(!strcmp(ol_menu_context(false), "v0.1 beta"));
    assert(!strcmp(ol_menu_context(true), "Menu DSL"));
    char text[OL_CAPTION_BYTES];
    assert(!strcmp(ol_caption(text, "Lua/Luau Plugins Menu", 25), "Lua/Luau Plugins Menu"));
    assert(!strcmp(ol_caption(text, "Soft swap (the story keeps working)", 25), "Soft swap (the story k..."));
    assert(!strcmp(ol_caption(text, "A&amp;B", 3), "A&amp;B"));
    assert(!strcmp(ol_caption(text, "A&amp;B wider", 5), "A&amp;..."));
    assert(!strcmp(ol_caption(text, "café 🙂 dogs", 9), "café 🙂..."));
    MenuItem status = {.type = 5, .label = "PandaMart status", .text = "Closed"};
    OlRowColumns c = ol_row_columns(&status);
    assert(c.label_width == 377 && c.value_x == 3215 && c.value_end == 3591);
    assert(c.value_x - (2822 + c.label_width) == 16);
    assert(!strcmp(ol_caption(text, "No appearance provider", c.value_chars), "No appearance provider"));
    status.label = "";
    status.text = "buy cat $23 | $2977 | owned";
    c = ol_row_columns(&status);
    assert(c.value_x == 2822 && c.value_end == 3591);
    assert(!strcmp(ol_caption(text, status.text, c.value_chars), status.text));
    status.text = "";
    assert(ol_row_columns(&status).label_width == 769);
    assert(ol_row_columns(&(MenuItem){.type = 3}).label_width + 2822 < 3189);
    assert(ol_row_columns(&(MenuItem){.type = 4}).value_end == 3432);
    assert(ol_menu_link(0, &(MenuItem){.type = 1}));
    assert(!ol_menu_link(0, &(MenuItem){.action = MD_SUBMENU}));
    assert(!strcmp(ol_menu_summary(0, 0), "Empty"));
    assert(!strcmp(ol_menu_summary(7, 0), "Info"));
    assert(!ol_menu_summary(7, 6));
    return 0;
}
