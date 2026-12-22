#include "layout.h"
#include "menu_presentation.h"
#include "gfx.h"
#include "globals.h"
#include "items.h"
#include "pad.h"
#include "tables.h"
#include "settings_hotkeys_menu.h"

#define FIELD(a) ((UiValue*)(uintptr_t)(a))
#define SLOT(a, i) FIELD((a) + (uintptr_t)(i) * 0x30)
#define WIDGETS ((uint8_t*)(uintptr_t)UI_WIDGET_SLOTS_ADDRESS)

/* Font names by `*value - 7`; the mask below marks which entries exist. fontapp
   keeps the identical table (0x2f5b0) and the linker merges the two. */
static const char* const kFontNames[24] = {"gta_art_deco_gamer_condensed_bold",
                                           0,
                                           0,
                                           0,
                                           0,
                                           "gta_art_deco_regular",
                                           "gta_art_deco_bold",
                                           "robin_pro_bold",
                                           "robin_pro_regular",
                                           "gta_art_deco_condensed_heavy",
                                           "gta_art_deco_regular_monospaced",
                                           "gta_art_deco_condensed_bold_monospaced",
                                           "pricedown",
                                           0,
                                           "futura_book",
                                           "machine_pro",
                                           "gta_subtract",
                                           "gta_art_deco_currency_condensed_bold",
                                           "pricedown_italic",
                                           "rage_italic",
                                           "gta_art_deco_regular",
                                           "gta_art_deco_regular",
                                           "gta_art_deco_bold",
                                           "gta_art_deco_condensed_bold"};

// inlined into rows_layout, pv_layout and draw_row
static void visible(void* ui, UiValue* field, int show)
{
	*UI_SCRATCH = (UiValue){UINT64_MAX, UINT64_MAX, 0, 2, 0, !!show, 0};
	((UiMemberFn)(uintptr_t)GAME_UI_SET_MEMBER)(ui, field->value, "visible", UI_SCRATCH, 0, 0);
}

// inlined into rows_layout
static void invoke(void* ui, UiValue* field, const char* method, UiValue* args, int count)
{
	((UiInvokeFn)(uintptr_t)GAME_UI_INVOKE_METHOD)(ui, field->value, 0, method, args, count);
}

/* Head of a numeric UiValue (type 5). Assigning the whole 32-byte head keeps it
   a single pooled vector store, as in the original's scrollbar argument arrays. */
static const UiValueHead kNumberHead = {UINT64_MAX, UINT64_MAX, 0, 5, 0};
static void number(UiValue* value, double d)
{
	union {
		double d;
		uint64_t u;
	} bits = {.d = d};
	*(UiValueHead*)value = kNumberHead;
	value->value = bits.u;
	value->extra = 0;
}

// inlined into pv_layout and draw_row
static char* append(char* out, const char* s)
{
	while (*s) *out++ = *s++;
	*out = 0;
	return out;
}

// inlined into pv_layout and draw_row
static char* hex_digits(char* out, uint32_t value)
{
	static const char digits[] = "0123456789ABCDEF";
	for (int shift = 28; shift >= 0; shift -= 4) *out++ = digits[(value >> shift) & 15];
	*out = 0;
	return out;
}

