/* Misc > ViceOnline Menu, from the Leonida v0.6 row records (menu ELF page table at file offset 0xbf400:
 * page 67 = 23 rows at vaddr 0xc70a0, page 31 = 20 rows at vaddr 0xc1e10, page 229 = dynamic, no records).
 * Same row order, types, action/argument pairs and labels as v0.6 (scratch/v06-areas/viceonline.json).
 *
 * Types: 0 = command, 1 = subpage, 2 = toggle, 3 = slider, 5 = read-only text, 6 = header.
 * Slider range read from the record at 0xc1e10 + 3 * 0x40: min 100, max 1000, step 50 (bytes 64 00 00 00,
 * e8 03 00 00, 32 00 00 00 at +0x18), value pointer 0x119fa8 with .data value 500.
 * The two constant texts under Privacy are the v0.6 strings at .rodata 0xd6266 and 0xdce52.
 *
 * "effect:" comments say what a row does in this port; "needs" means it is a request only. No game address is
 * used in this file. */
#include "tables.h"
#include "viceonline_menu.h"

/* v0.6 p67 */
const MenuItem kViceOnline[23] __attribute__((section(".table.kViceOnline"), used)) = {
    {.type = 1, .page = OL_VICEONLINE_NOTE_PAGE, .label = "!!!READ THIS!!!"},
    {.type = 6, .label = "Session"},
    {.type = 5, .label = "Status", .text = g_voTextStatus}, /* effect: session state text */
    {.type = 0, .action = 57, .arg = 101, .label = "Create session (name, password)"}, /* effect: keyboard, then vo_net_open(create) */
    {.type = 0, .action = 57, .arg = 105, .label = "Join session (ID, password)"}, /* effect: keyboard, then vo_net_open(join) */
    {.type = 0, .action = 57, .arg = 103, .label = "Leave session"}, /* effect: vo_net_close */
    {.type = 5, .label = "Session name", .text = g_voTextName},
    {.type = 5, .label = "Session ID (give it to friends)", .text = g_voTextId},
    {.type = 6, .label = "Chat"},
    {.type = 0, .action = 57, .arg = 106, .label = "Send message"}, /* effect: keyboard, then event 0x730 */
    {.type = 6, .label = "Players"},
    {.type = 5, .label = "Host", .text = g_voTextHost},
    {.type = 5, .label = "Player 1", .text = g_voTextPlayer[0]},
    {.type = 5, .label = "Player 2", .text = g_voTextPlayer[1]},
    {.type = 6, .label = "You"},
    {.type = 5, .label = "Nickname", .text = g_voTextNick},
    {.type = 0, .action = 57, .arg = 100, .label = "Change nickname"}, /* effect: keyboard, cleaned like v0.6 */
    {.type = 0, .action = 57, .arg = 4, .label = "Use console name"}, /* effect: needs a console run; command 4, probe and sanitiser are built (lr_console_command4/lr_console_probe/lr_console_sanitize, name at +0x14c); needs a call from viceonline_menu.c case 4 (built in loose_rows.c) */
    {.type = 6, .label = "Options"},
    {.type = 1, .page = OL_VICEONLINE_OPTIONS_PAGE, .label = "Session options"},
    {.type = 6, .label = "Privacy"},
    {.type = 5, .label = "Sessions are not listed", .text = "ID + password only"},
    {.type = 5, .label = "Your IP address", .text = "visible to players in your session"},
};

