#include "community_presets_menu.h"
#include "community_garage.h"
#include "community_outfit.h"
#include "fs_client.h"
#include "globals.h"
#include "pad.h"
#include "rpc_box.h"
extern void *malloc(unsigned long);

#define MAX_FILES 200u
#define FILENAME_CAP 256u
#define FRAME_PAYLOAD (OL_FS_CAP - 256u)
#define POST_ATTEMPTS 8u

enum { RELOAD_ROW, STATUS_ROW, FILE_ROWS, DETAILS_ROWS = 5 };
typedef enum {
	IDLE, BUSY, LISTED, LOADED, BAD_SELECTION, UNSUPPORTED, TOO_LARGE, LIST_FAILED, READ_FAILED
} Status;

typedef struct {
	int page;
	const char* folder;
	Status status, shown;
	bool reading, has_extra;
	unsigned count, omitted, selected, records;
	unsigned short rows[MAX_FILES];
	char* names;
	unsigned capacity;
	bool list_only;
	char name[COMMUNITY_OUTFIT_LABEL_CAP], author[COMMUNITY_OUTFIT_LABEL_CAP];
	uint64_t model;
	uint32_t extra;
} Browser;

/* The canonical folders are documented in the v0.6 XML_COMMUNITY.md. */
static char garage_names[OL_FS_CAP], outfit_names[OL_FS_CAP];
/* Keep the two optional read-only lists bounded, including in the shop build. */
static char map_names[2048], vehicle_names[2048];
static Browser browsers[] = {
	{.page = COMMUNITY_GARAGE_MENU_PAGE, .folder = "/data/leonida/xml/garage",
	 .names = garage_names, .capacity = sizeof garage_names},
	{.page = COMMUNITY_OUTFIT_MENU_PAGE, .folder = "/data/leonida/xml/outfits",
	 .names = outfit_names, .capacity = sizeof outfit_names},
	{.page = COMMUNITY_MAP_INDEX_PAGE, .folder = "/data/leonida/xml/maps", .list_only = true,
	 .names = map_names, .capacity = sizeof map_names},
	{.page = COMMUNITY_VEHICLE_INDEX_PAGE, .folder = "/data/leonida/xml/vehicles", .list_only = true,
	 .names = vehicle_names, .capacity = sizeof vehicle_names},
};

/* Only one operation owns the shared file client / XML workspace at a time.
 * A queued operation continues if the player leaves its page. */
static Browser* active;
static bool waiting;
static unsigned refusals, used, total, requested;
_Static_assert(COMMUNITY_GARAGE_XML_MAX == COMMUNITY_OUTFIT_XML_MAX, "shared XML cap");
_Static_assert(COMMUNITY_GARAGE_LABEL_CAP == COMMUNITY_OUTFIT_LABEL_CAP, "shared label cap");
static char *xml;
static char *xml_buf(void) { if (!xml) xml = (char *)malloc(COMMUNITY_OUTFIT_XML_MAX); return xml; }
static char path[sizeof "/data/leonida/xml/outfits/" + FILENAME_CAP];

static Browser* for_page(int page)
{
	for (unsigned i = 0; i < sizeof browsers / sizeof *browsers; ++i)
		if (browsers[i].page == page) return &browsers[i];
	return 0;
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
	unsigned used_digits = 0;
	do { digits[used_digits++] = (char)('0' + n % 10); n /= 10; } while (n);
	while (used_digits) *out++ = digits[--used_digits];
	*out = 0;
	return out;
}

static void hex(char* out, uint64_t n, unsigned digits)
{
	out = append(out, "0x");
	while (digits--) *out++ = "0123456789abcdef"[(n >> (4u * digits)) & 15u];
	*out = 0;
}

/* Names and filenames become HUD HTML, never markup. The codec's short
 * UTF-8 labels fit; printable ASCII filenames may need truncation. */
static void display_text(char* out, const char* text)
{
	unsigned remaining = 190;
	while (*text) {
		const char* entity = *text == '&' ? "&amp;" : *text == '<' ? "&lt;" :
		                     *text == '>' ? "&gt;" : *text == '"' ? "&quot;" : 0;
		unsigned bytes = *text == '"' ? 6 : *text == '&' ? 5 : entity ? 4 : 1;
		if (bytes > remaining) break;
		remaining -= bytes;
		if (entity) out = append(out, entity);
		else *out++ = (unsigned char)*text < ' ' ? ' ' : *text;
		++text;
	}
	*out = 0;
}

static const char* filename(const Browser* b, unsigned index)
{
	return b->names + b->rows[index];
}

