#ifndef LEONIDA_SETTINGS_H
#define LEONIDA_SETTINGS_H
/* Settings page: every toggle, slider and list of the menu is saved to and loaded from /data/openleonida/config.json
 * through the file client (fs_client.h). The set is derived from the menu tables at run time; the JSON builder and
 * parser are pure functions of rows and bytes (no game access, host-tested by tests/test_settings.py). */
#include <stdbool.h>
#include <stdint.h>
#include "types.h"

#define OL_SETTINGS_PATH "/data/openleonida/config.json"

/* run_action ids of the two Settings rows (pad.c); the existing ids are not renumbered. */
enum { OL_ACTION_SETTINGS_SAVE = 200, OL_ACTION_SETTINGS_LOAD = 201 };

/* ---- pure functions -------------------------------------------------------------------------------------------------- */

/* A setting is a row of type 2 (toggle), 3 (slider) or 4 (list) with a value pointer and a label. Writes the first
 * max of them, in table order (page by page, row by row; a page without rows is skipped) to out. Returns how many
 * the tables hold, which may exceed max. */
unsigned settings_collect(const MenuPage* pages, unsigned page_count, const MenuItem** out, unsigned max);
unsigned settings_collect_menu(const MenuItem** out, unsigned max);

/* The value a row takes from the file: clamped to [min, max]; a row with min == max == 0 takes it unchanged. */
int32_t settings_clamp(const MenuItem* row, int32_t value);

/* Serializes rows[0..n) as one flat JSON object {"<label>":<int>,...} in that order (quotes and backslashes of a
 * label escaped) and NUL-terminates it when it fits. Returns the length in bytes, 0 when it does not fit in cap. */
unsigned settings_build_json(const MenuItem* const* rows, unsigned n, char* out, unsigned cap);

/* Parses len bytes of such an object and stores every value whose key is the label of one of rows[0..n), through
 * settings_clamp. Keys that match no row are ignored. Nothing is stored unless the whole text is a flat object of
 * integers. Returns the number of values stored, -1 for a malformed text. */
int settings_apply_json(const MenuItem* const* rows, unsigned n, const char* json, unsigned len);

/* ---- menu side (teleport.c calls settings_tick every tick; pad.c the other two) -------------------------------------- */

/* Once per game session: when the menu is ready, reads the saved file. It is applied only when the file's own
 * "Load on start" value is on (a new session starts with the toggle off, so the file has to decide). */
void settings_tick(void);

/* Start writing all settings to the file (replacing it) / reading and applying it. The status row reports the
 * outcome on a later tick. Return 1 when the request was posted, 0 when another one is outstanding ("Busy"). */
int settings_save(void);
int settings_load(void);

#endif
