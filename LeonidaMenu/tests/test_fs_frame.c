/* Host test: file-service frame format shared by the menu (freestanding) and the resident loader. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/fs_frame.h"
int main(void)
{
	unsigned char frame[512], payload[4] = {0, 1, 2, 0xff};
	OlFfBuf b = {frame, sizeof frame, 0, 0};
	/* request: read /data/openleonida/config.json from 0, at most 16000 bytes */
	ol_ff_begin(&b);
	ol_ff_lit(&b, "{\"op\":\"read\",\"path\":");
	ol_ff_json_str(&b, "/data/openleonida/config.json");
	ol_ff_lit(&b, ",\"offset\":");
	ol_ff_uint(&b, 0);
	ol_ff_lit(&b, ",\"max\":");
	ol_ff_uint(&b, 16000);
	ol_ff_lit(&b, "}");
	assert(ol_ff_end(&b, NULL, 0) == 1);
	assert(b.n == 4 + strlen("{\"op\":\"read\",\"path\":\"/data/openleonida/config.json\",\"offset\":0,\"max\":16000}"));
	assert(ol_ff_hdr_len(frame) == b.n - 4);
	/* request with payload keeps the NUL and 0xff bytes after the header */
	memset(frame, 0, sizeof frame); b.n = 0;
	ol_ff_begin(&b);
	ol_ff_lit(&b, "{\"op\":\"write\",\"path\":\"/x\",\"offset\":0,\"len\":4,\"truncate\":true}");
	assert(ol_ff_end(&b, payload, 4) == 1);
	assert(ol_ff_hdr_len(frame) < b.n - 4 && memcmp(frame + 4 + ol_ff_hdr_len(frame), payload, 4) == 0);
	/* too small a buffer: refused as a whole, never a half frame */
	unsigned char small[40]; OlFfBuf o = {small, sizeof small, 0, 0};
	ol_ff_begin(&o); ol_ff_lit(&o, "{\"op\":\"write\",\"path\":"); ol_ff_json_str(&o, "/data/config.json");
	assert(ol_ff_end(&o, payload, 4) == 0 && o.overflow == 1);
	/* parse: flat JSON fields from a header */
	const char *h = "{\"ok\":true,\"len\":12,\"total\":3456,\"error\":\"no such file\"}";
	const char *s; unsigned n; long v; int ok = -1;
	assert(ol_ff_get_int(h, "len", &v) == 1 && v == 12);
	assert(ol_ff_get_int(h, "total", &v) == 1 && v == 3456);
	assert(ol_ff_get_int(h, "missing", &v) == 0);
	assert(ol_ff_get_bool(h, "ok", &ok) == 1 && ok == 1);
	assert(ol_ff_get_str(h, "error", &s, &n) == 1 && n == 12 && memcmp(s, "no such file", 12) == 0);
	/* escaped path is copied back unescaped */
	const char *h2 = "{\"path\":\"/data/a\\\"b\\\\c\"}";
	char out[64];
	assert(ol_ff_get_str(h2, "path", &s, &n) == 1 && ol_ff_unescape(s, n, out, sizeof out) == 1 && !strcmp(out, "/data/a\"b\\c"));
	printf("fs_frame ok\n");
	return 0;
}
