#include "community_presets_menu.h"
#include "fs_client.h"
#include "globals.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define GARAGE_DIR "/data/leonida/xml/garage"
#define DIR "/data/leonida/xml/outfits"
#define MENU(name) community_presets_menu_##name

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
	assert(MENU(item)(g_page, index, &item, label));
	return item;
}

static void status_is(const char* text)
{
	MenuItem item = row(1);
	assert(item.type == 5 && !item.action && !strcmp(item.label, "Status"));
	if (strcmp(item.text, text)) fprintf(stderr, "row %s: expected %s, got %s\n", item.label, text, item.text);
	assert(!strcmp(item.text, text));
}

static void select_row(int index)
{
	MenuItem item = row(index);
	assert(item.type == 0);
	MENU(action)(item.action, item.arg);
}

static void expect_info(int index, const char* label, const char* text)
{
	MenuItem item = row(index);
	assert(item.type == 5 && !item.action && !strcmp(item.label, label));
	if (strcmp(item.text, text)) fprintf(stderr, "row %s: expected %s, got %s\n", item.label, text, item.text);
	assert(!strcmp(item.text, text));
}

static void outfit(void)
{
	static const char names[] = "A<&>.xml\0note.txt\0.hidden.xml\0../bad.xml\0B.xml";
	static const char xml[] = "<Outfit version=\"1\" model=\"0x3907B800D6180FB1\" "
	                          "name=\"Beach &amp; day\" author=\"&lt;Editor>\" base=\"0x1A2B3C4D\">"
	                          "<Item hash=\"0x12345678\"/><Item hash=\"0xF0F10000\"/></Outfit>";
	MENU(tick)();
	assert(posts == 0);
	g_page = COMMUNITY_OUTFIT_MENU_PAGE;
	assert(MENU(count)(g_page) == 2);
	status_is("Not listed");
	blocked = true;
	MENU(tick)();
	status_is("Working...");
	assert(posts == 0);
	blocked = false;
	MENU(tick)();
	MENU(tick)();
	assert(posts == 1 && !strcmp(path, DIR));
	reply(true, names, sizeof names, sizeof names);
	MENU(tick)();
	status_is("2 files");
	assert(MENU(count)(g_page) == 4);
	assert(!strcmp(row(2).label, "A&lt;&amp;&gt;.xml"));
	assert(!strcmp(row(3).label, "B.xml"));
	select_row(2);
	MENU(tick)();
	assert(posts == 2 && offset == 0 && request_size && !strcmp(path, DIR "/A<&>.xml"));
	assert(row(2).type == 5 && !row(2).action);
	reply(true, xml, sizeof xml - 1, sizeof xml - 1);
	MENU(tick)();
	status_is("Read OK (view only)");
	expect_info(2, "Name", "Beach &amp; day");
	expect_info(3, "Author", "&lt;Editor&gt;");
	expect_info(4, "Model hash", "0x3907b800d6180fb1");
	expect_info(5, "Item records", "2");
	expect_info(6, "Base outfit hash", "0x1a2b3c4d");
	assert(MENU(count)(g_page) == 9);
	select_row(0);
	MENU(tick)();
	assert(posts == 3 && !strcmp(path, DIR));
	reply(false, NULL, 0, 0);
	MENU(tick)();
	status_is("Folder listing failed");
	assert(MENU(count)(g_page) == 4 && row(2).type == 0);
	select_row(0);
	MENU(tick)();
	reply(true, NULL, 0, 0);
	MENU(tick)();
	status_is("No XML files");
	assert(MENU(count)(g_page) == 2);
}

static void garage(void)
{
	static const char names[] = "Komodo GT.xml\0outfit.xml\0build.xml";
	static const char outfit_names[] = "separate.xml";
	static const char xml[] = "<Vehicle version=\"1\" model=\"0x1122334455667788\" neon=\"2\">"
	                          "<Part hash=\"0x12345678\"/><Part hash=\"0xFEECF001\"/></Vehicle>";
	static const char wrong[] = "<Outfit version=\"1\" model=\"1\"/>";
	/* A build must not be accepted even if it also has a normal model attribute. */
	static const char build[] = "<Vehicle version=\"1\" model=\"1\"><SpoonerAttachments/></Vehicle>";
	g_page = COMMUNITY_GARAGE_MENU_PAGE;
	assert(MENU(count)(g_page) == 2);
	MENU(tick)();
	assert(posts == 1 && !strcmp(path, GARAGE_DIR));
	g_page = COMMUNITY_OUTFIT_MENU_PAGE;
	MENU(tick)();
	status_is("Working...");
	assert(posts == 1);
	int revision = g_rev;
	reply(true, names, sizeof names, sizeof names);
	MENU(tick)();
	assert(g_rev == revision && posts == 2 && !strcmp(path, DIR));
	reply(true, outfit_names, sizeof outfit_names, sizeof outfit_names);
	MENU(tick)();
	status_is("1 file");
	assert(!strcmp(row(2).label, "separate.xml"));

	g_page = COMMUNITY_GARAGE_MENU_PAGE;
	status_is("3 files");
	select_row(2);
	MENU(tick)();
	assert(offset == 0 && !strcmp(path, GARAGE_DIR "/Komodo GT.xml"));
	reply(true, xml, sizeof xml - 1, sizeof xml - 1);
	MENU(tick)();
	status_is("Read OK (view only)");
	expect_info(2, "Name", "Komodo GT.xml");
	expect_info(3, "Author", "(not set)");
	expect_info(4, "Model hash", "0x1122334455667788");
	expect_info(5, "Part records", "2");
	expect_info(6, "Neon", "Green");
	select_row(8);
	MENU(tick)();
	assert(!strcmp(path, GARAGE_DIR "/outfit.xml"));
	reply(true, wrong, sizeof wrong - 1, sizeof wrong - 1);
	MENU(tick)();
	status_is("Invalid or unsupported Garage XML");
	assert(MENU(count)(g_page) == 5);
	select_row(4);
	MENU(tick)();
	reply(true, build, sizeof build - 1, sizeof build - 1);
	MENU(tick)();
	status_is("Invalid or unsupported Garage XML");
	assert(MENU(count)(g_page) == 5);
}

