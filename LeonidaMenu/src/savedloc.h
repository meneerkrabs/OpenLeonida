#ifndef LEONIDA_SAVEDLOC_H
#define LEONIDA_SAVEDLOC_H
/* Teleport > Saved locations: the saved teleport files of Leonida v0.6 (the XML files in /data/leonida/xml/teleports),
 * read through the resident loader's file service. One request in flight at a time; the folder state machine
 * is driven by savedloc_tick() from the menu tick. No game access except through the caller. */
#include <stdbool.h>
#define SAVEDLOC_NAME 64
#define SAVEDLOC_MAX 64
#define SAVEDLOC_PATH "/data/leonida/xml/teleports"
typedef struct { char name[SAVEDLOC_NAME]; float x, y, z; } SavedLoc;
/* Pure: every <Location ... x= y= z= ...> in buf (len bytes, need not be NUL-terminated). Returns how many were
 * stored (at most max); locations without numeric x, y and z are skipped. */
int savedloc_parse(const char* buf, unsigned len, SavedLoc* out, unsigned max);
/* Folder state machine. Rows of the page: 0 = "Save current location", 1 = "Reload folder", 2..n+1 = locations,
 * then a status row. */
/* Save current location (Leonida v0.6): asks "Location name", then "Author (your name)" on the game's keyboard,
 * then writes /data/leonida/xml/teleports/<name>.xml and reloads the folder. The keyboard is polled by the menu
 * tick (savedloc_tick). Returns 1 when the name prompt is open. */
int savedloc_save_begin(float x, float y, float z);
void savedloc_tick(void);
bool savedloc_osk_busy(void);
void savedloc_reset(void);
/* Delivery rides on the menu tick (ol_rpc_tick in tick_rpc.c); there is no separate savedloc tick. */
int savedloc_reload(void);          /* 1 when a listing was posted, 0 when busy */
int savedloc_ready(void);           /* 1 once the last listing finished */
int savedloc_count(void);           /* rows of the page, always >= 1 */
int savedloc_get(int row, SavedLoc* out);   /* 1 when the row is a location */
const char* savedloc_status(void);  /* text for the status row */
#endif
