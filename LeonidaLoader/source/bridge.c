#include <errno.h>
#include <dirent.h>
#include <stddef.h>
#include <sys/stat.h>
#include "fs_frame.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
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
		if (!len) { if (!*q) break; return 0; }	/* trailing slash toegestaan */
		if (len == 2 && p[1] == '.' && p[2] == '.') return 0;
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
	if (!b->rd(b->ctx, OFF(fs_len), &len, 4) || len < 4 || len > sizeof frame) return fs_fail(b, "frame");
	if (!b->rd(b->ctx, OFF(fs_req), frame, len)) return -1;
	const char *hdr = (const char *)frame + 4;
	unsigned hl = ol_ff_hdr_len(frame);
	NOTE(b, "fs request len %u hdr %u waiting %d", len, hl, b->waiting);
	if (!hl || hl > len - 4 || hl >= sizeof frame - 4) { NOTE(b, "fs bad frame"); return fs_fail(b, "frame"); }	/* 4 + hl is where the NUL goes */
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



/* ---- text relay: request file -> menu mailbox -> response file ------------------------------------------------------- */
static uint64_t clock_ms(const struct ol_bridge *b)
{
	if (b->now_ms) return b->now_ms();
	struct timespec ts;
	if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
	return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}
/* Relay traffic is logged in full for the first exchanges of a run, then one in 20: a polling Mac client floods the log
 * otherwise. Failures and slow answers are always logged. */
static unsigned relay_n;
static int relay_loud(int exceptional) { return exceptional || relay_n <= 30 || relay_n % 20 == 0; }

