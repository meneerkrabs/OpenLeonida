#ifndef LEONIDA_VICEONLINE_MENU_H
#define LEONIDA_VICEONLINE_MENU_H
/* Misc > ViceOnline Menu of Leonida v0.6: pages 67 (ViceOnline Menu), 31 (Session options) and 229 (the
 * "!!!READ THIS!!!" note), 43 rows, same order, types, actions and arguments. Rows: tables/menu_viceonline.c.
 * Protocol analysis and evidence: parity/v06/viceonline-protocol.md.
 *
 * What works here: the session state machine over vo_net.h (create, join, leave), the v0.6 state record and
 * event stream (vo_wire.h), chat, the status rows, bring / teleport requests and the partner's map blip.
 * What does not: everything that needs the partner as a ped in the game (the "ghost"), see REPORT.md.
 *
 * Dynamic pages like the Self pages: page_items(), get_item() and tick_title() must ask this module before they
 * touch kPages[page] (ids above 63 alias low pages in the get_item() mask). */
#include "types.h"

#define OL_VICEONLINE_PAGE 143           /* v0.6 p67  ViceOnline Menu */
#define OL_VICEONLINE_OPTIONS_PAGE 144   /* v0.6 p31  Session options */
#define OL_VICEONLINE_NOTE_PAGE 145      /* v0.6 p229 !!!READ THIS!!! */
/* 146..148 are assigned to this area and unused. */

typedef struct ViceOnlinePageRow {
	uint8_t page;
	uint8_t count;
	const char* title;
	const MenuItem* items;
} ViceOnlinePageRow;

extern const ViceOnlinePageRow kViceOnlinePages[3];
extern const MenuItem kViceOnline[23];
extern const MenuItem kViceOnlineOptions[20];
extern const MenuItem kViceOnlineNote[5];

int viceonline_menu_page(int32_t page);
int32_t viceonline_menu_count(int32_t page);
int viceonline_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* viceonline_menu_title(int32_t page);
/* Script-thread action consumes a known row even when its effect fails. Pad uses the one-entry mailbox. */
bool viceonline_menu_action(int32_t page, uint8_t action, int32_t arg);
int viceonline_menu_enqueue(int32_t page, uint8_t action, int32_t arg);
void viceonline_menu_tick(void);
int viceonline_effects_action(int32_t page, uint8_t action, int32_t arg);
void viceonline_effects_tick(void);
void viceonline_set_teleport_busy(int busy); /* script-thread input before each tick */
void viceonline_set_osk_blocked(int blocked); /* script-thread input before each tick */
int viceonline_osk_busy(void);                /* other script-thread keyboard owners */

/* Session options (v0.6 p31). Defaults are the v0.6 .data values. */
extern int32_t g_voHostWorld;        /* Host the world              v0.6 0x119474 = 1 */
extern int32_t g_voSyncArea;         /* Sync area (peds + traffic)  v0.6 0x119478 = 1 */
extern int32_t g_voSharedRadius;     /* Shared world up to (m)      v0.6 0x119fa8 = 500, 100..1000 step 50 */
extern int32_t g_voFriendlyFire;     /* Friendly fire               v0.6 0x16282c (bss) */
extern int32_t g_voAcceptTeleport;   /* Accept teleport requests    v0.6 0x1196fc = 1 */
extern int32_t g_voNameTag;          /* Show name tag               v0.6 0x119780 = 1 */
extern int32_t g_voMapBlip;          /* Show map blip               v0.6 0x11977c = 1 */
extern int32_t g_voShareWaypoint;    /* Share waypoint              v0.6 0x11978c = 1 */
extern int32_t g_voStatusBar;        /* Status bar                  v0.6 0x119640 = 1 */
extern int32_t g_voDebugOverlay;     /* Debug overlay               v0.6 0x16d6d4 (bss) */
extern int32_t g_voSyncEngine;       /* Sync engine                 v0.6 0x162c90 (bss) */

/* Read-only texts behind the type 5 rows (v0.6 keeps the same 0x40 byte buffers at 0x119480..0x1196b0). */
extern char g_voTextStatus[64], g_voTextNick[64], g_voTextHost[64], g_voTextId[64], g_voTextName[64];
extern char g_voTextPlayer[2][64], g_voTextPartner[48], g_voTextPartnerInfo[48];
extern uint32_t g_voTextRev;         /* +1 whenever one of these texts changed: the caller bumps g_rev */

/* Session state for the rest of the menu and for tests. */
enum { VO_OFFLINE = 0, VO_OPENING = 1, VO_WAITING = 4, VO_PLAYING = 6, VO_FAILED = 9 };
extern int32_t g_voState;
extern uint32_t g_voSessionId;
extern int32_t g_voPeerHere;         /* 1 while records of the partner arrive */
extern float g_voPeerPos[3];         /* the partner's last position (metres) */
extern float g_voPeerVel[3];
extern int32_t g_voPeerRtt;          /* milliseconds, -1 = not measured */
extern char g_voPeerNick[24];
extern uint32_t g_voRecvFrames, g_voSentFrames, g_voBadFrames;

/* Notifications the session code raised (v0.6 shows them through FUN_0014c039); newest text + a counter. */
extern char g_voNote[112];
extern uint32_t g_voNoteSeq;

/* The requested name tag for this frame (v0.6 projects it over the ghost's head): valid when the partner is
 * here, the toggle is on and the partner is closer than 400 m. Drawing it is the integrator's job. */
extern int32_t g_voTagOn;
extern float g_voTagPos[3];

/* A teleport of the local player the session code asks for (Teleport to player, or an accepted "Bring player
 * here"). Returns 1 once per request and fills out[3]; the caller runs its own teleport (tp_start_floor). */
int viceonline_take_teleport(float out[3]);

/* Direct entry points behind the keyboard dialogs (also what a host test or an MCP tool calls). */
int viceonline_set_nick(const char* text);                     /* 0 = empty after cleaning */
int viceonline_create(const char* name, const char* password);
int viceonline_join(uint32_t id, const char* password);
void viceonline_leave(void);
int viceonline_chat(const char* text);                         /* 0 = not sent (no player connected) */

/* MCP tool vo_session: the RPC thread files the request, the script tick runs it (thread-safe entry). */
#define VO_MCP_CREATE 1u
#define VO_MCP_JOIN 2u
#define VO_MCP_LEAVE 3u
#define VO_MCP_CHAT 4u
int viceonline_mcp_request(uint32_t kind, uint32_t id, const char *a, const char *b); /* 0 = busy */
int viceonline_mcp_result(void);                                /* 1 done, -1 refused, 0 nothing yet */
#endif
