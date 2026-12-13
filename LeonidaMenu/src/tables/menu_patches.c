/* Misc > VI-Patches Menu (v0.6 p192), Overlay Menu (v0.6 p227) and Mission Replay (v0.6 p215),
   hand written from the v0.6 row dump (scratch/v06-areas/patches.json, the tree
   parity/v06/rea/leonida06-menu-tree.txt lines 960-986) and the v0.6 ELF: same page order, same
   row order, same types, the same action/argument pairs and labels.
 *
 * Types follow the shared MenuItem layout: 0 = command (action runs on X), 1 = subpage,
   2 = toggle on its own global, 4 = choice list (names, own global), 5 = read-only text.
 * The choice strings are the v0.6 lists read from the image with tools/v06_row_metadata.py
 * (--page 192 / --page 227: .data.rel.ro names arrays, every list static); p215 has no static
   records, its rows are recovered from FUN_001a09f705 (see patches_menu.h).
 *
 * Page ids: see patches_menu.h.  No game address is written from this file; rows whose effect
   lives in the v0.6 loader say what is missing ("effect: needs ..."). */
#include "tables.h"
#include "patches_menu.h"
#include "globals.h"

/* Choice lists of the v0.6 type-4 rows, in v0.6 order. */
/* v0.6 0xccfc0, 4 options: p192 row 0 */
static const char* const kPatchesFps[] = {"Game", "40 FPS", "60 FPS", "Unlock FPS", 0};
/* v0.6 0xccfe0, 3 options: p192 row 1 */
static const char* const kPatchesResolution[] = {"Game", "1080p", "720p", 0};
/* v0.6 0xcd000, 3 options: p192 row 2 */
static const char* const kPatchesProPreset[] = {"Game", "PS5 preset with TAA", "PS5 preset with PSSR", 0};
/* v0.6 0xcd020, 3 options: p192 row 3 */
static const char* const kPatchesUltrawide[] = {"Off", "21:9", "32:9", 0};
/* v0.6 0xcd040, 3 options: p192 row 5 */
static const char* const kPatchesWeather[] = {"Weather fix", "Weather fix Classic", "Off", 0};
/* v0.6 0xcd060, 3 options: p192 row 14 */
static const char* const kPatchesLucia[] = {"Off", "Mandy", "Vicky", 0};
/* v0.6 0xd03a0, 2 options: p227 row 5 */
static const char* const kPatchesUnit[] = {"Celsius", "Fahrenheit", 0};