// 0x16df0
void rows_layout(void* ui, uint32_t show)
{
	int first = g_first, selected = g_sel, page = g_page, count = page_items(page);
	int cap = settings_hotkeys_visible();
	rect(ui, FIELD(UI_SLIDER_HIGHLIGHT_ADDRESS), 0x2ec4, 2804, settings_hotkeys_row_y(selected - first), 805,
	     (double)g_olRowHeight, 1);
	position_text(ui, page, selected);
	int widgets = 0, separators = 0;
	for (int row = 0; row < 18; ++row) {
		MenuItem item;
		char label[192];
		int valid = show && row < cap && first + row < count;
		int slider = 0;
		if (valid) slider = get_item(page, first + row, &item, label) && item.type == 3;
		int slot = slider && widgets < 10;
		WIDGETS[row] = slot ? widgets : 255;
		widgets += slot;
		draw_row(ui, row, show);
		if (valid && get_item(page, first + row, &item, label) && item.type == 6 && separators < 6)
			sep_draw(ui, separators++, row, item.label);
	}
	for (; separators < 6; ++separators) {
		UiValue* f = SLOT(UI_SEPARATOR_ADDRESS, separators);
		if (f->type) invoke(ui, f, "clear", 0, 0);
	}
	for (; widgets < 10; ++widgets) {
		const uintptr_t bases[] = {UI_SLIDER_BACKGROUND_ADDRESS, UI_SLIDER_BAR_ADDRESS, UI_SLIDER_FILL_ADDRESS,
		                           UI_SLIDER_KNOB_ADDRESS, UI_SLIDER_KNOB_INNER_ADDRESS};
		for (int i = 0; i < 5; ++i) {
			UiValue* f = SLOT(bases[i], widgets);
			if (i < 2 || f->type) visible(ui, f, 0);
		}
	}
	*(int32_t*)(uintptr_t)UI_SELECTED_ADDRESS = selected;
	pv_layout(ui, show);
	icons_layout(ui, show);
	pm_layout(ui, show);
	UiValue* scroll = FIELD(UI_SCROLL_BAR_ADDRESS);
	if (scroll->type) {
		invoke(ui, scroll, "clear", 0, 0);
		int rows = page_items(g_page), shown = rows < cap ? rows : cap;
		int total = page_items(g_page);
		if (g_showScrollbar && rows > 0 && show && total > shown) {
			double height = shown * (double)g_olRowHeight - 14.0, thumb = height * shown / total;
			if (thumb < 41) thumb = 41;
			double top = settings_hotkeys_body_y() + 7.0;
			double y = (height - thumb) * g_first / (total - shown) + top;
			{
				UiValue fill[2];
				number(&fill[0], 0x0a0a0a);
				number(&fill[1], .95);
				invoke(ui, scroll, "beginFill", fill, 2);
			}
			{
				UiValue shape[6];
				number(&shape[0], 2774);
				number(&shape[1], top);
				number(&shape[2], 14);
				number(&shape[3], height);
				number(&shape[4], 14);
				number(&shape[5], 14);
				invoke(ui, scroll, "drawRoundRect", shape, 6);
			}
			invoke(ui, scroll, "endFill", 0, 0);
			{
				UiValue fill[2];
				number(&fill[0], 0x2ec4);
				number(&fill[1], 1);
				invoke(ui, scroll, "beginFill", fill, 2);
			}
			{
				UiValue shape[6];
				number(&shape[0], 2774);
				number(&shape[1], y);
				number(&shape[2], 14);
				number(&shape[3], thumb);
				number(&shape[4], 14);
				number(&shape[5], 14);
				invoke(ui, scroll, "drawRoundRect", shape, 6);
			}
			invoke(ui, scroll, "endFill", 0, 0);
		}
	}
}

