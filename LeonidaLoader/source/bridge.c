#include <errno.h>
#include <dirent.h>
#include <stddef.h>
#include <sys/stat.h>
#include "fs_frame.h"
#include <stdio.h>
#include <string.h>
#include "rpc_box.h"
#include "bridge.h"

#define OFF(f) offsetof(struct ol_rpc_box, f)

/* ---- file service for the menu (frame format: LeonidaMenu/src/fs_frame.h) ------------------------------- */
static int safe_path(const char *root, const char *path, char *out, size_t cap)
{
	/* absolute, no ".." component, no empty component; result is root + path ("/tmp/x" + "/a/b" -> "/tmp/x/a/b") */
	if (!root || !path || path[0] != '/') return 0;
	size_t n = strlen(root);
	if (n + 1 >= cap) return 0;
	memcpy(out, root, n + 1);
	/* drop a trailing slash (root "/" becomes empty, so the result is "/a/b", not "//a/b") */
	if (n && out[n - 1] == '/') out[--n] = 0;
	const char *p = path;
	while (*p) {
		const char *q = p + 1;
		while (*q && *q != '/') ++q;
		size_t len = (size_t)(q - p) - 1;
		if (!len || (len == 2 && p[1] == '.' && p[2] == '.')) return 0;
		if (n + 1 + len + 1 >= cap) return 0;
		out[n++] = '/';
		memcpy(out + n, p + 1, len);
		n += len;
		out[n] = 0;
		p = q;
	}
	return 1;
}
static void mkparents(char *path)
{
	for (char *s = path + 1; *s; ++s)
		if (*s == '/') { *s = 0; mkdir(path, 0777); *s = '/'; }
}
static unsigned relay_logs; /* relay traffic is logged one line in 50: a busy Mac client floods the log otherwise */
#define NOTE(b, ...) do { if ((b)->note) { char m_[192]; snprintf(m_, sizeof m_, __VA_ARGS__); (b)->note(m_); } } while (0)
static int fs_reply(struct ol_bridge *b, const char *hdr, const void *payload, unsigned plen)
{
	static unsigned char frame[OL_FS_CAP];
	OlFfBuf o = {frame, sizeof frame, 0, 0};
	ol_ff_begin(&o);
	ol_ff_lit(&o, hdr);
	if (!ol_ff_end(&o, payload, plen)) return -1;
	uint32_t kind = OL_RPC_FS_RESP, state = OL_RPC_DONE;
	int32_t len = (int32_t)o.n;
	if (!b->wr(b->ctx, OFF(fs_resp), frame, o.n) || !b->wr(b->ctx, OFF(length), &len, 4)) return -1;
	if (!b->wr(b->ctx, OFF(kind), &kind, 4) || !b->wr(b->ctx, OFF(state), &state, 4)) return -1;
	return 0;
}
static int fs_fail(struct ol_bridge *b, const char *what)
{
	char hdr[96];
	snprintf(hdr, sizeof hdr, "{\"ok\":false,\"error\":\"%s\"}", what);
	return fs_reply(b, hdr, "", 0);
}
/* One reply frame must hold 4 | header | payload; the header of a list reply is under 80 bytes. */
#define FS_LIST_ROOM (OL_FS_CAP - 4 - 80)
/* Entry names of dir, files only ("." ".." and subdirectories skipped), each NUL-terminated, in strcmp order,
 * into out. Returns the payload length in bytes incl. NULs; -1 when the directory cannot be opened, -2 when the
 * names do not fit one reply frame. readdir order is arbitrary, so the names are collected and then sorted. */
