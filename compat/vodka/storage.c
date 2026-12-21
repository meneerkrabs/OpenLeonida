/* Trusted, serialized POSIX test host. The mod supplies a single filename,
 * never the directory, a path prefix, or an OS file descriptor. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200809L
#endif
#include "storage.h"
#include "internal.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int vw_private_dir(const char *path)
{
    int fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) || st.st_uid != geteuid() || (st.st_mode & 077)) {
        close(fd);
        return -1;
    }
    return fd;
}

static bool valid_name(const char *s)
{
    if (!s || !*s) return false;
    for (size_t i = 0; s[i]; ++i) {
        char c = s[i];
        if (i >= 63) return false;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-') continue;
        if (c != '.' || !i || s[i - 1] == '.') return false;
    }
    return true;
}

static bool regular(const struct stat *st)
{
    return S_ISREG(st->st_mode) && st->st_uid == geteuid() && st->st_nlink == 1 &&
           st->st_size >= 0 && st->st_size <= VW_FILE_LIMIT;
}

static bool read_file(const char *name, void *out, size_t cap, size_t *length, bool create)
{
    int root = vw_storage_root();
    if (!length) return false;
    *length = 0;
    if (root < 0 || !valid_name(name) || !out) return false;
    struct stat st;
    if (fstatat(root, name, &st, AT_SYMLINK_NOFOLLOW)) return create && errno == ENOENT;
    if (!regular(&st)) return false;
    int fd = openat(root, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    bool ok = !fstat(fd, &st) && regular(&st) && (size_t)st.st_size <= cap;
    size_t done = 0;
    while (ok && done < (size_t)st.st_size) {
        ssize_t n = read(fd, (char *)out + done, (size_t)st.st_size - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) ok = false;
        else done += (size_t)n;
    }
    char extra;
    if (ok && read(fd, &extra, 1) != 0) ok = false;
    if (close(fd) || !ok) return false;
    *length = done;
    return true;
}

bool vw_file_read(const char *name, void *out, size_t cap, size_t *length)
{
    return read_file(name, out, cap, length, false);
}

bool vw_file_write(const char *name, const void *data, size_t length)
{
    int root = vw_storage_root();
    if (root < 0 || !valid_name(name) || !data || length > VW_FILE_LIMIT) return false;
    struct stat st;
    if (fstatat(root, name, &st, AT_SYMLINK_NOFOLLOW) == 0) {
        if (!regular(&st)) return false;
    } else if (errno != ENOENT) return false;

    /* A stale stage file blocks writes rather than overwriting unknown data. */
    const char *stage = ".vw-stage";
    int fd = openat(root, stage, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    size_t done = 0;
    while (done < length) {
        ssize_t n = write(fd, (const char *)data + done, length - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        done += (size_t)n;
    }
    if (close(fd) || done != length || renameat(root, stage, root, name)) {
        unlinkat(root, stage, 0);
        return false;
    }
    return true;
}

static bool space(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static char fold(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + 'a' - 'A') : c;
}

static bool matches(const char *text, size_t n, const char *key, bool insensitive)
{
    if (strlen(key) != n) return false;
    if (!insensitive) return !memcmp(text, key, n);
    for (size_t i = 0; i < n; ++i)
        if (fold(text[i]) != fold(key[i])) return false;
    return true;
}

typedef struct {
    size_t size, start, end;
    char text[VW_FILE_LIMIT];
} Ini;

/* Last assignment wins. Remember the value span, not just its contents, so
 * updating a setting preserves unrelated lines, headings and comments. */
static Ini *load_ini(const char *name, const char *key, bool create)
{
    if (!valid_name(name) || !valid_name(key)) return NULL;
    Ini *ini = malloc(sizeof *ini);
    if (!ini) return NULL;
    char *s = ini->text;
    if (!read_file(name, s, sizeof ini->text, &ini->size, create) || memchr(s, 0, ini->size)) {
        free(ini);
        return NULL;
    }
    bool insensitive = !strcmp(name, "pandamart.ini");
    ini->start = ini->end = 0;
    size_t pos = ini->size >= 3 && !memcmp(s, "\xef\xbb\xbf", 3) ? 3 : 0;
    while (pos < ini->size) {
        size_t first = pos;
        while (pos < ini->size && s[pos] != '\n') ++pos;
        size_t end = pos++;
        while (first < end && space(s[first])) ++first;
        if (first == end || s[first] == '[' || s[first] == ';') continue;
        size_t eq = first;
        while (eq < end && s[eq] != '=' && s[eq] != '#') ++eq;
        if (eq == end || s[eq] != '=') continue;
        size_t last = eq;
        while (last > first && space(s[last - 1])) --last;
        if (!matches(s + first, last - first, key, insensitive)) continue;
        first = eq + 1;
        while (first < end && space(s[first])) ++first;
        last = first;
        while (last < end && s[last] != '#') ++last;
        while (last > first && space(s[last - 1])) --last;
        ini->start = first;
        ini->end = last;
    }
    return ini;
}

bool vw_ini_get(const char *name, const char *key, char *out, size_t cap)
{
    if (!out || !cap) return false;
    Ini *ini = load_ini(name, key, false);
    if (!ini) return false;
    size_t n = ini->end - ini->start;
    bool ok = ini->start && n < cap;
    if (ok) {
        memcpy(out, ini->text + ini->start, n);
        out[n] = 0;
    }
    free(ini);
    return ok;
}

bool vw_ini_set(const char *name, const char *key, const char *value)
{
    if (!value) return false;
    size_t n = strnlen(value, VW_FILE_LIMIT + 1);
    if (n > VW_FILE_LIMIT || strpbrk(value, "\r\n#") ||
        (n && (space(value[0]) || space(value[n - 1])))) return false;
    Ini *ini = load_ini(name, key, true);
    if (!ini) return false;
    char *s = ini->text;
    bool ok = false;
    if (ini->start) {
        size_t tail = ini->size - ini->end;
        if (ini->start + n + tail <= VW_FILE_LIMIT) {
            memmove(s + ini->start + n, s + ini->end, tail);
            memcpy(s + ini->start, value, n);
            ok = vw_file_write(name, s, ini->start + n + tail);
        }
    } else {
        size_t pos = ini->size, k = strlen(key);
        bool newline = pos && s[pos - 1] != '\n';
        if (pos + newline + k + 2 + n <= VW_FILE_LIMIT) {
            if (newline) s[pos++] = '\n';
            memcpy(s + pos, key, k);
            s[pos + k] = '=';
            memcpy(s + pos + k + 1, value, n);
            s[pos + k + 1 + n] = '\n';
            ok = vw_file_write(name, s, pos + k + 2 + n);
        }
    }
    free(ini);
    return ok;
}
