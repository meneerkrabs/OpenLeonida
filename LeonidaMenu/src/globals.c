#include "globals.h"
#include "layout_anchor.h"
#include "runtime.h"

TeleportState g_tp;
float g_tpSaved[3];
float g_espOrgXY[2];
int32_t g_wxHold = 1;
char g_tmConsole[48] = "not available";
int32_t g_vsIdx = -1;
int32_t g_vsDist = 6;
int32_t g_vsReplace = 1;
int32_t g_vsInside = 1;
int32_t g_rgbR = 255;
int32_t g_vcStyle = -1;
int32_t g_espDist = 100;
int32_t g_espLead = 10;
int32_t g_espAnchor = 1;
int32_t g_espOrg = -1;
int32_t g_espVisible = 1;
int32_t g_espLines = 1;
int32_t g_espBox = 1;
int32_t g_espColBox = 1;
int32_t g_espBones = 1;
int32_t g_espHead = 1;
int32_t g_espPx = 2;
int32_t g_iconsOn = 1;
int32_t g_animOn = 1;
int32_t g_font[3] = {25, 30, 30};
int32_t g_soundCount = 68;
int32_t g_pv[7] = {0, 1, 50, 25, 0, 1, 0};
int32_t g_blipCount = 1609;
int32_t g_imgDictCount = 49;
int32_t g_animCount = 36;
int32_t g_dbgX = 3500;
int32_t g_dbgW = 96;
int32_t g_dbgY = 525;
int32_t g_dbgThrW = 480;
int32_t g_dbgThrR = 400;
ControlBlock* g_args;
int32_t g_scriptFrame;
int32_t g_frame;
int32_t g_reqUi;
uint64_t g_reqTxd;
uintptr_t g_acq_orig;
int32_t g_acqFrame;
int32_t g_acqIdx;
uintptr_t g_orig;
uintptr_t g_fnGettimeofday;
uintptr_t g_fnUtcToLocal;
uintptr_t g_vsReq;
uint8_t g_hookLog[64];
int32_t g_hookPos;
int32_t g_dbgOn;
int32_t g_evtPos;
DebugEvent g_evt[256];
uint64_t g_padTsc;
int32_t g_ui_active;
int32_t g_open;
uint32_t g_sndQueue[4];
uint32_t g_sndDue[4];
WarpState g_warp;
int32_t g_noShuffle;
int32_t g_tpReq;
int32_t g_tpFwdDist = 25;
int32_t g_tpUpAlt = 100;
int32_t g_tpNearestMin = 0;
int32_t g_tpAutoWp = 0;
uintptr_t g_tpAutoSeen;
bool g_tpHasSaved;
int32_t g_tpSeat;
int32_t g_tpPlace;
/* Model-change request, 1 = become the other protagonist, 2 = use kModels[g_mdlIdx],
 * 3 = spawn the selected model ahead of the camera. The original keeps it as a plain
 * 4-byte slot because the pad, the loader and the debug probe all write it. volatile
 * keeps LTO from proving the only store is the pad's constant 2, which would delete the
 * 1/3 paths and shrink the slot to a one-byte boolean (the guard then tests bit 0, so a
 * request of 2 written from outside is ignored). */
volatile int32_t g_mdlReq;
ModelState g_mdl;
int32_t g_mdlIdx;
ModelResult g_mdlRes;
int32_t g_ofReq;
int32_t g_ncReq;
int32_t g_visVignette;
int32_t g_visDarkEdges;
int32_t g_visDof;
int32_t g_visLensFlare;
int32_t g_wdReq;
int32_t g_wdVar;
int32_t g_wvScan;
int32_t g_rev;
int32_t g_page;
int32_t g_wvN;
int32_t g_wvVal[24];
int32_t g_wvCur[24];
WardrobeVariantRow g_wv[24];
char g_wvText[3840];
const char* g_wvOpts[192];
char g_wvName[2304];
int32_t g_bsScan;
int32_t g_bsVal[39];
int32_t g_bsCur[39];
int32_t g_bsN[39];
uint32_t g_bsItems[1248];
const char* g_bsName[39];
LabelEntry g_lbl[64];
int32_t g_lblNew;
PreviewState g_pvLocal;
int32_t g_nfReq;
int32_t g_wFlood;
int32_t g_wLook;
int32_t g_wWave;
int32_t g_wxReq;
int32_t g_wxWind;
int32_t g_wxClouds;
int32_t g_fxReq;
int32_t g_tmReq;
int32_t g_tmSync;
int32_t g_tmH;
int32_t g_tmM;
int32_t g_tmFreeze;
int32_t g_vsDelete;
uint64_t g_vsOld[2];
uint64_t g_vsLast[2];
int32_t g_rgbReq;
int32_t g_rgbZone;
int32_t g_rgbG;
int32_t g_rgbB;
int32_t g_vcReq;
int32_t g_vcCat;
int32_t g_vcScan;
int32_t g_vcRowN;
int32_t g_vcN;
uint64_t g_wdItems[2560];
uint8_t g_vcRows[111];
int32_t g_vWash;
int32_t g_vDirt;
int32_t g_vGod;
int32_t g_vTyres;
int32_t g_espOn;
int32_t g_espAnimals;
int32_t g_espDead;
int32_t g_espLeft;
int32_t g_espColLine;
int32_t g_espColBone;
float g_espDepth;
int32_t g_valRev;
int32_t g_scrollRev;
int32_t g_sel;
int32_t g_first;
int32_t g_imgDict;
int32_t g_placeCat;
int32_t g_secretCat;
int32_t g_modelCat;
int32_t g_ofCount;
int32_t g_wdN[3];
int32_t g_wdSex;
int32_t g_wdGroupN;
int32_t g_fxList;
int32_t g_vehClass;
int32_t g_vcGroup;
int32_t g_wdGroup;
int32_t g_wdCat;
int32_t g_fontTarget;
bool g_lblQuiet;
int32_t g_lblNext;
void* g_ofItems;
int32_t g_wdGroupFirst;
int32_t g_wdFirst[3];
int32_t g_pvShown;
int32_t g_blipSorted;
uint16_t g_blipOrder[1609];
const char* g_sepLbl[48];
float g_sepW[48];
uint32_t g_dbgSig[2];
int32_t g_handle0;