/* v0.6 p192: VI-Patches Menu, 18 rows (records 0xcd080..0xcd4c0). */
const MenuItem kPatches[18] __attribute__((section(".table.kPatches"), used)) = {
    {.type = 4, .label = "FPS", .value = &g_patchesFps, .min = 0, .max = 3, .names = kPatchesFps}, /* effect: needs the loader to publish OL_PATCHES_FPS_MAGIC_OFFSET only after verifying the timing/driver capability for this build; the menu gate is not proof of a publisher (v0.6 0x146718.c @ 0x47df6..0x47f34) */
    {.type = 4, .label = "Resolution (restart)", .value = &g_patchesResolution, .min = 0, .max = 2, .names = kPatchesResolution}, /* effect: needs a loader startup caller of patches_resolution_boot before render code executes, a persisted mask (bits 14/15), and readback/rollback acknowledgement; the isolated host helper is not a loader capability (v0.6 0x146718.c @ 0x472a3/0x47848) */
    {.type = 4, .label = "PS5 Pro preset (restart)", .value = &g_patchesProPreset, .min = 0, .max = 2, .names = kPatchesProPreset}, /* effect: needs a verified build/version gate, exclusive boot bits 16/17 and readback of VP_taa (44 sites) or VP_pssr (22 sites) */
    {.type = 4, .label = "Ultrawide (restart)", .value = &g_patchesUltrawide, .min = 0, .max = 2, .names = kPatchesUltrawide}, /* effect: needs persisted boot bits 18/19 and confirmed installation/restoration of the shared aspect-ratio code and both VP_uw21/VP_uw32 hooks */
    {.type = 2, .label = "Skip intro logos (restart)", .value = &g_patchesSkipLogos}, /* effect: needs boot bit 20 consumed before either VP_nologo path executes, with readback of both sites */
    {.type = 4, .label = "Weather fix", .value = &g_patchesWeatherFix, .min = 0, .max = 2, .names = kPatchesWeather}, /* effect: needs an exclusive Weather/Classic/Off loader transition for the shared VP_weather / VP_wxclassic code and all hooks */
    {.type = 2, .label = "No Bloom", .value = &g_patchesNoBloom}, /* effect: needs verified VP_nobloom loader install/readback and ownership of the shared lens-flare site before enabling or restoring it */
    {.label = "No Dark Edges"}, /* alias of kPostFx[6] via patches_menu_item() */
    {.type = 2, .label = "No Motion Blur", .value = &g_patchesNoMotionBlur}, /* live: patches_effects.c, VP_noblur (0x3cec0e8, 0x3cec232) */
    {.label = "No Vignette"}, /* alias of kPostFx[5] */
    {.label = "No depth of field"}, /* alias of kPostFx[7] */
    {.label = "No lens flare"}, /* alias of kPostFx[8] */
    {.type = 2, .label = "First person", .value = &g_patchesFirstPerson}, /* patches_effects.c: v0.6 0x12bb1/0x12c04/0x6c241; eboot proves zero input slots for probes. */
    {.type = 2, .label = "Freecam (R3 + Left)", .value = &g_patchesFreecam}, /* effect: needs the confirmed VP_freecam loader capability and the camera ownership/exit and input restoration path (v0.6 0x4745d..0x476f1) */
    {.type = 4, .label = "Lucia replaced by", .value = &g_patchesLucia, .min = 0, .max = 2, .names = kPatchesLucia}, /* effect: needs mutually exclusive VP_mandy / VP_vicky loader state and restoration to Off across player model changes */
    {.type = 2, .label = "No clothing (restart, Down + R3)", .value = &g_patchesNoClothing}, /* effect: needs loader consumption of persisted boot bit 21 and a test of the post-boot hotkey gate; distinct from the existing noclothing.c command */
    {.type = 2, .label = "Uncensored", .value = &g_patchesUncensored}, /* live: patches_effects.c, VP_uncensored (0x887b8a4) */
    {.type = 2, .label = "Close game fix", .value = &g_patchesCloseGameFix}, /* effect: needs loader ordering and original-byte/readback validation of VP_closefix before story mode loads */
};

/* v0.6 p227: Overlay Menu, 6 rows (records 0xd03b0..0xd04f0). */
const MenuItem kPatchesOverlay[6] __attribute__((section(".table.kPatchesOverlay"), used)) = {
    {.type = 2, .label = "FPS", .value = &g_patchesOverlayFps}, /* effect: needs an independent render counter, monotonic clock and always-on text sink; v0.6 0x50eef..0x50f5e uses a >=500 ms sample */
    {.type = 2, .label = "Frame time (ms)", .value = &g_patchesOverlayFrameTime}, /* effect: needs the same measured render interval and tenths-of-ms formatter (v0.6 0x51e5c..0x51e7d), not the menu tick rate */
    {.type = 2, .label = "CPU temperature", .value = &g_patchesOverlayCpu}, /* effect: needs an identified CPU sensor with units, freshness and unavailable state, plus the overlay text sink */
    {.type = 2, .label = "GPU temperature", .value = &g_patchesOverlayGpu}, /* effect: needs an independently identified GPU sensor with units, freshness and unavailable state, plus the overlay text sink */
    {.type = 2, .label = "Fan speed", .value = &g_patchesOverlayFan}, /* effect: needs a verified fan metric (RPM or percent), freshness and unavailable state, plus the overlay text sink */
    {.type = 4, .label = "Temperature unit", .value = &g_patchesOverlayUnit, .min = 0, .max = 1, .names = kPatchesUnit},
};

