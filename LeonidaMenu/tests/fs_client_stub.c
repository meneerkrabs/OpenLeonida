/* Host stand-in for the menu-side file client (fs_client.h): the same three calls against the real filesystem, with
 * every path resolved under $OL_FS_ROOT. By default the callback runs inline (inside ol_fs_read/ol_fs_write); with
 * fs_stub_defer set the request is parked and finished by fs_stub_deliver(), which is how the menu sees it (fs_client.c:
 * the result arrives on a later tick). Test only: the menu links fs_client.c. */
#include "fs_client.h"
#include <fcntl.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define STUB_CAP 16384
int fs_stub_defer;              /* 1: park the request until fs_stub_deliver() */
int fs_stub_busy;               /* a parked request is outstanding */
int fs_stub_calls;              /* calls taken */
const char* fs_stub_fail;       /* when set, the next call fails with this error and nothing touches the disk; then reset */
OlFsResult fs_stub_last;        /* the result handed to the last callback (data not kept) */

static unsigned char bytes[STUB_CAP];   /* the bytes of a read, also what a parked callback hands out later */
static OlFsDone parked_done;
static void* parked_user;
static OlFsResult parked;
static char root[1024];

static void init(void)
{
	if (*root) return;
	const char* r = getenv("OL_FS_ROOT");
	if (!r || !*r || strlen(r) >= sizeof root - 2) exit(9);
	strcpy(root, r);
	while (strlen(root) > 1 && root[strlen(root) - 1] == '/') root[strlen(root) - 1] = 0;
}

/* root + path; refuses a path that is not absolute printable ASCII or that contains a ".." component */
static int resolve(char* out, size_t cap, const char* path)
{
	if (!path || path[0] != '/') return 0;
	for (const char* p = path; *p; ++p)
		if ((unsigned char)*p < 0x20 || (unsigned char)*p > 0x7e) return 0;
	for (const char* p = strstr(path, ".."); p; p = strstr(p + 2, ".."))
		if ((p == path || p[-1] == '/') && (p[2] == 0 || p[2] == '/')) return 0;
	int n = snprintf(out, cap, "%s%s", root, path);
	return n > 0 && (size_t)n < cap;
}

/* the loader creates missing directories of a write: so does the stub */
static void mkdirs(char* file)
{
	for (char* p = file + strlen(root) + 1; *p; ++p) {
		if (*p == '/') {
			*p = 0;
			mkdir(file, 0777);
			*p = '/';
		}
	}
}

/* Records the result and hands it to the callback now, or parks it (the data bytes stay in their static buffer). */
static void finish(OlFsDone done, void* user, const OlFsResult* r)
{
	fs_stub_last = *r;
	fs_stub_last.data = 0;
	if (fs_stub_defer) {
		parked = *r;
		parked_done = done;
		parked_user = user;
		fs_stub_busy = 1;
		return;
	}
	done(r, user);
}

void fs_stub_deliver(void)
{
	OlFsDone done = parked_done;
	void* user = parked_user;
	fs_stub_busy = 0;
	parked_done = 0;
	if (done) done(&parked, user);
}

bool ol_fs_read(const char* path, unsigned offset, unsigned max, OlFsDone done, void* user)
{
	OlFsResult r = {false, "open", 0, 0, 0};
	char file[2048];
	++fs_stub_calls;
	if (fs_stub_fail) { r.error = fs_stub_fail; fs_stub_fail = 0; finish(done, user, &r); return true; }
	init();
	FILE* f = resolve(file, sizeof file, path) ? fopen(file, "rb") : 0;
	if (!f) { finish(done, user, &r); return true; }
	struct stat st;
	unsigned total = (unsigned)(fstat(fileno(f), &st) == 0 ? st.st_size : 0);
	if (offset && fseek(f, (long)offset, SEEK_SET)) { r.error = "offset"; fclose(f); finish(done, user, &r); return true; }
	unsigned room = max < STUB_CAP ? max : STUB_CAP;
	size_t n = fread(bytes, 1, room, f);
	int bad = ferror(f);
	fclose(f);
	if (bad) { r.error = "read"; finish(done, user, &r); return true; }
	r.ok = true; r.error = 0; r.len = (unsigned)n; r.total = total; r.data = n ? bytes : 0;
	finish(done, user, &r);
	return true;
}

