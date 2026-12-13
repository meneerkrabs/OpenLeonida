/* Host-only delayed file service; callbacks borrow short-lived response bytes. */
#include "community_favorites_flow.h"
#include "fs_client.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define FLOW(name) community_favorites_flow_##name
#define DIR "/data/leonida/xml/favorites"

enum Op { NONE, LIST, READ, WRITE };
static enum Op op;
static bool blocked, refused;
static unsigned posts, offset, amount;
static char path[512];
static unsigned char bytes[COMMUNITY_FAVORITES_MAX_XML];
static OlFsDone done;
static void* user;

bool ol_fs_busy(void) { return blocked || done; }

static bool post(enum Op kind, const char* p, OlFsDone cb, void* arg)
{
	if (ol_fs_busy() || refused) return false;
	assert(strlen(p) < sizeof path);
	strcpy(path, p);
	op = kind; done = cb; user = arg; ++posts;
	return true;
}

bool ol_fs_list(const char* p, OlFsDone cb, void* arg) { return post(LIST, p, cb, arg); }

bool ol_fs_read(const char* p, unsigned off, unsigned max, OlFsDone cb, void* arg)
{
	if (!post(READ, p, cb, arg)) return false;
	offset = off; amount = max;
	return true;
}

bool ol_fs_write(const char* p, const unsigned char* data, unsigned len, unsigned off,
                 bool truncate, OlFsDone cb, void* arg)
{
	if (!post(WRITE, p, cb, arg)) return false;
	assert(truncate && off == 0 && len <= sizeof bytes);
	memcpy(bytes, data, len); amount = len;
	return true;
}

static void reply(bool ok, const void* data, unsigned len, unsigned total)
{
	static unsigned char borrowed[COMMUNITY_FAVORITES_MAX_XML];
	assert(done && len <= sizeof borrowed);
	if (data) memcpy(borrowed, data, len);
	OlFsResult r = {ok, ok ? NULL : "open", data ? borrowed : NULL, len, total};
	OlFsDone cb = done;
	done = NULL;
	unsigned before = posts;
	cb(&r, user);
	assert(posts == before); /* never submit from a callback */
	memset(borrowed, 0xa5, len);
}

static void listing(const char* payload, unsigned len)
{
	assert(op == LIST && !strcmp(path, DIR));
	reply(true, payload, len, len);
}

static void browse(void)
{
	static const char names[] = ".hide.xml\0../bad.xml\0A (2).xml\0B.xml\0bad\\path.xml\0note.txt";
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_IDLE);
	blocked = true;
	assert(FLOW(reload)());
	assert(!FLOW(reload)() && !FLOW(read)(0) && !FLOW(save)(NULL));
	for (unsigned i = 0; i < 3; ++i) FLOW(tick)();
	assert(posts == 0 && FLOW(status)() == COMMUNITY_FAVORITES_FLOW_BUSY);
	blocked = false;
	FLOW(tick)(); FLOW(tick)();
	assert(posts == 1);
	listing(names, sizeof names);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_LISTED);
	assert(FLOW(count)() == 2 && FLOW(omitted)() == 0);
	assert(!strcmp(FLOW(filename)(0), "A (2).xml"));
	assert(!strcmp(FLOW(filename)(1), "B.xml"));
	assert(!FLOW(filename)(2));
}

static void select_one(void)
{
	assert(FLOW(reload)()); FLOW(tick)();
	listing("A.xml", sizeof "A.xml");
}

static void read_selected(void)
{
	select_one();
	assert(!FLOW(read)(1) && FLOW(status)() == COMMUNITY_FAVORITES_FLOW_BAD_SELECTION);
	assert(FLOW(read)(0)); FLOW(tick)();
	assert(op == READ && offset == 0 && !strcmp(path, DIR "/A.xml"));
	static const char xml[] = "<Favorites><Model hash=\"0x1234567890123456\"/><Model hash=\"1\"/></Favorites>";
	memset(bytes, ' ', sizeof bytes);
	memcpy(bytes, xml, sizeof xml - 1);
	assert(amount && amount < sizeof bytes);
	unsigned pos = amount;
	reply(true, bytes, amount, sizeof bytes);
	blocked = true;
	unsigned before = posts;
	FLOW(tick)();
	assert(posts == before && !FLOW(loaded)());
	blocked = false;
	while (pos < sizeof bytes) {
		FLOW(tick)();
		assert(done && op == READ && offset == pos && amount);
		unsigned n = amount < sizeof bytes - pos ? amount : (unsigned)sizeof bytes - pos;
		reply(true, bytes + pos, n, sizeof bytes);
		pos += n;
	}
	const CommunityFavorites* f = FLOW(loaded)();
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_LOADED && f);
	assert(f->count == 2 && f->hashes[0] == UINT64_C(0x1234567890123456) && f->hashes[1] == 1);
	assert(!strcmp(f->name, "A.xml") && !f->author[0]);
}

