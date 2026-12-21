#include "community_favorites_flow.h"
#include "fs_client.h"
#include "rpc_box.h"
extern void *malloc(unsigned long);

#define ST(name) COMMUNITY_FAVORITES_FLOW_##name
#define FRAME_PAYLOAD (OL_FS_CAP - 256u) /* reserve room for the header */
#define SUBMIT_ATTEMPTS 8u
#define SAVE_NAME_ATTEMPTS (COMMUNITY_FAVORITES_MAX_FILES + 1u)

static enum { RELOAD, READ, SAVE_LIST, WRITE } phase;
static CommunityFavoritesFlowStatus status;
static bool waiting;
static unsigned refusals;
static char names[OL_FS_CAP];
static unsigned short rows[COMMUNITY_FAVORITES_MAX_FILES];
static unsigned count, omitted;
static char path[sizeof COMMUNITY_FAVORITES_FOLDER + COMMUNITY_FAVORITES_FILENAME_CAP];
static char *xml;
static char *xml_buf(void) { if (!xml) xml = (char *)malloc(COMMUNITY_FAVORITES_MAX_XML); return xml; }
static unsigned xml_used, xml_total, requested;
static CommunityFavorites loaded;
static char save_name[COMMUNITY_FAVORITES_FILENAME_CAP];
static unsigned stem_len;

static bool queue(void)
{
	refusals = 0;
	status = ST(BUSY);
	return true;
}

static bool eligible(const unsigned char* name, unsigned len)
{
	if (len < 5 || len >= COMMUNITY_FAVORITES_FILENAME_CAP || name[0] == '.' ||
	    name[len - 4] != '.' || name[len - 3] != 'x' || name[len - 2] != 'm' || name[len - 1] != 'l') return false;
	for (unsigned i = 0; i < len; ++i)
		if (name[i] < ' ' || name[i] > '~' || name[i] == '/' || name[i] == '\\') return false;
	return true;
}

static bool valid_listing(const OlFsResult* r)
{
	if (!r->ok || r->total != r->len || r->len > sizeof names || (r->len && !r->data)) return false;
	/* Verify complete, nonempty entries before updating a visible snapshot. */
	bool at_start = true;
	for (unsigned i = 0; i < r->len; ++i) {
		if (!r->data[i] && at_start) return false;
		at_start = r->data[i] == 0;
	}
	return at_start;
}

static void listed(const OlFsResult* r, void* user)
{
	(void)user;
	waiting = false;
	if (!valid_listing(r)) { status = ST(LIST_FAILED); return; }
	count = omitted = 0;
	for (unsigned i = 0; i < r->len; ++i) names[i] = (char)r->data[i];
	for (unsigned start = 0; start < r->len;) {
		unsigned end = start;
		while (names[end]) ++end;
		if (eligible(r->data + start, end - start)) {
			if (count < COMMUNITY_FAVORITES_MAX_FILES) rows[count++] = (unsigned short)start;
			else ++omitted;
		}
		start = end + 1;
	}
	status = ST(LISTED);
}

bool community_favorites_flow_reload(void)
{
	if (status == ST(BUSY)) return false;
	phase = RELOAD;
	return queue();
}

static void set_path(const char* filename)
{
	static const char prefix[] = COMMUNITY_FAVORITES_FOLDER "/";
	for (unsigned i = 0; i < sizeof prefix - 1; ++i) path[i] = prefix[i];
	for (unsigned i = 0;; ++i) {
		path[sizeof prefix - 1 + i] = filename[i];
		if (!filename[i]) break;
	}
}

bool community_favorites_flow_read(unsigned index)
{
	if (status == ST(BUSY)) return false;
	const char* filename = community_favorites_flow_filename(index);
	if (!filename) { status = ST(BAD_SELECTION); return false; }
	set_path(filename);
	xml_total = xml_used = 0;
	phase = READ;
	return queue();
}

static void read_done(const OlFsResult* r, void* user)
{
	(void)user;
	waiting = false;
	if (!r->ok) { status = ST(READ_FAILED); return; }
	if (!xml_buf() || r->total > COMMUNITY_FAVORITES_MAX_XML) { status = ST(TOO_LARGE); return; }
	if ((xml_used && xml_total != r->total) || xml_used > r->total ||
	    r->len > requested || r->len > r->total - xml_used ||
	    (r->len ? !r->data : xml_used != r->total)) { status = ST(READ_FAILED); return; }
	xml_total = r->total;
	for (unsigned i = 0; i < r->len; ++i) xml_buf()[xml_used + i] = (char)r->data[i];
	xml_used += r->len;
	if (xml_used != xml_total) return;
	if (!community_favorites_parse(xml_buf(), xml_used, &loaded)) { status = ST(BAD_XML); return; }
	if (!loaded.name[0]) {
		const char* filename = path + sizeof COMMUNITY_FAVORITES_FOLDER;
		unsigned i = 0;
		for (; i + 1 < sizeof loaded.name && filename[i]; ++i) loaded.name[i] = filename[i];
		loaded.name[i] = 0;
	}
	status = ST(LOADED);
}

static char* append(char* dest, const char* text)
{
	while (*text) *dest++ = *text++;
	*dest = 0;
	return dest;
}

