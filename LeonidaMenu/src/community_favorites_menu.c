#include "community_favorites_menu.h"
#include "community_favorites_flow.h"
#include "globals.h"
#include "pad.h"

#define FLOW(name) community_favorites_flow_##name
#define ST(name) COMMUNITY_FAVORITES_FLOW_##name

enum { RELOAD_ROW, STATUS_ROW, FILE_ROWS, DETAILS_ROWS = 3 };
static int32_t hash_index;
static char hashes[COMMUNITY_FAVORITES_MAX_MODELS][19]; /* 0x + 16 digits + NUL */
static const char* hash_names[COMMUNITY_FAVORITES_MAX_MODELS];
static CommunityFavoritesFlowStatus shown;

static void refresh_hashes(void)
{
	const CommunityFavorites* favorites = FLOW(loaded)();
	static const char digits[] = "0123456789abcdef";
	hash_index = 0;
	for (unsigned i = 0; i < favorites->count; ++i) {
		char* out = hashes[i];
		*out++ = '0';
		*out++ = 'x';
		for (int shift = 60; shift >= 0; shift -= 4) *out++ = digits[(favorites->hashes[i] >> shift) & 15u];
		*out = 0;
		hash_names[i] = hashes[i];
	}
}

static char* append(char* out, const char* text)
{
	while (*text) *out++ = *text++;
	*out = 0;
	return out;
}

static char* decimal(char* out, unsigned n)
{
	char digits[10];
	unsigned used = 0;
	do { digits[used++] = (char)('0' + n % 10); n /= 10; } while (n);
	while (used) *out++ = digits[--used];
	*out = 0;
	return out;
}

/* The HUD inserts these strings into HTML, not into a plain text field. */
static void display_text(char* out, const char* text)
{
	unsigned remaining = 190;
	while (*text) {
		const char* entity = *text == '&' ? "&amp;" : *text == '<' ? "&lt;" : *text == '>' ? "&gt;" : 0;
		unsigned bytes = *text == '&' ? 5 : entity ? 4 : 1;
		if (bytes > remaining) break;
		remaining -= bytes;
		if (entity) out = append(out, entity);
		else *out++ = *text;
		++text;
	}
	*out = 0;
}

static const char* status_text(char* label)
{
	switch (FLOW(status)()) {
	case ST(IDLE): return "Not listed";
	case ST(BUSY): return "Working...";
	case ST(LISTED): {
		unsigned count = FLOW(count)(), omitted = FLOW(omitted)();
		if (!count) return "No XML files";
		char* out = append(decimal(label, count), count == 1 ? " file" : " files");
		if (omitted) append(decimal(append(out, " (+"), omitted), " omitted)");
		return label;
	}
	case ST(LOADED): return "Read OK (view only)";
	case ST(BAD_SELECTION): return "File selection unavailable";
	case ST(BAD_XML): return "Invalid Favorites XML";
	case ST(TOO_LARGE): return "XML file too large";
	case ST(READ_FAILED): return "File read failed";
	case ST(LIST_FAILED): return "Folder listing failed";
	default: return "Unavailable";
	}
}

static const CommunityFavorites* viewed_favorites(void)
{
	return shown == ST(LOADED) ? FLOW(loaded)() : 0;
}

int community_favorites_menu_count(void)
{
	return FILE_ROWS + (viewed_favorites() ? DETAILS_ROWS : 0) + (int)FLOW(count)();
}

static const MenuItem kFavoriteCommands[] __attribute__((used)) = {
	{.type = 0, .action = COMMUNITY_FAVORITES_MENU_RELOAD, .label = "Reload folder"},
};

int community_favorites_menu_item(int row, MenuItem* item, char* label)
{
	if (row < 0 || row >= community_favorites_menu_count()) return 0;
	const CommunityFavorites* favorites = viewed_favorites();
	if (row == RELOAD_ROW) {
		*item = kFavoriteCommands[0];
	} else if (row == STATUS_ROW) {
		*item = (MenuItem){.type = 5, .label = "Status", .text = status_text(label)};
	} else if (favorites && row < FILE_ROWS + DETAILS_ROWS) {
		switch (row - FILE_ROWS) {
		case 0:
			display_text(label, favorites->name);
			*item = (MenuItem){.type = 5, .label = "Name", .text = label};
			break;
		case 1:
			display_text(label, favorites->author[0] ? favorites->author : "(not set)");
			*item = (MenuItem){.type = 5, .label = "Author", .text = label};
			break;
		default:
			*item = (MenuItem){.type = 4, .label = "Model hash", .value = &hash_index,
			                   .max = (int)favorites->count - 1, .names = hash_names};
			break;
		}
	} else {
		int index = row - FILE_ROWS - (favorites ? DETAILS_ROWS : 0);
		display_text(label, FLOW(filename)((unsigned)index));
		*item = FLOW(status)() == ST(BUSY) ? (MenuItem){.type = 5, .label = label, .text = ""} :
		        (MenuItem){.type = 0, .action = COMMUNITY_FAVORITES_MENU_READ, .arg = index, .label = label};
	}
	return 1;
}

/* Observe changes after delivery as well as after posting (the flow may reject a post). */
static void sync_view(void)
{
	CommunityFavoritesFlowStatus now = FLOW(status)();
	if (now == shown) return;
	if (now == ST(LOADED)) refresh_hashes();
	shown = now;
	if (g_page == COMMUNITY_FAVORITES_MENU_PAGE) {
		go(g_page, RELOAD_ROW); /* keep status visible when the row layout changes */
		++g_rev;
	}
}

void community_favorites_menu_action(unsigned action, int index)
{
	if (g_page != COMMUNITY_FAVORITES_MENU_PAGE) return;
	switch (action) {
	case COMMUNITY_FAVORITES_MENU_RELOAD: FLOW(reload)(); break;
	case COMMUNITY_FAVORITES_MENU_READ: FLOW(read)((unsigned)index); break;
	default: return;
	}
	sync_view();
}

void community_favorites_menu_tick(void)
{
	if (g_page == COMMUNITY_FAVORITES_MENU_PAGE && FLOW(status)() == ST(IDLE)) FLOW(reload)();
	FLOW(tick)();
	sync_view();
}