// 0x17830
void pv_layout(void* ui, int show)
{
	int page = g_page, selected = g_sel;
	int active = show && (unsigned)page < 11 && ((0x680u >> page) & 1);
	for (int i = 0; i < 5; ++i) {
		UiValue* f = SLOT(UI_PREVIEW_HEADER_ADDRESS, i);
		if (f->type) visible(ui, f, active);
	}
	if (!active || !FIELD(UI_PREVIEW_DETAIL_ADDRESS)->type) return;
	char title[96], detail[96], html[256];
	if (page == 10) {
		append(title, kAnims[selected].name);
		if ((unsigned)(selected - 34) < 2)
			append(detail, selected == 34 ? "rotation" : "pulse");
		else {
			char* p = layout_uapp(detail, kAnims[selected].unknown);
			append(p, " frames   30 fps");
		}
	} else if (page == 7) {
		int index = g_blipSorted ? g_blipOrder[selected] : selected;
		const BlipSpriteRow* b = &gta6_blip_sprites[index];
		if (b->name)
			append(title, b->name);
		else
			hexapp(title, b->id);
		if (!b->texture)
			append(detail, "  (GFx blip, no texture)");
		else
			hex_digits(append(detail, "id 0x"), b->id);
	} else {
		const ImageDictRow* d = &kImgDicts[g_imgDict];
		const ImageTextureRow* t = &kImgTex[d->first + selected];
		append(title, t->name);
		char* p = layout_uapp(detail, t->width);
		*p++ = 'x';
		p = layout_uapp(p, t->height);
		p = append(p, "   ");
		append(p, d->name);
	}
	rect(ui, FIELD(UI_PREVIEW_HEADER_ADDRESS), 0x2ec4, 2158, 367, 598, 64, 1);
	rect(ui, FIELD(UI_PREVIEW_BODY_ADDRESS), 0x0a0a0a, 2158, 431, 598, 598, .95);
	rect(ui, FIELD(UI_PREVIEW_FOOTER_ADDRESS), 0x2ec4, 2158, 1029, 598, 75, 1);
	html_c(html, "center", g_font[2], 39, title);
	center_text(ui, FIELD(UI_PREVIEW_TITLE_ADDRESS), html, 2158, 598, 367, 64);
	html_c(html, "center", g_font[1], 39, detail);
	center_text(ui, FIELD(UI_PREVIEW_DETAIL_ADDRESS), html, 2158, 598, 1029, 75);
}

