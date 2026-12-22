/* Record the real draw_row boundary without a movie or console. */
#include <assert.h>
#include <string.h>
#include "layout.h"
#include "items.h"

static UiValue scratch, labels[18], values[18];
static unsigned char widgets[18];
static int shown[2], cap = 18;
static MenuItem current;
static char caption[2][320];
static double left[2], width[2];
static bool set(void *ui, uintptr_t object, const char *name, UiValue *v, int a, int b)
{
    (void)ui; (void)a; (void)b;
    assert(object < 2 && !strcmp(name, "visible"));
    shown[object] = (int)v->value;
    return true;
}
#undef GAME_UI_SET_MEMBER
#define GAME_UI_SET_MEMBER set
#undef UI_SCRATCH
#define UI_SCRATCH (&scratch)
#undef UI_TEXT_FIELDS_ADDRESS
#define UI_TEXT_FIELDS_ADDRESS ((uintptr_t)labels)
#undef UI_VALUE_FIELDS_ADDRESS
#define UI_VALUE_FIELDS_ADDRESS ((uintptr_t)values)
#undef UI_WIDGET_SLOTS_ADDRESS
#define UI_WIDGET_SLOTS_ADDRESS ((uintptr_t)widgets)
#include "layout_rows.c"

int32_t g_page, g_sel, g_first, g_font[3], g_olRowHeight = 64, g_olRowIcons;
int settings_hotkeys_visible(void) { return cap; }
double settings_hotkeys_row_y(int row) { return 604.0 + row * 64.0; }
int32_t page_items(int32_t page) { (void)page; return 18; }
int get_item(int page, int index, MenuItem *item, char *label)
{
    (void)page; (void)label;
    assert(index >= 0 && index < cap);
    *item = current;
    return 1;
}
void html_c(char *out, const char *align, int font, unsigned size, const char *text)
{
    (void)font; (void)size; (void)align;
    assert(strlen(text) < 320);
    strcpy(out, text);
}
void center_text(void *ui, UiValue *field, const char *text, double x, double w, double y, double h)
{
    (void)ui;
    assert(y == 1692 && h == 64 && field->value < 2);
    left[field->value] = x;
    width[field->value] = w;
    strcpy(caption[field->value], text);
}
void rect(void *ui, void *f, int c, double x, double y, double w, double h, double a)
{
    (void)ui; (void)f; (void)c; (void)x; (void)y; (void)w; (void)h; (void)a;
    assert(0 && "no slider assigned");
}
int main(void)
{
    memset(widgets, 255, sizeof widgets);
    values[17].value = 1;
    current = (MenuItem){.type = 5, .label = "Body trim (gold, carbon)", .text = "No trim list"};
    draw_row(NULL, 17, 1);
    assert(shown[0] && shown[1]);
    assert(!strcmp(caption[0], "Body trim (gold, c...") && !strcmp(caption[1], "No trim list"));
    assert(left[0] + width[0] + 16 == left[1] && left[1] + width[1] == 3591);
    cap = 6;
    draw_row(NULL, 17, 1);
    assert(!shown[0] && !shown[1]);
    cap = 18;
    current = (MenuItem){.type = 1, .label = "Settings Menu"};
    draw_row(NULL, 17, 1);
    assert(shown[1] && !strcmp(caption[1], "Open"));
    g_olRowIcons = 1;
    draw_row(NULL, 17, 1);
    assert(!shown[1]);
    current = (MenuItem){.type = 6, .label = "Saved position"};
    draw_row(NULL, 17, 1);
    assert(shown[0] && !shown[1] && left[0] == 2804 && width[0] == 805);
    return 0;
}