/* ---- minimal JSON scanning: the top-level "id" of the request in flight --------------------------------------------- */
static const char *js_ws(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p; return p; }
/* p at the opening quote; returns the position after the closing quote, or NULL when the string is not terminated */
static const char *js_str(const char *p)
{
	for (++p; *p; ++p) {
		if (*p == '\\' && p[1]) { ++p; continue; }
		if (*p == '"') return p + 1;
	}
	return NULL;
}
/* p at the first character of a value; returns the position after it, or NULL when it is malformed */
static const char *js_val(const char *p)
{
	p = js_ws(p);
	if (*p == '"') return js_str(p);
	if (*p == '{' || *p == '[') {
		int depth = 0;
		do {
			if (*p == '"') { p = js_str(p); if (!p) return NULL; continue; }
			if (*p == '{' || *p == '[') ++depth;
			else if (*p == '}' || *p == ']') --depth;
			++p;
		} while (*p && depth > 0);
		return depth ? NULL : p;
	}
	const char *q = p;
	while (*q && *q != ',' && *q != '}' && *q != ']' && *q != ' ' && *q != '\t' && *q != '\r' && *q != '\n') ++q;
	return q == p ? NULL : q;
}
/* The value of key at the top level of the JSON object s (a nested "id" inside params is not this one). */
static int js_top(const char *s, const char *key, const char **vs, const char **ve)
{
	size_t kl = strlen(key);
	const char *p = js_ws(s);
	if (*p != '{') return 0;
	++p;
	for (;;) {
		p = js_ws(p);
		if (*p != '"') return 0;
		const char *k = p + 1, *ke = js_str(p);
		if (!ke) return 0;
		size_t n = (size_t)(ke - k) - 1;
		p = js_ws(ke);
		if (*p != ':') return 0;
		const char *v = js_ws(p + 1), *e = js_val(v);
		if (!e) return 0;
		if (n == kl && !memcmp(k, key, kl)) { *vs = v; *ve = e; return 1; }
		p = js_ws(e);
		if (*p != ',') return 0;
		++p;
	}
}
/* The request's id as JSON text for an error answer: a plain string or an integer, else null. */
static void req_id(const struct ol_bridge *b, char *out, size_t cap)
{
	const char *vs, *ve;
	snprintf(out, cap, "null");
	if (b->last_len >= sizeof b->last || !js_top(b->last, "id", &vs, &ve)) return;
	size_t n = (size_t)(ve - vs);
	if (n == 0 || n + 1 > cap || n > 80) return;
	if (*vs == '"') {
		if (n < 2 || ve[-1] != '"') return;
		for (const char *c = vs + 1; c < ve - 1; ++c) if (*c == '\\' || *c == '"' || (unsigned char)*c < 0x20) return;
	} else {
		const char *c = vs;
		if (*c == '-') ++c;
		if (c == ve) return;
		for (; c < ve; ++c) if (*c < '0' || *c > '9') return;
	}
	memcpy(out, vs, n);
	out[n] = 0;
}
/* Append src to dst (capacity cap) as the inside of a JSON string: quotes, backslashes and control characters are defused. */
static void js_text(char *dst, size_t cap, const char *src)
{
	size_t n = strlen(dst);
	for (; *src && n + 1 < cap; ++src) {
		char c = *src;
		dst[n++] = (c == '"') ? '\'' : (c == '\\') ? '/' : ((unsigned char)c < 0x20) ? ' ' : c;
	}
	dst[n] = 0;
}
/* response.tmp -> response, the same way a menu reply is published. 1 when the response file now holds data. */
static int put_response(struct ol_bridge *b, const char *data, size_t n)
{
	char tmp[512], path[512];
	snprintf(tmp, sizeof tmp, "%s/response.tmp", b->dir); snprintf(path, sizeof path, "%s/response", b->dir);
	FILE *f = fopen(tmp, "wb");
	if (!f) { NOTE(b, "relay: cannot write %s (errno %d)", tmp, errno); return 0; }
	int ok = fwrite(data, 1, n, f) == n;
	ok = fputc('\n', f) != EOF && ok;
	if (fclose(f) != 0 || !ok || rename(tmp, path) != 0) { NOTE(b, "relay: cannot publish %s (errno %d)", path, errno); return 0; }
	return 1;
}
/* Answer the request in flight with a JSON-RPC error that carries its id. Never throttled: this is the one thing the relay says itself. */
static int publish_error(struct ol_bridge *b, int code, const char *msg)
{
	char id[96], body[640];
	req_id(b, id, sizeof id);
	snprintf(body, sizeof body, "{\"jsonrpc\":\"2.0\",\"id\":%s,\"error\":{\"code\":%d,\"message\":\"", id, code);
	js_text(body, sizeof body - 4, msg);
	strcat(body, "\"}}");
	NOTE(b, "relay error to client id=%s: %s", id, msg);
	return put_response(b, body, strlen(body)) ? 2 : 0;
}
static const char *state_name(uint32_t s)
{
	switch (s) {
	case OL_RPC_EMPTY: return "EMPTY"; case OL_RPC_WRITING: return "WRITING"; case OL_RPC_PENDING: return "PENDING";
	case OL_RPC_HANDLING: return "HANDLING"; case OL_RPC_DONE: return "DONE"; case OL_RPC_READING: return "READING";
	}
	return "?";
}
/* ": <verdict of the loader's tick watchdog>" or nothing. */
static void why_text(const struct ol_bridge *b, char *out, size_t cap)
{
	const char *w = b->why ? b->why() : NULL;
	out[0] = 0;
	if (w && *w) { snprintf(out, cap, "; "); js_text(out, cap, w); }
}
static uint32_t limit_ms(const struct ol_bridge *b) { return b->timeout_ms ? b->timeout_ms : OL_BRIDGE_TIMEOUT_MS; }
/* Reads the request file. 1 when it holds a request that was not taken yet (in[] has the text, *n its length, *mtime its modification time),
 * 0 when there is none: no file, unreadable, empty, invalid, or the one already taken. The same text counts as new when the file was
 * rewritten since (a client retrying after an error answer); a poll that finds the same text and the same mtime is not a new request. */