/* v0.6 p31 */
const MenuItem kViceOnlineOptions[20] __attribute__((section(".table.kViceOnlineOptions"), used)) = {
    {.type = 6, .label = "World"},
    {.type = 2, .label = "Host the world", .value = &g_voHostWorld}, /* effect: needs the 0x17ee34.c role transition plus authority for time, weather and population */
    {.type = 2, .label = "Sync area (peds + traffic)", .value = &g_voSyncArea}, /* effect: needs channel 0x45 encode/decode and lifecycle for mirrored peds and vehicles (0x17ee34.c) */
    {.type = 3, .label = "Shared world up to (m)", .value = &g_voSharedRadius, .min = 100, .max = 1000, .step = 50}, /* effect: needs the 0x17ee34.c radius consumer and out-of-range retirement for mirrored entities */
    {.type = 2, .label = "Friendly fire", .value = &g_voFriendlyFire}, /* effect: needs ghost identity and a verified damage event/ownership gate around 0x13b821.c DAT_0026282c */
    {.type = 6, .label = "Teleport"},
    {.type = 0, .action = 57, .arg = 1, .label = "Teleport to player"}, /* effect: teleport request to the partner's last position */
    {.type = 0, .action = 57, .arg = 2, .label = "Bring player here"}, /* effect: event 0x720 with our position */
    {.type = 2, .label = "Accept teleport requests", .value = &g_voAcceptTeleport}, /* effect: gates event 0x720 */
    {.type = 6, .label = "On screen"},
    {.type = 2, .label = "Show name tag", .value = &g_voNameTag}, /* effect: needs 0x175d31.c world-to-screen head projection plus visible UI draw and clear; test_name_tag_request only exercises position publication */
    {.type = 2, .label = "Show map blip", .value = &g_voMapBlip}, /* effect: blip natives at the partner's position */
    {.type = 2, .label = "Share waypoint", .value = &g_voShareWaypoint}, /* effect: 0x15cca6.c VMA 0x5cca6; 0x188c7a.c LAB_0018b345 (0x8b345); 0x175d31.c receives 0x710; test_waypoint_share */
    {.type = 2, .label = "Status bar (top of the screen)", .value = &g_voStatusBar}, /* effect: needs renderer, visibility lifecycle and the status/ping colour consumer of 0x13b821.c DAT_00219640 */
    {.type = 6, .label = "Connection"},
    {.type = 5, .label = "Player", .text = g_voTextPartner},
    {.type = 5, .label = "Player fps / version", .text = g_voTextPartnerInfo}, /* effect: 0x188c7a.c (VMA 0x88c7a) record +0x142/+0x144; 0x13b821.c (VMA 0x3b821) info row; test_peer_fps_version */
    {.type = 6, .label = "Debug"},
    {.type = 2, .label = "Debug overlay", .value = &g_voDebugOverlay}, /* effect: needs the draw path and packet age/ghost-error/RTT fields formatted in 0x175d31.c DAT_0026d6d4 branch */
    {.type = 2, .label = "Sync engine (set by the session)", .value = &g_voSyncEngine}, /* effect: needs negotiated channel-0x45 engine state and ownership of the session-controlled value (0x17ee34.c) */
};

/* v0.6 p229 has no row records (page table entry 229 = {0, 0}): v0.6 draws it as one text block from the string
 * list at .data.rel.ro vaddr 0xd1850 ("# ", title, "\n", sentence, "\n\n> ", sentence, "\n\n- ", sentence, "\n- ",
 * sentence, "\n"). The five sentences are copied from that list; here each one is a read-only row, because the
 * open menu has no text-block page. They are not v0.6 rows and are not counted as ported rows. */
const MenuItem kViceOnlineNote[5] __attribute__((section(".table.kViceOnlineNote"), used)) = {
    {.type = 5, .label = "ViceOnline is a test version", .text = ""},
    {.type = 5, .label = "It is made for exploring the world with a friend. It is not a full online mode.", .text = ""},
    {.type = 5, .label = "Yes, we know: it does not work perfectly. Animations and other things are not fully synchronised.", .text = ""},
    {.type = 5, .label = "Do not post bugs or ideas about ViceOnline.", .text = ""},
    {.type = 5, .label = "We have no plans to develop it further for now.", .text = ""},
};

const ViceOnlinePageRow kViceOnlinePages[3] __attribute__((section(".table.kViceOnlinePages"), used)) = {
    {OL_VICEONLINE_PAGE, 23, "ViceOnline Menu", kViceOnline},
    {OL_VICEONLINE_OPTIONS_PAGE, 20, "Session options", kViceOnlineOptions},
    {OL_VICEONLINE_NOTE_PAGE, 5, "!!!READ THIS!!!", kViceOnlineNote},
};