/* How this menu was built, for the loader's log line and its tick watchdog. The loader reads both from the installed image by symbol
 * offset (LeonidaLoader/Makefile MENU_SYMS):
 *   ol_build_flags  bit0 OL_PAD_TICK, bit1 OL_MIN_TICK, bit2 OL_NO_NEW_TICKS, bit3 OL_NO_TP_COLLISION, bit4 OL_SELF_TELEPORT,
 *                   bit5 OL_SKIP_SCENE (test build: tp_update skips scene block + wait loop),
 *                   bit6 OL_MARK_SLOW (test build: teleport markers linger),
 *                   bit7 SCENE_LOAD skipped (the DEFAULT: tp_update leaves out only the SCENE_LOAD native, see teleport_state.inc;
 *                        cleared by -DOL_SCENE_LOAD = make SCENELOAD=1, which calls the native again for a bisect),
 *                   bits 8..23 the pad tick divider (OL_TICK_DIV, 4 by default)
 *   ol_build_stamp  text, unique per build; a loader that attaches to a menu that is already in the game compares it with its own
 *                   embedded menu: only an identical build has the symbol offsets and the watchdog words the loader assumes.
 * Both are kept alive with -u in the Makefile (LTO would drop them: nothing in the menu reads them). */
#ifndef OL_TICK_DIV
#define OL_TICK_DIV 4
#endif
const uint32_t ol_build_flags =
#ifdef OL_PAD_TICK
    1u |
#endif
#ifdef OL_MIN_TICK
    2u |
#endif
#ifdef OL_NO_NEW_TICKS
    4u |
#endif
#ifdef OL_NO_TP_COLLISION
    8u |
#endif
#ifdef OL_SELF_TELEPORT
    16u |
#endif
#ifdef OL_SKIP_SCENE
    0x20u |
#endif
#ifdef OL_MARK_SLOW
    0x40u |
#endif
#ifndef OL_SCENE_LOAD
    0x80u |
#endif
    ((uint32_t)(OL_TICK_DIV) & 0xffffu) << 8;
const char ol_build_stamp[48] = "OLM " __DATE__ " " __TIME__;
int32_t g_fakeFrames;
int32_t g_fakePad;
int32_t g_prevBack;
int32_t g_prevOk;
int32_t g_prevCombo;
int32_t g_depth;
int32_t g_stackPage[8];
int32_t g_stackSel[8];
int32_t g_navHeld;
int32_t g_navFrames;
int32_t g_lrHeld;
int32_t g_lrFrames;
int32_t g_nvIdx;      /* Nearby vehicles row for teleport request 103 */
bool g_nvRescan;       /* the page asked for a new scan */
/* Settings > Size/Position (Leonida v0.6): menu scale in percent (50..150, 100 = unchanged) and the panel offset in
 * stage pixels from its default place. Applied to the menu's root container in gfx_tick.c. */
int32_t g_menuScale = 100, g_menuOffX, g_menuOffY;
int32_t g_menuAnchor = OL_LAYOUT_ANCHOR_RIGHT;
int32_t g_showScrollbar = 1;
int32_t g_maxVisible = 18;   /* Settings > Max visible options: rows drawn, 6..18 (the panel has 18 slots) */
int32_t g_maplocIdx;   /* Map locations row for teleport request 104 */
int32_t g_tpSavedIdx;
bool g_savedLocStarted;
char g_settings_status[64] = "Nothing saved yet"; /* Settings > Status: what the last save or load did (settings.c) */
int32_t g_settingsLoadOnStart;      /* Settings > Load on start: apply the saved file once the menu is ready */