static int fs_list_dir(const char *dir, unsigned char *out)
{
	static unsigned char names[FS_LIST_ROOM];
	static unsigned short at[FS_LIST_ROOM / 2];   /* offset of every name: a name takes at least 2 bytes, so the index cannot overflow */
	DIR *d = opendir(dir);
	if (!d) return -1;
	unsigned n = 0, used = 0;
	const struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.' && (e->d_name[1] == 0 || (e->d_name[1] == '.' && e->d_name[2] == 0))) continue;
		int is_dir = e->d_type == DT_DIR;
		if (e->d_type == DT_UNKNOWN) {                /* not every filesystem reports the type: ask */
			struct stat st;
			char full[1024];
			snprintf(full, sizeof full, "%s/%s", dir, e->d_name);
			is_dir = stat(full, &st) == 0 && S_ISDIR(st.st_mode);
		}
		if (is_dir) continue;
		size_t len = strlen(e->d_name) + 1;
		if (used + len > sizeof names || n >= FS_LIST_ROOM / 2) { closedir(d); return -2; }
		at[n++] = (unsigned short)used;
		memcpy(names + used, e->d_name, len);
		used += (unsigned)len;
	}
	closedir(d);
	/* insertion sort on the index: the names stay where they are, out takes them in order */
	for (unsigned i = 1; i < n; ++i) {
		unsigned short v = at[i];
		unsigned j = i;
		while (j && strcmp((const char *)names + at[j - 1], (const char *)names + v) > 0) { at[j] = at[j - 1]; --j; }
		at[j] = v;
	}
	for (unsigned i = 0; i < n; ++i) {
		size_t len = strlen((const char *)names + at[i]) + 1;
		memcpy(out, names + at[i], len);
		out += len;
	}
	return (int)used;
}
/* Serves one PENDING file request posted by the menu. 0 answered (or refused with an answer), -1 mailbox unreachable. */
static int ol_bridge_fs(struct ol_bridge *b)
{
	static unsigned char frame[OL_FS_CAP], payload[OL_FS_CAP];
	uint32_t len = 0;
	if (!b->rd(b->ctx, OFF(fs_len), &len, 4) || !len || len > sizeof frame) return fs_fail(b, "frame");
	if (!b->rd(b->ctx, OFF(fs_req), frame, len)) return -1;
	const char *hdr = (const char *)frame + 4;
	unsigned hl = ol_ff_hdr_len(frame);
	NOTE(b, "fs request len %u hdr %u waiting %d", len, hl, b->waiting);
	if (hl > len - 4 || 4 + hl >= sizeof frame) { NOTE(b, "fs bad frame"); return fs_fail(b, "frame"); }	/* 4 + hl is where the NUL goes */
	/* the payload is moved out of the frame before the header is given its NUL: the header getters scan text,
	 * so the header must end where the payload begins, not somewhere inside it */
	memcpy(payload, frame + 4 + hl, len - 4 - hl);
	frame[4 + hl] = 0;
	const char *s;
	unsigned n;
	long offset = 0, amount = 0;
	int trunc = 0;
	char path[512], full[768];
	if (!ol_ff_get_str(hdr, "path", &s, &n) || !ol_ff_unescape(s, n, path, sizeof path)) return fs_fail(b, "path");
	if (!b->root || !safe_path(b->root, path, full, sizeof full)) return fs_fail(b, "path");
	ol_ff_get_int(hdr, "offset", &offset);
	int is_read = !(ol_ff_get_str(hdr, "op", &s, &n) && n == 5 && !memcmp(s, "write", 5));
	int is_list = ol_ff_get_str(hdr, "op", &s, &n) && n == 4 && !memcmp(s, "list", 4);
	unsigned plen = 0;
	if (is_list) {
		int got = fs_list_dir(full, payload);
		if (got == -1) return fs_fail(b, "open");
		if (got < 0) return fs_fail(b, "frame");
		char out[80];
		snprintf(out, sizeof out, "{\"ok\":true,\"len\":%d,\"total\":%d}", got, got);
		NOTE(b, "fs list %s -> %s", full, out);
		return fs_reply(b, out, payload, (unsigned)got);
	}
	if (!is_read) {
		if (!ol_ff_get_int(hdr, "len", &amount) || amount < 0 || 4 + hl + (unsigned long)amount > len) return fs_fail(b, "frame");
		ol_ff_get_bool(hdr, "truncate", &trunc);
		plen = (unsigned)amount;
	}
	FILE *f;
	if (is_read) {
		f = fopen(full, "rb");
		if (!f) return fs_fail(b, "open");
		if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return fs_fail(b, "seek"); }
		long total = ftell(f);
		if (offset < 0 || (unsigned long)offset > (unsigned long)total || fseek(f, offset, SEEK_SET) != 0) { fclose(f); return fs_fail(b, "offset"); }
		if (!ol_ff_get_int(hdr, "max", &amount) || amount < 0) amount = 0;
		/* one reply frame must hold 4 | header | payload: the reply header is under 80 bytes, so the payload never is more */
		unsigned long room = sizeof frame - 4 - 80;
		if ((unsigned long)amount < room) room = (unsigned long)amount;
		plen = (unsigned)fread(payload, 1, room, f);
		fclose(f);
		char out[80];
		snprintf(out, sizeof out, "{\"ok\":true,\"len\":%u,\"total\":%ld}", plen, total);
		NOTE(b, "fs read %s -> %s", full, out);
		return fs_reply(b, out, payload, plen);
	}
	mkparents(full);
	f = fopen(full, (offset == 0 && trunc) ? "wb" : "r+b");
	if (!f && offset == 0) f = fopen(full, "wb");
	if (!f) return fs_fail(b, "open");
	int bad = 0;
	if (offset && fseek(f, offset, SEEK_SET) != 0) bad = 1;
	if (!bad && plen && fwrite(payload, 1, plen, f) != plen) bad = 1;
	long total = 0;
	if (!bad && fseek(f, 0, SEEK_END) == 0) total = ftell(f); else bad = 1;
	if (fclose(f) != 0) bad = 1;
	if (bad) return fs_fail(b, "write");
	char out[80];
	snprintf(out, sizeof out, "{\"ok\":true,\"len\":%u,\"total\":%ld}", plen, total);
	NOTE(b, "fs write %s -> %s", full, out);
	return fs_reply(b, out, "", 0);
}