static int req_fetch(struct ol_bridge *b, char *in, size_t cap, size_t *n_out, int64_t *mtime)
{
	char path[512];
	struct stat st;
	snprintf(path, sizeof path, "%s/request", b->dir);
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	size_t n = fread(in, 1, cap, f);
	int bad = ferror(f);
	int64_t mt = fstat(fileno(f), &st) == 0 ? (int64_t)st.st_mtime : 0;
	fclose(f);
	while (n && (in[n - 1] == '\n' || in[n - 1] == '\r')) --n;
	if (bad || !n || n >= OL_RPC_CAP || memchr(in, 0, n)) return 0;
	if (n == b->last_len && !memcmp(in, b->last, n) && mt == b->last_mtime) return 0;
	in[n] = 0;
	*n_out = n;
	*mtime = mt;
	return 1;
}
static void req_taken(struct ol_bridge *b, const char *in, size_t n, int64_t mtime)
{
	memcpy(b->last, in, n); b->last[n] = 0; b->last_len = (uint32_t)n; b->last_mtime = mtime;
}
/* A reply sits in the box (DONE, kind MCP) while we wait for it: hand it to the client and free the box. */
static int relay_publish(struct ol_bridge *b)
{
	static char out[OL_RPC_CAP];
	int32_t n = 0;
	uint32_t state = OL_RPC_EMPTY;
	char id[96];
	req_id(b, id, sizeof id);
	if (!b->rd(b->ctx, OFF(length), &n, sizeof n)) return -1;
	bool ok = n > 0 && n < OL_RPC_CAP && b->rd(b->ctx, OFF(output), out, (uint32_t)n);
	uint64_t ms = clock_ms(b) - b->wait_since_ms;
	++relay_n;
	if (!b->wr(b->ctx, OFF(state), &state, sizeof state)) return -1;
	b->waiting = 0;
	if (n == 0) { if (relay_loud(0)) NOTE(b, "relay: id=%s needs no reply (notification), %llu ms", id, (unsigned long long)ms); return 0; }
	if (!ok) return publish_error(b, -32603, n < 0 || n >= OL_RPC_CAP ? "menu rejected the request (invalid JSON-RPC, or its reply was too large)" : "menu reply could not be read");
	if (!put_response(b, out, (size_t)n)) return 0;
	if (relay_loud(ms > 2000)) NOTE(b, "relay: id=%s answered in %llu ms (%d bytes)", id, (unsigned long long)ms, (int)n);
	return 2;
}
/* No reply yet. After the timeout the client is answered with an error that says what the box looked like and why the tick is silent. */
static int relay_wait(struct ol_bridge *b, uint32_t state)
{
	uint64_t limit = (uint64_t)limit_ms(b) * (state == OL_RPC_HANDLING ? OL_BRIDGE_HANDLING_FACTOR : 1u);
	uint64_t waited = clock_ms(b) - b->wait_since_ms;
	if (waited < limit) return 0;
	char msg[360], why[200];
	why_text(b, why, sizeof why);
	snprintf(msg, sizeof msg, "menu did not answer within %llu s (mailbox %s: %s)%s", (unsigned long long)(waited / 1000u), state_name(state),
	         state == OL_RPC_PENDING ? "the menu tick is not taking requests" : state == OL_RPC_HANDLING ? "the request handler did not finish" :
	         state == OL_RPC_EMPTY ? "the request was dropped" : "mailbox in an unexpected state", why);
	/* A request the tick never took must not run later, on its own, when the tick wakes up: take it back (only while it is still PENDING). */
	if (state == OL_RPC_PENDING) {
		uint32_t now = 0, empty = OL_RPC_EMPTY;
		if (b->rd(b->ctx, OFF(state), &now, 4) && now == OL_RPC_PENDING) b->wr(b->ctx, OFF(state), &empty, 4);
	}
	b->waiting = 0;
	++relay_n;
	return publish_error(b, -32001, msg);
}
/* The box is busy with something else while a new request waits in the file. The menu's own traffic keeps changing the box (file
 * request, reply, empty again); a box that shows one and the same state for the whole timeout is not being served by the menu tick. */
static int relay_blocked(struct ol_bridge *b, uint32_t state, uint32_t kind)
{
	static char in[OL_RPC_CAP + 1];
	size_t n = 0;
	int64_t mt = 0;
	uint32_t sig = state << 8 | kind;
	if (!req_fetch(b, in, sizeof in, &n, &mt)) { b->busy_active = 0; b->busy_logged = 0; return 0; }
	uint64_t now = clock_ms(b);
	if (!b->busy_active || sig != b->busy_sig) { b->busy_active = 1; b->busy_since_ms = now; b->busy_sig = sig; b->busy_logged = 0; }
	uint64_t waited = now - b->busy_since_ms;
	if (waited < limit_ms(b)) {
		if (!b->busy_logged) { b->busy_logged = 1; NOTE(b, "relay: request waiting, mailbox busy (state %s kind %u)", state_name(state), kind); }
		return 0;
	}
	char msg[360], why[200];
	why_text(b, why, sizeof why);
	req_taken(b, in, n, mt);     /* this request is answered now: it is not served again */
	b->busy_active = 0; b->busy_logged = 0;
	snprintf(msg, sizeof msg, "menu mailbox busy for %llu s (state %s, kind %u): the menu tick is not freeing it%s",
	         (unsigned long long)(waited / 1000u), state_name(state), kind, why);
	++relay_n;
	return publish_error(b, -32002, msg);
}

