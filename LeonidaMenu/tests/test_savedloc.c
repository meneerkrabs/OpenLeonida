/* Host test: saved-locations XML (Leonida v0.6 XML_TELEPORTS format) and the folder state machine on top of the
 * file-client stub. */
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "../src/savedloc.h"
#include "../src/osk.h"
#include <stdlib.h>
/* the game's keyboard, driven by the test: fake_open records the request, the test sets g_state and g_text */
static OlOskParam g_last; static int g_opens; static int32_t g_state = 2; static char g_text[160]; static uint8_t g_ready = 0;            /* the game's "blocked" flag: clear = keyboard allowed */
static int fake_open(const OlOskParam* p) { g_last = *p; ++g_opens; g_state = 0; return 0; }
int32_t g_page;   /* the menu globals the status refresh reads */
int32_t g_rev;
static uint16_t g_text16[160];   /* the game's UTF-16 input buffer (normally zero: the byte copy is used) */
int main(void)
{
	SavedLoc out[8];
	const char* one = "<Teleports version=\"2\"><Location name=\"Valproef midden hout F\" author=\"Cruiseschipmod\" x=\"219.32\" y=\"-256.91\" z=\"32.35\" heading=\"165.0\" /></Teleports>";
	int n = savedloc_parse(one, (unsigned)strlen(one), out, 8);
	assert(n == 1 && !strcmp(out[0].name, "Valproef midden hout F"));
	assert(fabsf(out[0].x - 219.32f) < 1e-3f && fabsf(out[0].y + 256.91f) < 1e-3f && fabsf(out[0].z - 32.35f) < 1e-3f);
	/* several locations in one file, spaces inside tags, attributes in another order, unknown attributes ignored */
	const char* two = "<Teleports version=\"2\">\n <Location x=\"1\" z=\"3.5\" name=\"A &amp; B\" y=\"-2\" />\n <Location name = \"second\" x=\"10.25\" y=\"20\" z=\"30\" heading=\"1\" author=\"x\"/>\n</Teleports>";
	n = savedloc_parse(two, (unsigned)strlen(two), out, 8);
	assert(n == 2 && !strcmp(out[0].name, "A & B") /* entities decoded */ && out[0].x == 1.0f && out[0].y == -2.0f && out[0].z == 3.5f);
	assert(!strcmp(out[1].name, "second") && out[1].x == 10.25f);
	/* no locations, garbage, truncated: nothing, never a crash */
	assert(savedloc_parse("<Teleports version=\"2\"></Teleports>", 31, out, 8) == 0);
	assert(savedloc_parse("garbage", 7, out, 8) == 0);
	assert(savedloc_parse("<Location name=\"cut\" x=\"1\"", 26, out, 8) == 0);
	/* a location without coordinates is skipped, not teleported to (0,0,0) */
	assert(savedloc_parse("<Location name=\"no xyz\"/>", 23, out, 8) == 0);
	const char* bad = "<Location name='a' x='1e39' y='0' z='0'/><Location name='b' x='1' y='1e4294967296' z='2'/>"
	                  "<Location name='c' x='1' y='2' z='50000'/><Location name='d' x='' y='1' z='2'/>";
	assert(savedloc_parse(bad, (unsigned)strlen(bad), out, 8) == 0);
	/* more locations than room: room is the limit */
	const char* many = "<Location name=\"a\" x=\"1\" y=\"1\" z=\"1\"/><Location name=\"b\" x=\"2\" y=\"2\" z=\"2\"/><Location name=\"c\" x=\"3\" y=\"3\" z=\"3\"/>";
	assert(savedloc_parse(many, (unsigned)strlen(many), out, 2) == 2);
	/* a long name is cut, never overruns */
	const char* longname = "<Location name=\"0123456789012345678901234567890123456789012345678901234567890123456789\" x=\"1\" y=\"1\" z=\"1\"/>";
	assert(savedloc_parse(longname, (unsigned)strlen(longname), out, 8) == 1 && strlen(out[0].name) < sizeof out[0].name);
	printf("savedloc_parse ok\n");

	/* folder state machine through the stub (OL_FS_ROOT set by the Python driver) */
	savedloc_reset();
	assert(savedloc_count() == 3 && savedloc_ready() == 0);          /* save + reload + status rows, not listed yet */
	assert(savedloc_reload() == 1);
	assert(savedloc_ready() == 1);
	n = savedloc_count();
	assert(n == 2 + 2 + 1);                                          /* save + reload + the two .xml files of the driver + status */
	assert(!strncmp(savedloc_status(), "Locations: 2", 13));
	SavedLoc loc;
	assert(savedloc_get(2, &loc) == 1 && loc.name[0] && fabsf(loc.x) > 0.0f);
	assert(savedloc_get(0, &loc) == 0 && savedloc_get(1, &loc) == 0); /* the save and reload rows are not locations */
	assert(savedloc_get(n, &loc) == 0);
	printf("savedloc folder ok (%d rows)\n", n);

	/* Save current location: name prompt, author prompt, file written in the v0.6 format, folder reloaded */
	{
		g_osk_open_fn = fake_open; g_osk_state = &g_state; g_osk_text = g_text; g_osk_text16 = g_text16; g_osk_ready = &g_ready;
		strcpy(g_text, "Pier 7");
		assert(savedloc_save_begin(1.5f, -2.25f, 33.125f) == 1 && g_state == 0 && g_last.title[0] == 'L' && g_last.def == 0);
		savedloc_tick();                                                    /* keyboard still open: nothing happens */
		assert(savedloc_count() == n && g_opens == 1);
		strcpy(g_text, "  Pier & \"nine\"  "); g_state = 1;
		savedloc_tick();                                                    /* name in: the author prompt waits a few frames */
		assert(g_opens == 1);
		for (int k = 0; k < 5; ++k) savedloc_tick();
		assert(g_state == 0 && g_opens == 2 && g_last.title[0] == 'A' && g_last.def == 0);
		strcpy(g_text, "Sander"); g_state = 1;
		savedloc_tick();                                                    /* author in: written and reloaded */
		assert(savedloc_count() == n + 1 && !strcmp(savedloc_status(), "Saved: Pier & \"nine\""));
		SavedLoc back = {{0}, 0, 0, 0};
		bool found = false;
		for (int row = 2; row < savedloc_count(); ++row)                                   /* wherever it sorts */
			if (savedloc_get(row, &back) && !strcmp(back.name, "Pier & \"nine\""))
				found = fabsf(back.x - 1.5f) < 6e-3f && fabsf(back.y + 2.25f) < 6e-3f && fabsf(back.z - 33.125f) < 6e-3f;   /* two decimals in the file */
		assert(found);
		char path[4096]; snprintf(path, sizeof path, "%s/data/leonida/xml/teleports/Pier  nine.xml", getenv("OL_FS_ROOT"));
		FILE* f = fopen(path, "rb"); assert(f); char xml[600]; size_t len = fread(xml, 1, sizeof xml - 1, f); fclose(f); xml[len] = 0;
		assert(strstr(xml, "<Teleports version=\"2\">") && strstr(xml, "name=\"Pier &amp; &quot;nine&quot;\" author=\"Sander\" x=\"1.50\" y=\"-2.25\" z=\"33.13\""));
		/* a cancelled author prompt saves without an author; a cancelled name prompt saves nothing */
		strcpy(g_text, "No author"); g_state = 2;
		assert(savedloc_save_begin(1, 2, 3) == 1); g_state = 1; for (int k = 0; k < 5; ++k) savedloc_tick(); g_state = 4; savedloc_tick();
		assert(savedloc_count() == n + 2 && !strcmp(savedloc_status(), "Saved: No author"));
		assert(savedloc_save_begin(1, 2, 3) == 1); g_state = 4; savedloc_tick();
		assert(savedloc_count() == n + 2 && !strncmp(savedloc_status(), "Save cancelled (state ", 22));
		/* the next author prompt starts with the author typed before */
		strcpy(g_text, "Again"); assert(savedloc_save_begin(1, 2, 3) == 1); g_state = 1; for (int k = 0; k < 5; ++k) savedloc_tick();
		assert(g_last.def && g_last.def[0] == 'S');
		g_state = 4; savedloc_tick();
		/* a blocked keyboard (flag set) is refused without a dialog; a clear flag allows it */
		strcpy(g_text, "Blocked"); g_state = 2; g_ready = 1; assert(savedloc_save_begin(1, 2, 3) == 0 && g_state == 2);
		assert(!strcmp(savedloc_status(), "Keyboard refused")); g_ready = 0;
		g_state = 2; assert(savedloc_save_begin(1, 2, 3) == 1 && g_state == 0); g_state = 4; savedloc_tick();
		assert(!strncmp(savedloc_status(), "Save cancelled (state ", 22));
	}
	printf("savedloc save ok\n");
	/* a missing folder: no locations, a telling status, and a later reload works again */
	savedloc_reset(); extern const char* fs_stub_fail; fs_stub_fail = "open";   /* the stub caches its root: fail the listing instead */
	assert(savedloc_reload() == 1 && savedloc_ready() == 1 && savedloc_count() == 3);
	assert(strstr(savedloc_status(), "Folder failed"));
	printf("savedloc missing folder ok\n");
	return 0;
}