bool ol_fs_write(const char* path, const unsigned char* data, unsigned len, unsigned offset, bool truncate, OlFsDone done, void* user)
{
	OlFsResult r = {false, "open", 0, 0, 0};
	char file[2048];
	++fs_stub_calls;
	if (fs_stub_fail) { r.error = fs_stub_fail; fs_stub_fail = 0; finish(done, user, &r); return true; }
	init();
	if (!resolve(file, sizeof file, path)) { r.error = "path"; finish(done, user, &r); return true; }
	mkdirs(file);
	int fd = open(file, O_WRONLY | O_CREAT | (truncate && !offset ? O_TRUNC : 0), 0666);
	if (fd < 0) { finish(done, user, &r); return true; }
	if (offset && lseek(fd, offset, SEEK_SET) < 0) { r.error = "seek"; close(fd); finish(done, user, &r); return true; }
	ssize_t n = write(fd, data, len);
	if (n < 0 || (unsigned)n != len) { r.error = "write"; close(fd); finish(done, user, &r); return true; }
	struct stat st;
	unsigned total = (unsigned)(fstat(fd, &st) == 0 ? st.st_size : 0);
	close(fd);
	r.ok = true; r.error = 0; r.len = len; r.total = total;
	finish(done, user, &r);
	return true;
}

/* Same contract as the loader's list: files only, each name NUL-terminated, strcmp order; the names are the payload. */
static int list_cmp(const void* a, const void* b) { return strcmp(*(char* const*)a, *(char* const*)b); }
bool ol_fs_list(const char* path, OlFsDone done, void* user)
{
	OlFsResult r = {false, "open", 0, 0, 0};
	char dir[2048];
	++fs_stub_calls;
	if (fs_stub_fail) { r.error = fs_stub_fail; fs_stub_fail = 0; finish(done, user, &r); return true; }
	init();
	if (!resolve(dir, sizeof dir, path)) { r.error = "path"; finish(done, user, &r); return true; }
	DIR* d = opendir(dir);
	if (!d) { finish(done, user, &r); return true; }
	char** names = 0;
	unsigned n = 0, cap = 0, used = 0, bad = 0;
	const struct dirent* e;
	while (!bad && (e = readdir(d))) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		int is_dir = e->d_type == DT_DIR;
		if (e->d_type == DT_UNKNOWN) {
			char full[2560];
			struct stat st;
			snprintf(full, sizeof full, "%s/%s", dir, e->d_name);
			is_dir = stat(full, &st) == 0 && S_ISDIR(st.st_mode);
		}
		if (is_dir) continue;
		size_t len = strlen(e->d_name) + 1;
		if (used + len > STUB_CAP) { bad = 1; break; }             /* the loader refuses a result that overflows one frame */
		if (n == cap) {
			unsigned bigger = cap ? cap * 2 : 32;
			char** grown = realloc(names, bigger * sizeof *grown);
			if (!grown) { bad = 1; break; }
			names = grown; cap = bigger;
		}
		names[n] = malloc(len);
		if (!names[n]) { bad = 1; break; }
		memcpy(names[n], e->d_name, len);
		++n; used += (unsigned)len;
	}
	closedir(d);
	if (bad) {
		for (unsigned i = 0; i < n; ++i) free(names[i]);
		free(names);
		r.error = "frame"; finish(done, user, &r); return true;
	}
	qsort(names, n, sizeof *names, list_cmp);
	unsigned char* out = bytes;
	for (unsigned i = 0; i < n; ++i) { size_t len = strlen(names[i]) + 1; memcpy(out, names[i], len); out += len; free(names[i]); }
	free(names);
	r.ok = true; r.error = 0; r.len = used; r.total = used; r.data = used ? bytes : 0;
	finish(done, user, &r);
	return true;
}
void ol_fs_tick(void) {}
bool ol_fs_busy(void) { return fs_stub_busy != 0; }