/* The codec has already validated NUL termination and the 31-byte label cap. */
static char* append_slug(char* dest, const char* label)
{
	for (; *label; ++label) {
		unsigned char c = (unsigned char)*label;
		bool keep = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
		            (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_';
		*dest++ = keep ? (char)c : '_';
	}
	*dest = 0;
	return dest;
}

bool community_favorites_flow_save(const CommunityFavorites* favorites)
{
	if (status == ST(BUSY)) return false;
	xml_used = (unsigned)community_favorites_write(favorites, xml_buf(), FRAME_PAYLOAD);
	if (!xml_used) { status = ST(BAD_XML); return false; }
	char* end = favorites->name[0] ? append_slug(save_name, favorites->name) : append(save_name, "favorites");
	if (favorites->author[0]) end = append_slug(append(end, "_by_"), favorites->author);
	stem_len = (unsigned)(end - save_name);
	phase = SAVE_LIST;
	return queue();
}

/* Match only names this save could generate: stem.xml, stem (2).xml, etc. */
static unsigned candidate_number(const unsigned char* name, unsigned len)
{
	if (len < stem_len + 4 || name[len - 4] != '.' || name[len - 3] != 'x' ||
	    name[len - 2] != 'm' || name[len - 1] != 'l') return 0;
	for (unsigned i = 0; i < stem_len; ++i)
		if (name[i] != (unsigned char)save_name[i]) return 0;
	unsigned end = len - 4;
	if (end == stem_len) return 1;
	if (end < stem_len + 4 || name[stem_len] != ' ' || name[stem_len + 1] != '(' ||
	    name[stem_len + 2] == '0' || name[end - 1] != ')') return 0;
	unsigned n = 0;
	for (unsigned i = stem_len + 2; i < end - 1; ++i) {
		if (name[i] < '0' || name[i] > '9') return 0;
		n = n * 10 + (unsigned)(name[i] - '0');
		if (n > SAVE_NAME_ATTEMPTS) return 0;
	}
	return n > 1 ? n : 0;
}

static void save_listed(const OlFsResult* r, void* user)
{
	(void)user;
	waiting = false;
	if (!valid_listing(r)) { status = ST(LIST_FAILED); return; }
	bool occupied[SAVE_NAME_ATTEMPTS + 1];
	for (unsigned i = 0; i <= SAVE_NAME_ATTEMPTS; ++i) occupied[i] = false;
	for (unsigned start = 0; start < r->len;) {
		unsigned end = start;
		while (r->data[end]) ++end;
		occupied[candidate_number(r->data + start, end - start)] = true;
		start = end + 1;
	}
	unsigned n = 1;
	while (n <= SAVE_NAME_ATTEMPTS && occupied[n]) ++n;
	if (n > SAVE_NAME_ATTEMPTS) { status = ST(NO_FREE_NAME); return; }
	char* end = save_name + stem_len;
	if (n != 1) {
		*end++ = ' '; *end++ = '(';
		char digits[10];
		unsigned used = 0;
		do { digits[used++] = (char)('0' + n % 10); n /= 10; } while (n);
		while (used) *end++ = digits[--used];
		*end++ = ')';
	}
	append(end, ".xml");
	set_path(save_name);
	phase = WRITE;
}

static void written(const OlFsResult* r, void* user)
{
	(void)user;
	waiting = false;
	status = r->ok && r->len == xml_used && r->total == xml_used ? ST(SAVED) : ST(WRITE_FAILED);
}

void community_favorites_flow_tick(void)
{
	if (status != ST(BUSY) || waiting || ol_fs_busy()) return;
	CommunityFavoritesFlowStatus failure = ST(LIST_FAILED);
	switch (phase) {
	case RELOAD:
		waiting = ol_fs_list(COMMUNITY_FAVORITES_FOLDER, listed, 0);
		break;
	case SAVE_LIST:
		waiting = ol_fs_list(COMMUNITY_FAVORITES_FOLDER, save_listed, 0);
		break;
	case READ:
		requested = FRAME_PAYLOAD;
		if (xml_used && xml_total - xml_used < requested) requested = xml_total - xml_used;
		waiting = ol_fs_read(path, xml_used, requested, read_done, 0);
		failure = ST(READ_FAILED);
		break;
	case WRITE:
		waiting = ol_fs_write(path, (const unsigned char*)xml_buf(), xml_used, 0, true, written, 0);
		failure = ST(WRITE_FAILED);
		break;
	}
	/* A text frame can occupy the mailbox without ol_fs_busy() reporting it. */
	if (waiting) refusals = 0;
	else if (!ol_fs_busy() && ++refusals == SUBMIT_ATTEMPTS) status = failure;
}

CommunityFavoritesFlowStatus community_favorites_flow_status(void) { return status; }
unsigned community_favorites_flow_count(void) { return count; }
unsigned community_favorites_flow_omitted(void) { return omitted; }
const char* community_favorites_flow_filename(unsigned index) { return index < count ? names + rows[index] : 0; }
const CommunityFavorites* community_favorites_flow_loaded(void) { return status == ST(LOADED) ? &loaded : 0; }
const char* community_favorites_flow_saved_filename(void) { return status == ST(SAVED) ? save_name : 0; }