static void bounds(void)
{
	static char names[201 * 9];
	static char exact_xml[64 * 1024];
	for (unsigned i = 0; i < 201; ++i)
		assert(snprintf(names + 9 * i, 9, "P%03u.xml", i) == 8);
	g_page = COMMUNITY_OUTFIT_MENU_PAGE;
	MENU(tick)();
	reply(true, names, sizeof names, sizeof names);
	MENU(tick)();
	status_is("200 files (+1 omitted)");
	assert(MENU(count)(g_page) == 202 && !strcmp(row(201).label, "P199.xml"));
	select_row(0);
	MENU(tick)();
	reply(true, "broken.xml", 10, 10); /* Not NUL terminated within its span. */
	MENU(tick)();
	status_is("Folder listing failed");
	assert(MENU(count)(g_page) == 202 && !strcmp(row(201).label, "P199.xml"));

	select_row(2);
	MENU(tick)();
	reply(true, NULL, 0, sizeof exact_xml + 1);
	MENU(tick)();
	status_is("XML file too large");
	select_row(2);
	MENU(tick)();
	reply(true, NULL, 0, sizeof exact_xml);
	MENU(tick)();
	status_is("File read failed");
	select_row(2);
	MENU(tick)();
	reply(true, "<", 1, 200);
	MENU(tick)();
	assert(offset == 1 && request_size == 199);
	reply(true, ">", 1, 201);
	MENU(tick)();
	status_is("File read failed");

	select_row(2);
	MENU(tick)();
	static const char root[] = "<Outfit version=\"1\" model=\"1\"/>";
	memset(exact_xml, ' ', sizeof exact_xml);
	memcpy(exact_xml + sizeof exact_xml - (sizeof root - 1), root, sizeof root - 1);
	unsigned cursor = 0;
	while (cursor < sizeof exact_xml) {
		assert(offset == cursor && request_size && request_size <= sizeof exact_xml - cursor);
		reply(true, exact_xml + cursor, request_size, sizeof exact_xml);
		cursor += request_size;
		MENU(tick)();
	}
	status_is("Read OK (view only)");
	expect_info(2, "Name", "P000.xml");
	expect_info(6, "Base outfit hash", "(not set)");

	select_row(7);
	MENU(tick)();
	static const char unknown[] = "<Outfit version=\"2\" model=\"1\"/>";
	reply(true, unknown, sizeof unknown - 1, sizeof unknown - 1);
	MENU(tick)();
	status_is("Invalid or unsupported Outfit XML");
	assert(MENU(count)(g_page) == 202);
}

static void spooner(void)
{
	static const char names[] = "a&b.xml\0../bad.xml\0wrong.txt\0.hidden.xml";
	for (int p = 180; p <= 181; p++) {
		g_page = p;
		assert(MENU(count)(p) == 2);
		MENU(tick)();
		assert(done && !strcmp(path, p == 180 ? "/data/leonida/xml/maps" : "/data/leonida/xml/vehicles"));
		reply(true, names, sizeof names, sizeof names);
		MENU(tick)();
		assert(MENU(count)(p) == 3);
		MenuItem file = row(2);
		assert(file.type == MENU_ITEM_BROWSE && !file.action && !strcmp(file.label, "a&amp;b.xml"));
		unsigned n = posts;
		MENU(action)(COMMUNITY_PRESETS_MENU_READ, 0);
		MENU(tick)();
		assert(posts == n && !done);
		assert(MENU(reload)(p));
		MENU(tick)();
		reply(true, names, sizeof names - 1, sizeof names - 1);
		MENU(tick)();
		status_is("Folder listing failed");
		assert(MENU(count)(p) == 3);
	}
}

int main(int argc, char** argv)
{
	assert(argc == 2);
	if (!strcmp(argv[1], "outfit")) outfit();
	else if (!strcmp(argv[1], "garage")) garage();
	else if (!strcmp(argv[1], "bounds")) bounds();
	else if (!strcmp(argv[1], "spooner")) spooner();
	else abort();
	return 0;
}
