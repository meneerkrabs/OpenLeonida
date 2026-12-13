#include <stdio.h>
#include <string.h>
#include "../src/spooner_files.h"
#include "../src/rows_misc.h"
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static int parse(const char* x, MapXml* p, MapPlacement* out, int max)
{
	map_xml_init(p); int n = 0;
	for (; *x; x++) { int r = map_xml_feed(p, (unsigned char)*x); if (r < 0) return -1; if (r == MAP_XML_PLACEMENT && n < max) out[n++] = p->placement; }
	return map_xml_finish(p) ? n : -2;
}
int main(void)
{
	SpoonerFilesAction a;
	CHECK(spooner_files_decode(186, 0x41, &a) && a.op == SPOONER_FILES_OP_SAVE && a.group == 4);
	CHECK(spooner_files_decode(186, 0x40, &a) && a.op == SPOONER_FILES_OP_RELOAD);
	CHECK(spooner_files_decode(187, 0x51, &a) && a.op == SPOONER_FILES_OP_SAVE && a.group == 5);
	CHECK(!spooner_files_decode(187, 0x41, &a));
	CHECK(spooner_files_decode(186, 0x105, &a) && a.op == SPOONER_FILES_OP_OPEN && a.file == 5);
	CHECK(!spooner_files_decode(186, 0x100 + 0xc9, &a));
	CHECK(!spooner_files_decode(5, 0x41, &a));
	const SpoonerFilesRow* rows; CHECK(spooner_files_static_rows(186, &rows) == 3 && rows[0].arg == 0x41);
	char path[128];
	CHECK(spooner_files_path(186, "My map", path, sizeof path) > 0 && !strcmp(path, "/data/leonida/xml/maps/My map.xml"));
	CHECK(spooner_files_path(186, "bad/../x", path, sizeof path) < 0);
	CHECK(spooner_files_path(186, "a", path, 10) < 0);
	const char names[] = "map1.xml\0map2.xml\0notes.txt\0";
	char nm[32]; CHECK(spooner_files_next_name("map", names, sizeof names - 1, nm, sizeof nm) > 0 && !strcmp(nm, "map3.xml"));
	SpoonerFilesIndex idx; CHECK(spooner_files_index_build(&idx, names, sizeof names - 1) == 2 && !strcmp(idx.name[1], "map2.xml"));
	/* writer -> real parser round trip, bit exact */
	MapPlacement in[3]; memset(in, 0, sizeof in);
	in[0].model = 0x6c0da6b3a572b265ull; in[0].initial_handle = 4718625; strcpy(in[0].hash_name, "prop_a"); in[0].frozen = 1;
	in[0].pos[0] = 123.456789f; in[0].pos[1] = -4567.8901f; in[0].pos[2] = 0.000123f; in[0].rot[0] = 1.5f; in[0].rot[1] = -179.99f; in[0].rot[2] = 1e-7f;
	in[1].model = 1; strcpy(in[1].hash_name, "x<&>y"); in[1].collision_proof = 1; in[1].pos[0] = 3.4e30f;
	in[2].model = 0xffffffffffffffffull; in[2].pos[2] = -0.0f;
	float ref[3] = {-1.25f, 2.5f, 1000.0f};
	static char xml[8192];
	int len = spooner_files_write_xml(ref, in, 3, xml, sizeof xml);
	CHECK(len > 0 && (size_t)len == strlen(xml));
	static MapXml px; MapPlacement out[4];
	CHECK(parse(xml, &px, out, 4) == 3);
	CHECK(!memcmp(px.reference, ref, 12));
	for (int i = 0; i < 3; i++) {
		CHECK(out[i].model == in[i].model && out[i].initial_handle == in[i].initial_handle);
		CHECK(out[i].frozen == in[i].frozen && out[i].collision_proof == in[i].collision_proof);
		for (int k = 0; k < 3; k++) { CHECK(out[i].pos[k] == in[i].pos[k]); CHECK(out[i].rot[k] == in[i].rot[k]); }
	}
	CHECK(!strcmp(out[1].hash_name, "xy") && !strcmp(out[2].hash_name, "unknown"));
	CHECK(spooner_files_write_xml(ref, in, 3, xml, 100) == SPOONER_FILES_NO_SPACE);
	CHECK(spooner_files_write_xml(ref, 0, 0, xml, sizeof xml) > 0); /* empty list is writable; loader rejects it as empty */
	unsigned n = 9; CHECK(spooner_files_collect(out, 4, &n) == SPOONER_FILES_BLOCKED_COLLECT && n == 0);
	/* rows_misc */
	CHECK(rows_misc_forcefield_destroy(2) && !rows_misc_forcefield_destroy(1) && rows_misc_forcefield_push(3) && !rows_misc_forcefield_push(2));
	CHECK(rows_misc_target_is_row(0xe472b687u, 0xe472b687u) && !rows_misc_target_is_row(0, 0) && !rows_misc_target_is_row(1, 2));
	CHECK(rows_misc_self_arg_valid(3) && !rows_misc_self_arg_valid(5));
	for (int r = 0; r < ROWS_MISC_ROW_COUNT; r++) CHECK(rows_misc_run((RowsMiscRow)r) == ROWS_MISC_BLOCKED && rows_misc_blocker((RowsMiscRow)r));
	printf("%d checks failed\n", fails);
	return fails != 0;
}
