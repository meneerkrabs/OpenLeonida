/* File <-> menu mailbox relay for the resident loader. rd/wr address the mailbox by offset. For text frames the
 * relay never produces an answer itself: a response file only appears after the menu tick moved the box to DONE.
 * File-service frames the menu posted (root != NULL) are served by the loader itself. */
#ifndef OL_BRIDGE_H
#define OL_BRIDGE_H
#include <stdbool.h>
#include <stdint.h>
struct ol_bridge {
	bool (*rd)(void *ctx, uint64_t off, void *buf, uint32_t len);
	bool (*wr)(void *ctx, uint64_t off, const void *buf, uint32_t len);
	void *ctx; const char *dir;
	int waiting; uint32_t last_len; char last[4096];
	/* File service: every requested path is resolved under root (on the console "/"); NULL = no file service. */
	const char *root;
	/* Optional diagnostics: one line per served file request (NULL = silent). */
	void (*note)(const char *msg);
};
/* 0 idle, 1 request delivered, 2 response published, -1 target unreadable, -2 no mailbox at that address */
int ol_bridge_step(struct ol_bridge *b);
#endif