static bool eligible(const unsigned char* name, unsigned len)
{
	if (len < 5 || len >= FILENAME_CAP || name[0] == '.' ||
	    name[len - 4] != '.' || name[len - 3] != 'x' || name[len - 2] != 'm' || name[len - 1] != 'l') return false;
	for (unsigned i = 0; i < len; ++i)
		if (name[i] < ' ' || name[i] > '~' || name[i] == '/' || name[i] == '\\') return false;
	return true;
}

static bool valid_listing(const OlFsResult* r)
{
	if (!r->ok || r->total != r->len || r->len > OL_FS_CAP || (r->len && !r->data)) return false;
	/* Do not invalidate the last listing on a malformed frame. */
	bool at_start = true;
	for (unsigned i = 0; i < r->len; ++i) {
		if (!r->data[i] && at_start) return false;
		at_start = r->data[i] == 0;
	}
	return at_start;
}

static void finish(Browser* b, Status status)
{
	b->status = status;
	active = 0;
}

static void listed(const OlFsResult* r, void* user)
{
	Browser* b = user;
	waiting = false;
	if (!valid_listing(r)) { finish(b, LIST_FAILED); return; }
	b->count = b->omitted = 0;
	unsigned bytes = 0;
	for (unsigned start = 0; start < r->len;) {
		unsigned end = start;
		while (r->data[end]) ++end;
		if (eligible(r->data + start, end - start)) {
			if (b->count < MAX_FILES && end - start + 1 <= b->capacity - bytes) {
				b->rows[b->count++] = (unsigned short)bytes;
				for (unsigned i = start; i <= end; ++i) b->names[bytes++] = (char)r->data[i];
			} else ++b->omitted;
		}
		start = end + 1;
	}
	finish(b, LISTED);
}

static bool summarize(Browser* b)
{
	if (b->page == COMMUNITY_GARAGE_MENU_PAGE) {
		CommunityGarage preset;
		if (!community_garage_parse(xml_buf(), used, &preset)) return false;
		append(b->name, preset.name);
		append(b->author, preset.author);
		b->model = preset.model;
		b->records = (unsigned)preset.part_count;
		b->extra = preset.neon;
		return true;
	}
	CommunityOutfit preset;
	if (!community_outfit_parse(xml_buf(), used, &preset)) return false;
	append(b->name, preset.name);
	append(b->author, preset.author);
	b->model = preset.model;
	b->records = (unsigned)preset.item_count;
	b->has_extra = preset.has_base;
	b->extra = preset.base;
	return true;
}

static void read_done(const OlFsResult* r, void* user)
{
	Browser* b = user;
	waiting = false;
	if (!r->ok) { finish(b, READ_FAILED); return; }
	if (!xml_buf() || r->total > COMMUNITY_OUTFIT_XML_MAX) { finish(b, TOO_LARGE); return; }
	if ((used && total != r->total) || used > r->total || r->len > requested ||
	    r->len > r->total - used || (r->len ? !r->data : used != r->total)) {
		finish(b, READ_FAILED);
		return;
	}
	total = r->total;
	for (unsigned i = 0; i < r->len; ++i) xml_buf()[used + i] = (char)r->data[i];
	used += r->len;
	if (used == total) finish(b, summarize(b) ? LOADED : UNSUPPORTED);
}

static const char* status_text(const Browser* b, char* label)
{
	switch (b->status) {
	case IDLE: return "Not listed";
	case BUSY: return "Working...";
	case LISTED: {
		if (!b->count) return "No XML files";
		char* out = append(decimal(label, b->count), b->count == 1 ? " file" : " files");
		if (b->omitted) append(decimal(append(out, " (+"), b->omitted), " omitted)");
		return label;
	}
	case LOADED: return "Read OK (view only)";
	case BAD_SELECTION: return "File selection unavailable";
	case UNSUPPORTED: return b->page == COMMUNITY_GARAGE_MENU_PAGE ?
		"Invalid or unsupported Garage XML" : "Invalid or unsupported Outfit XML";
	case TOO_LARGE: return "XML file too large";
	case LIST_FAILED: return "Folder listing failed";
	case READ_FAILED: return "File read failed";
	}
	return "Unavailable";
}

static unsigned details(const Browser* b) { return b->shown == LOADED ? DETAILS_ROWS : 0; }

int community_presets_menu_count(int page)
{
	const Browser* b = for_page(page);
	return b ? FILE_ROWS + (int)(details(b) + b->count) : 0;
}

