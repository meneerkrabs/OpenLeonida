#ifndef VICEWAVE_VODKA_STORAGE_H
#define VICEWAVE_VODKA_STORAGE_H
#include <stdbool.h>
#include <stddef.h>

/* Vicewave extensions, NOT ViceHook exports. One private directory per mod,
 * single ASCII filenames only. A successful read never truncates. */
#define VW_FILE_LIMIT (128u * 1024u)
bool vw_file_read(const char *name, void *out, size_t cap, size_t *length);
bool vw_file_write(const char *name, const void *data, size_t length);
/* Global keys as in v7: section headings are decorative. NUL-terminated
 * strings. No environment changes, expansion, price parsing or save access. */
bool vw_ini_get(const char *name, const char *key, char *out, size_t cap);
bool vw_ini_set(const char *name, const char *key, const char *value);
#endif