// 0x18060
void draw_row(void* ui, uint32_t row, int show)
{
	int cap = settings_hotkeys_visible();
	/* A smaller cap must hide the old fields too. Only reject non-slots. */
	if (row >= 18) return;
	int index = g_first + row, count = show ? page_items(g_page) : 0;
	MenuItem item = {0};
	char label[192], html[320], value[256] = {0};
	int valid = show && (int)row < cap && index < count && get_item(g_page, index, &item, label);
	const double row_h = (double)g_olRowHeight, middle_y = row_h * 0.5;
	double y = settings_hotkeys_row_y((int)row);
	if (valid) {
		char caption[OL_CAPTION_BYTES];
		/* Local copy only. Never change the row seen by the pad or MCP. */
#ifdef OL_MDSL
		mdsl_display(g_page, index, &item);
#endif
		if (item.type == 0 && ol_menu_link(g_page, &item)) item.type = 1;
		OlRowColumns columns = ol_row_columns(&item);
		int separator = item.type == 6;
		if (separator) {
			html_c(html, "center", g_font[2], 37, item.label);
			center_text(ui, SLOT(UI_TEXT_FIELDS_ADDRESS, row), html, 2804, 805, y, row_h);
		} else {
			/* Page 41 builds an HTML paint swatch, not a plain caption. */
			const char* name = g_page == 41 && item.label && *item.label == '<' ? item.label :
			                   ol_caption(caption, item.label, columns.label_chars);
			html_c(html, "left", g_font[2], 39, name);
			center_text(ui, SLOT(UI_TEXT_FIELDS_ADDRESS, row), html, 2822, columns.label_width, y, row_h);
		}
		switch (item.type) {
		case 1:
			if (!item.value) {
				if (!g_olRowIcons) append(value, "Open");
				break;
			}
			if (item.page == 2) {
				/* A font row shows the font's own name when it has one and the raw
				   "$font<n>" tag otherwise (0x185e8-0x18648 / 0x18b34-0x18ba3). */
				unsigned index = (unsigned)*item.value - 7u;
				if (index < 24 && ((UINT32_C(0xffdfe1) >> index) & 1))
					append(value, ol_caption(caption, kFontNames[index], columns.value_chars));
				else
					layout_iapp(append(value, "$font"), *item.value);
			} else {
				layout_iapp(value, *item.value);
			}
			break;
		case 3: {
			int v = *item.value;
			uint32_t n = v < 0 ? -(uint32_t)v : (uint32_t)v, scale = 1;
			for (unsigned i = 0; i < item.flags; ++i) scale *= 10;
			char* p = value;
			if (v < 0) *p++ = '-';
			p = layout_uapp(p, n / scale);
			if (item.flags) {
				*p++ = '.';
				uint32_t rem = n % scale;
				while (scale > 1) {
					scale /= 10;
					*p++ = '0' + (rem / scale) % 10;
				}
				*p = 0;
			}
			break;
		}
		case 4: {
			char* p = append(value, ol_caption(caption, item.names[*item.value], columns.value_chars));
			p = append(p, "   ");
			p = layout_iapp(p, *item.value + 1);
			p = append(p, " <font color=\"");
			p = append(p, index == g_sel ? "#8090E0" : "#737373");
			p = append(p, "\">/</font> ");
			layout_iapp(p, item.max + 1);
			break;
		}
		case 5: append(value, ol_caption(caption, item.text, columns.value_chars)); break;
		/* Without row icons a toggle shows its state as text, so it stays readable. */
		case 2: if (!g_olRowIcons && item.value) append(value, *item.value ? "On" : "Off"); break;
		default: break;
		}
		if (*value) {
			const char* align = item.type == 3 ? "center" : "right";
			html_c(html, align, g_font[2], item.type == 5 ? 35 : 39, value);
			center_text(ui, SLOT(UI_VALUE_FIELDS_ADDRESS, row), html, columns.value_x,
			            columns.value_end - columns.value_x, y, row_h);
		}
	}
	visible(ui, SLOT(UI_TEXT_FIELDS_ADDRESS, row), valid);
	visible(ui, SLOT(UI_VALUE_FIELDS_ADDRESS, row), valid && *value);
	int widget = (int8_t)WIDGETS[row];
	if ((unsigned)widget >= 10) return;
	UiValue *bg = SLOT(UI_SLIDER_BACKGROUND_ADDRESS, widget), *bar = SLOT(UI_SLIDER_BAR_ADDRESS, widget);
	UiValue *fill = SLOT(UI_SLIDER_FILL_ADDRESS, widget), *knob = SLOT(UI_SLIDER_KNOB_ADDRESS, widget),
	        *inner = SLOT(UI_SLIDER_KNOB_INNER_ADDRESS, widget);
	int on = 0;
	if (valid && item.type == 2) {
		rect(ui, bg, 0x4a4a52, 3556, y + middle_y - 17.5, 35, 35, 1);
		rect(ui, bar, 0xffffff, 3563, y + middle_y - 10.5, 21, 21, 1);
		on = *item.value != 0;
	} else if (valid && item.type == 3) {
		int middle = (int)(y + middle_y),
		    length = (int)(((double)(*item.value - item.min) / (item.max - item.min)) * 270 + 0.5);
		int selected = index == g_sel, color = selected ? 0x1d7f : 0x2ec4;
		rect(ui, bg, 0x20202c, 3189, middle - 12, 276, 24, 1);
		rect(ui, bar, selected ? 0xededf0 : 0x5267aa, 3192, middle - 9, 270, 18, 1);
		if (length > 0 && fill->type) rect(ui, fill, color, 3192, middle - 9, length, 18, 1);
		if (knob->type && inner->type) {
			rect(ui, knob, 0, length + 3186, middle - 16, 12, 32, 1);
			rect(ui, inner, color, length + 3189, middle - 13, 6, 26, 1);
		}
		on = 1;
	}
	visible(ui, bg, valid && item.type == 3);
	visible(ui, bar, valid && on);
	if (fill->type) visible(ui, fill, valid && on && item.min < *item.value);
	if (knob->type && inner->type) {
		visible(ui, knob, valid && item.type == 3);
		visible(ui, inner, valid && item.type == 3);
	}
}