static MenuItem detail(const Browser* b, int index, char* label)
{
	switch (index) {
	case 0:
		display_text(label, b->name[0] ? b->name : filename(b, b->selected));
		return (MenuItem){.type = 5, .label = "Name", .text = label};
	case 1:
		display_text(label, b->author[0] ? b->author : "(not set)");
		return (MenuItem){.type = 5, .label = "Author", .text = label};
	case 2:
		hex(label, b->model, 16);
		return (MenuItem){.type = 5, .label = "Model hash", .text = label};
	case 3:
		decimal(label, b->records);
		return (MenuItem){.type = 5, .label = b->page == COMMUNITY_GARAGE_MENU_PAGE ? "Part records" : "Item records", .text = label};
	default:
		if (b->page == COMMUNITY_GARAGE_MENU_PAGE) {
			static const char* const neon[] = {"Off", "Red", "Green", "Blue", "Pink", "Purple", "White", "Cyan", "Yellow", "Orange", "Rainbow"};
			return (MenuItem){.type = 5, .label = "Neon", .text = neon[b->extra]};
		}
		if (b->has_extra) hex(label, b->extra, 8);
		return (MenuItem){.type = 5, .label = "Base outfit hash", .text = b->has_extra ? label : "(not set)"};
	}
}

static const MenuItem kPresetCommands[] __attribute__((used)) = {
	{.type = 0, .action = COMMUNITY_PRESETS_MENU_RELOAD, .label = "Reload folder"},
};

int community_presets_menu_item(int page, int row, MenuItem* item, char* label)
{
	const Browser* b = for_page(page);
	if (!b || row < 0 || row >= FILE_ROWS + (int)(details(b) + b->count)) return 0;
	if (row == RELOAD_ROW) {
		*item = kPresetCommands[0];
	} else if (row == STATUS_ROW) {
		*item = (MenuItem){.type = 5, .label = "Status", .text = status_text(b, label)};
	} else if (row < FILE_ROWS + (int)details(b)) {
		*item = detail(b, row - FILE_ROWS, label);
	} else {
		int index = row - FILE_ROWS - (int)details(b);
		display_text(label, filename(b, (unsigned)index));
		*item = b->list_only ? (MenuItem){.type = MENU_ITEM_BROWSE, .label = label} :
		        b->status == BUSY ? (MenuItem){.type = 5, .label = label, .text = ""} :
		        (MenuItem){.type = 0, .action = COMMUNITY_PRESETS_MENU_READ, .arg = index, .label = label};
	}
	return 1;
}

static void sync_view(Browser* b)
{
	if (b->shown == b->status) return;
	b->shown = b->status;
	if (g_page == b->page) {
		go(b->page, RELOAD_ROW); /* Keep status in view when details appear or disappear. */
		++g_rev;
	}
}

bool community_presets_menu_reload(int page)
{
	Browser* b = for_page(page);
	if (!b || b->status == BUSY) return false;
	b->reading = false;
	b->status = BUSY;
	sync_view(b);
	return true;
}

void community_presets_menu_action(unsigned action, int index)
{
	if (action == COMMUNITY_PRESETS_MENU_RELOAD) {
		(void)community_presets_menu_reload(g_page);
		return;
	}
	Browser* b = for_page(g_page);
	if (!b || b->list_only || b->status == BUSY) return;
	if (action == COMMUNITY_PRESETS_MENU_READ) {
		if (index < 0 || (unsigned)index >= b->count) b->status = BAD_SELECTION;
		else {
			b->selected = (unsigned)index;
			b->reading = true;
			b->status = BUSY;
		}
	}
	sync_view(b);
}

void community_presets_menu_tick(void)
{
	Browser* visible = for_page(g_page);
	if (visible && visible->status == IDLE) community_presets_menu_action(COMMUNITY_PRESETS_MENU_RELOAD, 0);
	for (unsigned i = 0; i < sizeof browsers / sizeof *browsers; ++i) sync_view(&browsers[i]);
	if (waiting || ol_fs_busy()) return;
	if (!active) {
		for (unsigned i = 0; i < sizeof browsers / sizeof *browsers; ++i)
			if (browsers[i].status == BUSY) { active = &browsers[i]; break; }
		if (!active) return;
		used = total = refusals = 0;
		if (active->reading) append(append(append(path, active->folder), "/"), filename(active, active->selected));
	}
	if (active->reading) {
		requested = FRAME_PAYLOAD;
		if (used && total - used < requested) requested = total - used;
		waiting = ol_fs_read(path, used, requested, read_done, active);
	} else waiting = ol_fs_list(active->folder, listed, active);
	if (waiting) refusals = 0;
	else if (++refusals == POST_ATTEMPTS) {
		Browser* failed = active;
		finish(failed, failed->reading ? READ_FAILED : LIST_FAILED);
		sync_view(failed);
	}
}
