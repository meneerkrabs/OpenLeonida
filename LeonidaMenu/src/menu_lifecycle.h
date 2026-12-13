#ifndef OL_MENU_LIFECYCLE_H
#define OL_MENU_LIFECYCLE_H
/* Local to this instance. This is not a loader flag or an RPC endpoint. */
int ol_menu_ready(void);
unsigned ol_menu_tick_count(void);
/* In-process, fixed-size status-only channel. One outstanding request. */
int ol_status_submit(const char *challenge,unsigned length);
int ol_status_take(char out[33]);
/* Caller owns a 33-byte output buffer. No file or debugger access. */
int ol_menu_status_reply(const char *challenge, unsigned length, char out[33]);
void ol_menu_tick_completed(void);
#endif