int ol_bridge_step(struct ol_bridge *b)
{
	uint64_t magic = 0; uint32_t state = 0, kind = 0;
	if (!b->rd(b->ctx, OFF(magic), &magic, sizeof magic)) return -1;
	if (magic != OL_RPC_MAGIC) return -2;
	if (!b->rd(b->ctx, OFF(state), &state, sizeof state)) return -1;
	if (state != OL_RPC_EMPTY && !b->rd(b->ctx, OFF(kind), &kind, 4)) return -1;
	if (b->waiting) {
		if (state == OL_RPC_DONE && kind == OL_RPC_MCP) return relay_publish(b);
		return relay_wait(b, state);
	}
	if (state == OL_RPC_DONE && kind == OL_RPC_MCP) {
		/* reply to a relay that is gone: drop it, never publish */
		NOTE(b, "drop orphan reply kind %u", kind);
		state = OL_RPC_EMPTY;
		return b->wr(b->ctx, OFF(state), &state, sizeof state) ? 0 : -1;
	}
	/* a file reply (DONE, FS_RESP) belongs to the menu's own client and waits there until the menu tick takes it */
	if (state == OL_RPC_PENDING && kind == OL_RPC_FS_REQ) { b->busy_active = 0; return ol_bridge_fs(b); }
	if (state != OL_RPC_EMPTY) return relay_blocked(b, state, kind);
	b->busy_active = 0; b->busy_logged = 0;
	static char in[OL_RPC_CAP + 1];
	size_t n = 0;
	int64_t mt = 0;
	if (!req_fetch(b, in, sizeof in, &n, &mt)) return 0;
	/* input first, then kind, then state: the menu tick only looks at the box once it says PENDING, and by then it is a text frame */
	uint32_t nk = OL_RPC_MCP;
	if (!b->wr(b->ctx, OFF(input), in, (uint32_t)n + 1)) return -1;
	if (!b->wr(b->ctx, OFF(kind), &nk, 4)) return -1;
	state = OL_RPC_PENDING;
	if (!b->wr(b->ctx, OFF(state), &state, sizeof state)) return -1;
	req_taken(b, in, n, mt);
	b->waiting = 1; b->wait_since_ms = clock_ms(b);
	{ char id[96]; req_id(b, id, sizeof id); ++relay_n; if (relay_loud(0)) NOTE(b, "relay delivered id=%s, %u bytes", id, (unsigned)n); }
	return 1;
}

int ol_bridge_reset(struct ol_bridge *b)
{
	uint64_t magic = 0; uint32_t state = 0, kind = 0, changed = 0;
	b->waiting = 0; b->last_len = 0; b->last_mtime = 0; b->wait_since_ms = 0; b->busy_since_ms = 0; b->busy_active = 0; b->busy_logged = 0;
	if (!b->rd(b->ctx, OFF(magic), &magic, sizeof magic)) return -1;
	if (magic != OL_RPC_MAGIC) return -2;
	if (!b->rd(b->ctx, OFF(state), &state, 4) || !b->rd(b->ctx, OFF(kind), &kind, 4)) return -1;
	if (kind > OL_RPC_FS_RESP) {                /* not a frame kind at all: back to a plain, empty text box */
		uint32_t mcp = OL_RPC_MCP, empty = OL_RPC_EMPTY;
		NOTE(b, "bridge reset: box kind %u is invalid (state %s), box emptied", kind, state_name(state));
		if (!b->wr(b->ctx, OFF(state), &empty, 4) || !b->wr(b->ctx, OFF(kind), &mcp, 4)) return -1;
		return 1;
	}
	if (kind == OL_RPC_MCP && state != OL_RPC_EMPTY && state != OL_RPC_WRITING && state != OL_RPC_READING) {
		uint32_t empty = OL_RPC_EMPTY;          /* an exchange of a loader that is gone: nobody waits for it */
		NOTE(b, "bridge reset: stale text frame in state %s dropped", state_name(state));
		if (!b->wr(b->ctx, OFF(state), &empty, 4)) return -1;
		changed = 1;
	}
	if (kind == OL_RPC_FS_RESP && state != OL_RPC_DONE && state != OL_RPC_READING && state != OL_RPC_EMPTY) {
		/* A file reply the dead loader began but never finished: finish it as an error so the menu's file client is released. */
		NOTE(b, "bridge reset: unfinished file reply (state %s) completed as an error", state_name(state));
		if (fs_fail(b, "frame") < 0) return -1;
		changed = 1;
	}
	return (int)changed;
}

int ol_bridge_abort(struct ol_bridge *b, const char *why)
{
	if (!b->waiting) return 0;
	b->waiting = 0;
	return publish_error(b, -32003, why) == 2 ? 2 : 0;
}
