#ifndef LEONIDA_SELF_MENU_H
#define LEONIDA_SELF_MENU_H

#include "types.h"

/* Self Menu: Leonida v0.6 pages 49 (root), 205, 206, 80, 207, 208, 111 and 112 in their
 * original row order, types and action/argument pairs. The rows themselves live in
 * tables/menu_self.c; this module is the page registry the shared menu code asks for
 * counts, rows, titles and actions.
 *
 * Page ids: the coordination block 84..89 holds the root plus the five direct
 * subpages. The two pages nested inside Abilities keep their v0.6 numbers (111 and
 * 112) because that block has only six ids and the tree needs eight pages. Every id
 * is above the 59 generated kPages entries, so nothing here shadows a v0.6 page
 * number that the port already uses (49 is Teleport > Map locations).
 *
 * These pages are dynamic, like the community preset pages: page_items(), get_item()
 * and tick_title() must ask this module before they touch kPages[page]. The mask in
 * get_item() has bits 20, 22..25 and 47, 48 set, which cover exactly these ids, so
 * without the early return those rows would be rendered as HUD sound names. */
#define OL_SELF_PAGE 84             /* v0.6 p49  Self Menu (root) */
#define OL_SELF_HEALTH_PAGE 85      /* v0.6 p205 Health & body */
#define OL_SELF_MOVE_PAGE 86        /* v0.6 p206 Movement */
#define OL_SELF_ABILITIES_PAGE 87   /* v0.6 p80  Abilities */
#define OL_SELF_STEALTH_PAGE 88     /* v0.6 p207 Stealth & invisibility */
#define OL_SELF_POSSESS_PAGE 89     /* v0.6 p208 Possess, clone, forcefield */
#define OL_SELF_LOOK_PAGE 111       /* v0.6 p111 Body, look, sound */
#define OL_SELF_FLIGHT_PAGE 112     /* v0.6 p112 Walk on water / air, flight */

/* One entry per Self page, in menu order. */
typedef struct SelfPageRow {
	uint8_t page;
	uint8_t count;
	const char* title;
	const MenuItem* items;
} SelfPageRow;

extern const SelfPageRow kSelfPages[8];

/* The row tables themselves (tables/menu_self.c); kSelfPages already points at them. */
extern const MenuItem kSelf[10];
extern const MenuItem kSelfHealth[17];
extern const MenuItem kSelfMove[9];
extern const MenuItem kSelfAbilities[12];
extern const MenuItem kSelfStealth[5];
extern const MenuItem kSelfPossess[9];
extern const MenuItem kSelfLook[9];
extern const MenuItem kSelfFlight[7];

int self_menu_page(int32_t page);  /* 1 when the id belongs to this module */
int32_t self_menu_count(int32_t page);
int self_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* self_menu_title(int32_t page);
/* Claims a v0.6 self action (43, 50 or 58) when this port knows that argument;
 * returns false for every other pair so the caller can keep its own handling. */
bool self_menu_action(uint8_t action, int32_t arg);
void self_menu_tick(void);

/* Toggles, sliders and choice lists of the Self pages: the shared pad handler writes
 * these directly through MenuItem.value. The effects themselves are not implemented
 * yet (every row in tables/menu_self.c carries an "effect: needs ..." marker); the
 * latest claimed action is published here so the effect layer can pick it up. */
extern int32_t g_selfAction;  /* last claimed v0.6 action id */
extern int32_t g_selfArg;     /* its argument */
extern uint32_t g_selfReq;    /* count of claimed requests */

extern int32_t g_selfGod;
extern int32_t g_selfFirstPerson;
extern int32_t g_selfInfHealth;
extern int32_t g_selfNoRagdoll;
extern int32_t g_selfInfBreath;
extern int32_t g_selfHealth;
extern int32_t g_selfInfStamina;
extern int32_t g_selfInfFocus;
extern int32_t g_selfFocusAny;
extern int32_t g_selfLockSweat;
extern int32_t g_selfSweat;
extern int32_t g_selfWetClothes;
extern int32_t g_selfAutoClean;
extern int32_t g_selfSuperJump;
extern int32_t g_selfJumpHeight;
extern int32_t g_selfSuperRun;
extern int32_t g_selfRunSpeed;
extern int32_t g_selfSlowMotion;
extern int32_t g_selfNoClip;
extern int32_t g_selfNoClipSpeed;
extern int32_t g_selfThroughWalls;
extern int32_t g_selfSuperman;
extern int32_t g_selfFreeze;
extern int32_t g_selfFastSwim;
extern int32_t g_selfSeatbelt;
extern int32_t g_selfBurnMode;
extern int32_t g_selfGhostRider;
extern int32_t g_selfExplode;
extern int32_t g_selfHulk;
extern int32_t g_selfIgnore;
extern int32_t g_selfUndetectable;
extern int32_t g_selfInvisible;
extern int32_t g_selfInvisibleAlpha;
extern int32_t g_selfForcefield;
extern int32_t g_selfPossessRadius;
extern int32_t g_selfHoldSquare;
extern int32_t g_selfFlashInvis;
extern int32_t g_selfStance;
extern int32_t g_selfThinBody;
extern int32_t g_selfMutePain;
extern int32_t g_selfNoise;
extern int32_t g_selfKeepModel;
extern int32_t g_selfDamagePack;
extern int32_t g_selfWalkOn;
extern int32_t g_selfMagicCarpet;
extern int32_t g_selfJetpack;
extern int32_t g_selfPsychokinesis;
extern int32_t g_selfSinkWater;

#endif
