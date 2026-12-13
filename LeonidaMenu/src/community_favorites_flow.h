#ifndef COMMUNITY_FAVORITES_FLOW_H
#define COMMUNITY_FAVORITES_FLOW_H

#include "community_favorites.h"
#include <stdbool.h>

#define COMMUNITY_FAVORITES_FOLDER "/data/leonida/xml/favorites"
#define COMMUNITY_FAVORITES_MAX_FILES 200u
#define COMMUNITY_FAVORITES_FILENAME_CAP 256u /* includes NUL */

typedef enum {
	COMMUNITY_FAVORITES_FLOW_IDLE,
	COMMUNITY_FAVORITES_FLOW_BUSY,
	COMMUNITY_FAVORITES_FLOW_LISTED,
	COMMUNITY_FAVORITES_FLOW_LOADED,
	COMMUNITY_FAVORITES_FLOW_SAVED,
	COMMUNITY_FAVORITES_FLOW_BAD_SELECTION,
	COMMUNITY_FAVORITES_FLOW_BAD_XML,
	COMMUNITY_FAVORITES_FLOW_TOO_LARGE,
	COMMUNITY_FAVORITES_FLOW_LIST_FAILED,
	COMMUNITY_FAVORITES_FLOW_READ_FAILED,
	COMMUNITY_FAVORITES_FLOW_WRITE_FAILED,
	COMMUNITY_FAVORITES_FLOW_NO_FREE_NAME
} CommunityFavoritesFlowStatus;

/* Single menu-thread workflow. Starts return true when queued, false if busy
 * (leaving status intact) or invalid (sets status). Invoke tick once per menu
 * tick alongside the existing file-service delivery; it posts at most one
 * request and waits without spinning while the shared mailbox is busy. */
bool community_favorites_flow_reload(void);
bool community_favorites_flow_read(unsigned index);
bool community_favorites_flow_save(const CommunityFavorites* favorites);
void community_favorites_flow_tick(void);
CommunityFavoritesFlowStatus community_favorites_flow_status(void);

/* Last successful reload, in service order. A failed reload leaves it intact.
 * Names are borrowed until the next successful reload. Omitted counts only
 * eligible filenames beyond the visible limit. Saving does not reload. */
unsigned community_favorites_flow_count(void);
unsigned community_favorites_flow_omitted(void);
const char* community_favorites_flow_filename(unsigned index);

/* Borrowed result only while status is LOADED/SAVED respectively. An absent
 * XML name falls back to the filename, cut to the codec's label capacity.
 * Save snapshots the input and checks a fresh directory listing for collisions;
 * the file service has no exclusive-create, so external writers can still race. */
const CommunityFavorites* community_favorites_flow_loaded(void);
const char* community_favorites_flow_saved_filename(void);

#endif