static void failures(void)
{
	select_one();
	assert(FLOW(reload)()); FLOW(tick)();
	listing("Bad.xml", sizeof "Bad.xml" - 1);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_LIST_FAILED);
	assert(FLOW(count)() == 1 && !strcmp(FLOW(filename)(0), "A.xml"));
	assert(FLOW(read)(0)); FLOW(tick)();
	reply(false, NULL, 0, 0);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_READ_FAILED && !FLOW(loaded)());
	assert(FLOW(read)(0)); FLOW(tick)();
	reply(true, "x", 1, COMMUNITY_FAVORITES_MAX_XML + 1);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_TOO_LARGE);
	assert(FLOW(read)(0)); FLOW(tick)();
	reply(true, "bad", 3, 3);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_BAD_XML && !FLOW(loaded)());
	assert(FLOW(read)(0)); FLOW(tick)();
	reply(true, NULL, 0, 4);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_READ_FAILED);
	assert(FLOW(read)(0)); FLOW(tick)();
	reply(true, "x", 1, 4);
	FLOW(tick)(); assert(offset == 1);
	reply(true, "x", 1, 5);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_READ_FAILED);
	assert(FLOW(read)(0));
	refused = true; FLOW(tick)();
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_BUSY);
	refused = false; FLOW(tick)();
	assert(done && op == READ);
	reply(false, NULL, 0, 0);
	refused = true;
	assert(FLOW(reload)());
	for (unsigned i = 0; i < 32; ++i) FLOW(tick)();
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_LIST_FAILED);
}

static void save_roundtrip(void)
{
	static const char collisions[] = "Night_crew_by_Alex & Co.xml\0Night_crew_by_Alex _ Co (2).xml\0Night_crew_by_Alex _ Co.xml";
	CommunityFavorites f = {"Night/crew", "Alex & Co", COMMUNITY_FAVORITES_MAX_MODELS, {0}};
	for (unsigned i = 0; i < f.count; ++i) f.hashes[i] = UINT64_MAX - i;
	assert(FLOW(save)(&f));
	f.name[0] = 'Z'; f.hashes[0] = 0;
	FLOW(tick)(); listing(collisions, sizeof collisions);
	blocked = true;
	unsigned before = posts;
	FLOW(tick)();
	assert(posts == before && FLOW(status)() == COMMUNITY_FAVORITES_FLOW_BUSY);
	blocked = false;
	FLOW(tick)();
	assert(done && op == WRITE && !strcmp(path, DIR "/Night_crew_by_Alex _ Co (3).xml"));
	CommunityFavorites decoded;
	assert(community_favorites_parse((const char*)bytes, amount, &decoded));
	assert(decoded.count == f.count && decoded.hashes[0] == UINT64_MAX);
	assert(!strcmp(decoded.name, "Night/crew") && !strcmp(decoded.author, "Alex & Co"));
	reply(true, NULL, amount, amount);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_SAVED);
	assert(!strcmp(FLOW(saved_filename)(), "Night_crew_by_Alex _ Co (3).xml"));
}

static void save_failures(void)
{
	CommunityFavorites f = {"A", "B", 1, {1}};
	assert(!FLOW(save)(NULL) && FLOW(status)() == COMMUNITY_FAVORITES_FLOW_BAD_XML && !posts);
	assert(FLOW(save)(&f)); FLOW(tick)();
	reply(false, NULL, 0, 0);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_LIST_FAILED);
	assert(FLOW(save)(&f)); FLOW(tick)(); listing(NULL, 0);
	FLOW(tick)(); assert(op == WRITE);
	reply(false, NULL, 0, 0);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_WRITE_FAILED && !FLOW(saved_filename)());
	assert(FLOW(save)(&f)); FLOW(tick)(); listing(NULL, 0);
	FLOW(tick)(); assert(op == WRITE && amount > 1);
	reply(true, NULL, amount - 1, amount);
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_WRITE_FAILED);

	unsigned len = 0;
	for (unsigned i = 1; i <= COMMUNITY_FAVORITES_MAX_FILES + 1; ++i) {
		int n = i == 1 ? snprintf((char*)bytes + len, sizeof bytes - len, "A_by_B.xml") :
		                 snprintf((char*)bytes + len, sizeof bytes - len, "A_by_B (%u).xml", i);
		assert(n > 0 && (unsigned)n < sizeof bytes - len);
		len += (unsigned)n + 1;
	}
	assert(FLOW(reload)()); FLOW(tick)(); listing((const char*)bytes, len);
	assert(FLOW(count)() == COMMUNITY_FAVORITES_MAX_FILES && FLOW(omitted)() == 1);
	assert(!FLOW(filename)(COMMUNITY_FAVORITES_MAX_FILES));
	assert(FLOW(save)(&f)); FLOW(tick)(); listing((const char*)bytes, len);
	unsigned before = posts;
	FLOW(tick)();
	assert(FLOW(status)() == COMMUNITY_FAVORITES_FLOW_NO_FREE_NAME && posts == before);
}

int main(int argc, char** argv)
{
	assert(argc == 2);
	if (!strcmp(argv[1], "browse")) browse();
	else if (!strcmp(argv[1], "read")) read_selected();
	else if (!strcmp(argv[1], "failures")) failures();
	else if (!strcmp(argv[1], "save")) save_roundtrip();
	else if (!strcmp(argv[1], "save-failures")) save_failures();
	else assert(0);
	return 0;
}