/* v0.6 p215: Mission Replay, 10 rows, recovered from the per-page row function FUN_001a09f705
   (menu vaddr 0x9f705; count from FUN_001a55be = 10 for page 0xd7).
     rows 0..5 (0xa0737): type 1 -> page 0xd8 with arg (row + 1) % 6, label = the chapter table
       0xd1e10[arg] ("Other missions", "Chapter 1".."Chapter 5"), hash 0x2dfb2f6a;
     row 6 (0xa0ad2 -> 0xa0af0): type 5 "Replayed", text "none" (0xe2bfb) or the mission name;
     row 7 (0xa1218): type 5 "Status", text from the status table 0xd1dd0;
     row 8 (0xa102a): type 0, action 0x48, arg 2, "Restore", hash 0xc9bcb24a;
     row 9 (0xa105b): type 5 "Back up your save first", text "the game autosaves".
   Page 0xd8 is OL_PATCHES_MISSION_LIST_PAGE here. */
const MenuItem kPatchesMission[10] __attribute__((section(".table.kPatchesMission"), used)) = {
    {.type = 1, .page = OL_PATCHES_MISSION_LIST_PAGE, .arg = 1, .label = "Chapter 1"}, /* effect: needs p216 rows for chapter 1 from 0xf9380, resolved names and status reads */
    {.type = 1, .page = OL_PATCHES_MISSION_LIST_PAGE, .arg = 2, .label = "Chapter 2"}, /* effect: needs p216 rows for chapter 2 from 0xf9380, resolved names and status reads */
    {.type = 1, .page = OL_PATCHES_MISSION_LIST_PAGE, .arg = 3, .label = "Chapter 3"}, /* effect: needs p216 rows for chapter 3 from 0xf9380, resolved names and status reads */
    {.type = 1, .page = OL_PATCHES_MISSION_LIST_PAGE, .arg = 4, .label = "Chapter 4"}, /* effect: needs p216 rows for chapter 4 from 0xf9380, resolved names and status reads */
    {.type = 1, .page = OL_PATCHES_MISSION_LIST_PAGE, .arg = 5, .label = "Chapter 5"}, /* effect: needs p216 rows for chapter 5 from 0xf9380, resolved names and status reads */
    {.type = 1, .page = OL_PATCHES_MISSION_LIST_PAGE, .arg = 0, .label = "Other missions"}, /* effect: needs p216 rows for group 0 from 0xf9380, resolved names and status reads */
    {.type = 5, .label = "Replayed", .text = "none"}, /* effect: needs a confirmed replayed-mission identity and name lookup; the v0.6 display at 0xa0ad2 is not a replay consumer */
    {.type = 5, .label = "Status", .text = "Nothing changed"},
    {.type = 0, .action = PATCHES_ACTION_RESTORE, .arg = 2, .label = "Restore"}, /* effect: needs a backed-up save and the validated replay transaction/restore preconditions of v0.6 0x3bc8 -> 0x62fda; a request is not a restore */
    {.type = 5, .label = "Back up your save first", .text = "the game autosaves"},
};

/* Stand-in for v0.6 p216 (dynamic chapter list): one row, not a v0.6 row. */
const MenuItem kPatchesMissionList[1] __attribute__((section(".table.kPatchesMissionList"), used)) = {
    {.type = 5, .label = "Mission Replay", .text = "Mission list not recovered (v0.6 p216)"},
};

/* Page registry, in menu order. Counts are the v0.6 row counts. */
const PatchesPageRow kPatchesPages[4] __attribute__((section(".table.kPatchesPages"), used)) = {
    {OL_PATCHES_PAGE, 18, "VI-Patches Menu", kPatches},
    {OL_PATCHES_OVERLAY_PAGE, 6, "Overlay Menu", kPatchesOverlay},
    {OL_PATCHES_MISSION_PAGE, 10, "Mission Replay", kPatchesMission},
    {OL_PATCHES_MISSION_LIST_PAGE, 1, "Mission Replay", kPatchesMissionList},
};