int ol_bridge_step(struct ol_bridge *b)
{
	uint64_t magic = 0; uint32_t state = 0; char path[512], tmp[512];
	if (!b->rd(b->ctx, OFF(magic), &magic, sizeof magic)) return -1;
	if (magic != OL_RPC_MAGIC) return -2;
	if (!b->rd(b->ctx, OFF(state), &state, sizeof state)) return -1;
	if (b->waiting) {
		if (state != OL_RPC_DONE) return 0;
		if (++relay_logs % 50 == 0) NOTE(b, "relay waiting branch took a DONE box (1 in 50 logged)");
		int32_t n = 0; static char out[OL_RPC_CAP];
		if (!b->rd(b->ctx, OFF(length), &n, sizeof n)) return -1;
		bool ok = n > 0 && n < OL_RPC_CAP && b->rd(b->ctx, OFF(output), out, (uint32_t)n);
		uint32_t wk = 0; b->rd(b->ctx, OFF(kind), &wk, 4);
		if (relay_logs % 50 == 0) NOTE(b, "relay publish: length %d kind %u (1 in 50 logged)", n, wk);
		state = OL_RPC_EMPTY;
		if (!b->wr(b->ctx, OFF(state), &state, sizeof state)) return -1;
		b->waiting = 0;
		if (!ok) return 0;
		snprintf(tmp, sizeof tmp, "%s/response.tmp", b->dir); snprintf(path, sizeof path, "%s/response", b->dir);
		FILE *f = fopen(tmp, "wb"); if (!f) return 0;
		ok = fwrite(out, 1, (size_t)n, f) == (size_t)n; ok = fputc('\n', f) != EOF && ok;
		if (fclose(f) != 0 || !ok || rename(tmp, path) != 0) return 0;
		return 2;
	}
	if (state == OL_RPC_DONE) { /* reply to a relay that is gone: drop it, never publish. A file reply belongs
	 * to the menu's own client and waits there until the menu tick takes it. */
		uint32_t kind = 0;
		if (!b->rd(b->ctx, OFF(kind), &kind, 4)) return -1;
		NOTE(b, "drop orphan reply kind %u", kind);
		if (kind != OL_RPC_MCP) return 0;
		state = OL_RPC_EMPTY;
		return b->wr(b->ctx, OFF(state), &state, sizeof state) ? 0 : -1;
	}
	if (state == OL_RPC_PENDING) {
		/* a frame the menu itself posted: a file request is served here, anything else is the menu's own business */
		uint32_t kind = 0;
		if (!b->rd(b->ctx, OFF(kind), &kind, 4)) return -1;
		if (kind == OL_RPC_FS_REQ) return ol_bridge_fs(b);
		return 0;
	}
	if (state != OL_RPC_EMPTY) return 0;
	static char in[OL_RPC_CAP + 1];
	snprintf(path, sizeof path, "%s/request", b->dir);
	FILE *f = fopen(path, "rb"); if (!f) return 0;
	size_t n = fread(in, 1, sizeof in, f); int bad = ferror(f); fclose(f);
	while (n && (in[n - 1] == '\n' || in[n - 1] == '\r')) --n;
	if (bad || !n || n >= OL_RPC_CAP || memchr(in, 0, n)) return 0;
	if (n == b->last_len && !memcmp(in, b->last, n)) return 0;
	in[n] = 0;
	if (!b->wr(b->ctx, OFF(input), in, (uint32_t)n + 1)) return -1;
	state = OL_RPC_PENDING;
	if (!b->wr(b->ctx, OFF(state), &state, sizeof state)) return -1;
	uint32_t nk = OL_RPC_MCP; b->wr(b->ctx, OFF(kind), &nk, 4);
	memcpy(b->last, in, n); b->last_len = (uint32_t)n; b->waiting = 1;
	if (relay_logs % 50 == 0) NOTE(b, "relay delivered %u bytes (1 in 50 logged)", (unsigned)n);
	return 1;
}
