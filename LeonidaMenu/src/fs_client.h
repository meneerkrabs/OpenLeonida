#ifndef LEONIDA_FS_CLIENT_H
#define LEONIDA_FS_CLIENT_H
/* Asynchronous file access for the menu: a request is posted into the mailbox, the resident loader performs it
 * (LeonidaLoader/source/bridge.c) and the result is delivered on a later menu tick. Never blocks the game. */
#include <stdbool.h>
#include <stdint.h>

typedef struct {
	bool ok;
	const char* error;             /* ok == false: "busy", "frame", "path", "open", "offset", "write", "seek" or NULL when unknown */
	const unsigned char* data;     /* ok == true on a read: the bytes, valid until the callback returns */
	unsigned len;                  /* bytes returned */
	unsigned total;                /* file size after the operation */
} OlFsResult;

typedef void (*OlFsDone)(const OlFsResult* result, void* user);

/* Read at most max bytes of path from offset. Returns false when another request is outstanding (result.error
 * "busy" is not reported: nothing was sent) or the frame does not fit. Paths are absolute and ASCII. */
bool ol_fs_read(const char* path, unsigned offset, unsigned max, OlFsDone done, void* user);
/* Write len bytes at offset; with truncate and offset 0 the file is replaced, otherwise created if missing. */
bool ol_fs_write(const char* path, const unsigned char* data, unsigned len, unsigned offset, bool truncate, OlFsDone done, void* user);
/* Entry names of a directory, files only, each NUL-terminated, in strcmp order. On success result.data is that
 * payload (result.len its byte length incl. NULs, 0 for an empty directory, valid until the callback returns) and
 * result.total equals result.len. Errors: "open" when the directory cannot be opened, "path" for an unsafe path. */
bool ol_fs_list(const char* path, OlFsDone done, void* user);
/* Called once per menu tick from the tick path; delivers at most one finished result. */
void ol_fs_tick(void);
bool ol_fs_busy(void);

#endif
