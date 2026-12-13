#include "community_favorites_menu.h"
#include "fs_client.h"
#include "globals.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#define DIR "/data/leonida/xml/favorites"
#define MENU(name) community_favorites_menu_##name

int32_t g_page, g_sel, g_first, g_rev;
static bool blocked;
static unsigned posts;
static OlFsDone done;
static void* user;
static char path[512];
static unsigned offset, request_size;

void go(int32_t page, int32_t selection)
{
	assert(page == g_page && selection == 0);
	g_sel = g_first = selection;
}

bool ol_fs_busy(void) { return blocked || done; }

static bool post(const char* name, OlFsDone callback, void* arg)
{
	assert(!ol_fs_busy() && strlen(name) < sizeof path);
	strcpy(path, name);
	done = callback;
	user = arg;
	++posts;
	return true;
}

bool ol_fs_list(const char* name, OlFsDone cb, void* arg) { return post(name, cb, arg); }

bool ol_fs_read(const char* name, unsigned off, unsigned max, OlFsDone cb, void* arg)
{
	offset = off;
	request_size = max;
	return post(name, cb, arg);
}

bool ol_fs_write(const char* p, const unsigned char* data, unsigned len, unsigned off,
                 bool truncate, OlFsDone cb, void* arg)
{
	(void)p; (void)data; (void)len; (void)off; (void)truncate; (void)cb; (void)arg;
	abort(); /* Not a menu operation. */
}

static void reply(bool ok, const void* data, unsigned len, unsigned total)
{
	assert(done);
	OlFsDone cb = done;
	done = NULL;
	cb(&(OlFsResult){ok, ok ? NULL : "open", data, len, total}, user);
}

static MenuItem row(int index)
{
	static char label[191]; /* smallest get_item scratch buffer */
	MenuItem item;
	assert(MENU(item)(index, &item, label));
	return item;
}

static void status_is(const char* text)
{
	MenuItem item = row(1);
	assert(item.type == 5 && !item.action && !strcmp(item.label, "Status"));
	assert(!strcmp(item.text, text));
}

static void select_row(int index)
{
	MenuItem item = row(index);
	assert(item.type == 0);
	MENU(action)(item.action, item.arg);
}

static void browse(void)
{
	static const char names[] = "first.xml\0note.txt\0second.xml";
	assert(MENU(count)() == 2);
	status_is("Not listed");
	MENU(tick)();
	assert(posts == 0);
	g_page = COMMUNITY_FAVORITES_MENU_PAGE;
	blocked = true;
	MENU(tick)();
	status_is("Working...");
	assert(posts == 0);
	blocked = false;
	MENU(tick)();
	MENU(tick)();
	assert(posts == 1 && !strcmp(path, DIR));
	int revision = g_rev;
	reply(true, names, sizeof names, sizeof names);
	MENU(tick)();
	assert(g_rev > revision && MENU(count)() == 4);
	status_is("2 files");
	assert(!strcmp(row(2).label, "first.xml"));
	assert(!strcmp(row(3).label, "second.xml"));
	g_page = 19;
	MENU(tick)();
	g_page = COMMUNITY_FAVORITES_MENU_PAGE;
	MENU(tick)();
	assert(posts == 1);
	assert(!strcmp(row(0).label, "Reload folder"));
	select_row(0);
	MENU(tick)();
	assert(posts == 2 && !strcmp(path, DIR));
	assert(row(2).type == 5 && !row(2).action);
	reply(false, NULL, 0, 0);
	MENU(tick)();
	status_is("Folder listing failed");
	assert(MENU(count)() == 4 && row(2).type == 0);
	select_row(0);
	MENU(tick)();
	reply(true, NULL, 0, 0);
	MENU(tick)();
	status_is("No XML files");
	assert(MENU(count)() == 2);
}

static void read_file(void)
{
	static const char names[] = "A<&>.xml\0B.xml";
	static const char xml[] = "<Favorites name=\"A &amp; B\" author=\"&lt;Editor&gt;\">"
	                          "<Model hash=\"0xfedcba9876543210\"/><Model hash=\"1\"/></Favorites>";
	g_page = COMMUNITY_FAVORITES_MENU_PAGE;
	MENU(tick)();
	reply(true, names, sizeof names, sizeof names);
	MENU(tick)();
	assert(!strcmp(row(2).label, "A&lt;&amp;&gt;.xml"));
	g_sel = 2;
	g_first = 1;
	select_row(2);
	assert(g_sel == 0 && g_first == 0);
	status_is("Working...");
	MENU(tick)();
	assert(posts == 2 && offset == 0 && request_size && !strcmp(path, DIR "/A<&>.xml"));
	select_row(0); /* Cannot replace the in-flight read. */
	MENU(tick)();
	assert(posts == 2);
	reply(true, xml, sizeof xml - 1, sizeof xml - 1);
	MENU(tick)();
	status_is("Read OK (view only)");
	assert(row(2).type == 5 && !strcmp(row(2).label, "Name") && !strcmp(row(2).text, "A &amp; B"));
	assert(row(3).type == 5 && !strcmp(row(3).label, "Author") && !strcmp(row(3).text, "&lt;Editor&gt;"));
	MenuItem hash = row(4);
	assert(hash.type == 4 && !hash.action && !strcmp(hash.label, "Model hash"));
	assert(*hash.value == 0 && hash.min == 0 && hash.max == 1);
	assert(!strcmp(hash.names[0], "0xfedcba9876543210") && !strcmp(hash.names[1], "0x0000000000000001"));
	*hash.value = 1;
	assert(MENU(count)() == 7);
	select_row(6);
	MENU(tick)();
	assert(posts == 3 && !strcmp(path, DIR "/B.xml"));
	reply(true, "broken", 6, 6);
	MENU(tick)();
	status_is("Invalid Favorites XML");
	assert(MENU(count)() == 4 && row(2).type == 0);

	select_row(3);
	MENU(tick)();
	g_page = 19;
	int revision = g_rev;
	reply(false, NULL, 0, 0);
	MENU(tick)();
	assert(g_rev == revision);
	g_page = COMMUNITY_FAVORITES_MENU_PAGE;
	status_is("File read failed");

	select_row(3);
	MENU(tick)();
	reply(true, NULL, 0, 64 * 1024 + 1);
	MENU(tick)();
	status_is("XML file too large");

	select_row(3);
	MENU(tick)();
	reply(true, xml, sizeof xml - 1, sizeof xml - 1);
	MENU(tick)();
	assert(*row(4).value == 0);
}

int main(int argc, char** argv)
{
	assert(argc == 2);
	if (!strcmp(argv[1], "browse")) browse();
	else if (!strcmp(argv[1], "read")) read_file();
	else abort();
	return 0;
}
