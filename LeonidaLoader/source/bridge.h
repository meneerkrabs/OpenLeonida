/* File <-> menu mailbox relay for the resident loader. rd/wr address the mailbox by offset. For text frames the
 * relay never produces an answer of the menu itself: a response file only carries a menu reply after the menu tick moved
 * the box to DONE. The one thing the relay answers on its own is a failure: a request the menu did not answer in time
 * gets a JSON-RPC error with the request's id, so a client never waits on silence.
 * File-service frames the menu posted (root != NULL) are served by the loader itself. */
#ifndef OL_BRIDGE_H
#define OL_BRIDGE_H
#include <stdbool.h>
#include <stdint.h>
/* How long a delivered text request may sit in the box before the relay gives up (box still PENDING: the menu tick never
 * took it). A request the menu did start (HANDLING) gets OL_BRIDGE_HANDLING_FACTOR times as long. */
#define OL_BRIDGE_TIMEOUT_MS 5000u
#define OL_BRIDGE_HANDLING_FACTOR 4u
struct ol_bridge {
	bool (*rd)(void *ctx, uint64_t off, void *buf, uint32_t len);
	bool (*wr)(void *ctx, uint64_t off, const void *buf, uint32_t len);
	void *ctx; const char *dir;
	int waiting; uint32_t last_len; char last[4096];
	/* File service: every requested path is resolved under root (on the console "/"); NULL = no file service. */
	const char *root;
	/* Optional diagnostics: one line per served file request (NULL = silent). */
	void (*note)(const char *msg);
	/* Relay timeout: 0 = OL_BRIDGE_TIMEOUT_MS. */
	uint32_t timeout_ms;
	/* Time source in milliseconds for the timeout; NULL = CLOCK_MONOTONIC. Host tests inject a fake clock. */
	uint64_t (*now_ms)(void);
	/* Relay state: when the request in flight was delivered. */
	uint64_t wait_since_ms;
	/* Optional: why the menu is silent (the loader's tick watchdog verdict, "" when it has none). Appended to the error text. */
	const char *(*why)(void);
	/* Relay state: modification time of the request file last taken. The same text with a newer mtime is a new request
	 * (a client retrying after an error answer), the same text with the same mtime is the one already served. */
	int64_t last_mtime;
	/* Relay state: how long the box has shown the same state while no request of ours is in flight (stuck-box detection). */
	uint64_t busy_since_ms; uint32_t busy_sig; int busy_active, busy_logged;
};
/* 0 idle, 1 request delivered, 2 response published (an error answer included), -1 target unreadable, -2 no mailbox at that address */
int ol_bridge_step(struct ol_bridge *b);
/* Bring the mailbox to a known state when the relay (re)starts, so the half-finished exchange of an earlier loader cannot linger:
 *   - a text frame (kind MCP) in any state but EMPTY is nobody's request any more: the box is emptied;
 *   - a file frame the menu posted (FS_REQ) stays: the relay serves it;
 *   - a file reply (FS_RESP) the dead loader never finished (state not DONE/READING/EMPTY) is completed with a "frame" error,
 *     so the menu's file client is released instead of waiting for ever;
 *   - a kind outside the enum is repaired to MCP with an empty box.
 * Also clears the relay's own in-flight state. Returns 1 when something was changed, 0 when the box was fine, -1 unreadable,
 * -2 no mailbox. */
int ol_bridge_reset(struct ol_bridge *b);
/* The relay is going away (game gone, mailbox lost) while a client waits: answer it with an error carrying why instead of
 * leaving it to its own timeout. 2 when an answer was published, 0 when no request was in flight or it could not be written. */
int ol_bridge_abort(struct ol_bridge *b, const char *why);
#endif
