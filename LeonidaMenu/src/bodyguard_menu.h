#ifndef BODYGUARD_MENU_H
#define BODYGUARD_MENU_H
/* Bodyguard Menu: Leonida v0.6 pages 63/66/85/159/181/237/238 rebuilt as an OpenLeonida page module.
 *
 * The v0.6 page ids live outside this menu's 0..58 range, so the seven pages are registered at 66..72:
 *   66 Bodyguard Menu (v0.6 p66)               70 Spawn and attackers (p181)
 *   67 Animations (play on bodyguards) (p63)   71 Other peds (p237)
 *   68 Face, scenarios, voice (p85)            72 Player actions (p238)
 *   69 Vehicle convoy (p159)
 *
 * Every row is a verbatim copy of the v0.6 row (type, action, arg, label); rows whose type-1 target page is
 * not part of the v0.6 Bodyguard Menu dump are kept as read-only placeholders that name the missing page.
 * Toggles and sliders write the int32 fields of g_bodyguard. Actions are v0.6 action numbers 50/53/58/74 and
 * only queue a request: spawning and tasking peds needs game code, and this menu has no verified addresses
 * for it (see the "effect: needs ..." note on every action row). */
#include "types.h"

#define BODYGUARD_MENU_PAGE 66
#define BODYGUARD_MENU_TITLE "Bodyguard Menu"
#define BODYGUARD_ANIMATIONS_PAGE 67
#define BODYGUARD_ANIMATIONS_TITLE "Animations (play on bodyguards)"
#define BODYGUARD_FACE_PAGE 68
#define BODYGUARD_FACE_TITLE "Face, scenarios, voice"
#define BODYGUARD_CONVOY_PAGE 69
#define BODYGUARD_CONVOY_TITLE "Vehicle convoy"
#define BODYGUARD_ATTACKERS_PAGE 70
#define BODYGUARD_ATTACKERS_TITLE "Spawn and attackers"
#define BODYGUARD_OTHER_PEDS_PAGE 71
#define BODYGUARD_OTHER_PEDS_TITLE "Other peds"
#define BODYGUARD_PLAYER_ACTIONS_PAGE 72
#define BODYGUARD_PLAYER_ACTIONS_TITLE "Player actions"

/* Leonida v0.6 action numbers, one per menu family. */
#define BODYGUARD_ACTION_PEDS 50
#define BODYGUARD_ACTION_ANIM 53
/* v0.6 action 58 carries both the face/scenario/voice rows and the extra-ped rows (attackers, pet, chauffeur). */
#define BODYGUARD_ACTION_EXTRA 58
#define BODYGUARD_ACTION_CONVOY 74

/* Action arguments as they appear in the v0.6 rows. */
#define BODYGUARD_PEDS_SPAWN 6
#define BODYGUARD_PEDS_DELETE 7
#define BODYGUARD_PEDS_KILL 9
#define BODYGUARD_PEDS_GIVE_WEAPON 8
#define BODYGUARD_PEDS_REVIVE 11
#define BODYGUARD_PEDS_TYPE_MODEL 12
#define BODYGUARD_ANIM_TYPE 3
#define BODYGUARD_ANIM_TYPE_FACE 4
#define BODYGUARD_ANIM_STOP 5
#define BODYGUARD_ANIM_TYPE_WEAPON 6
#define BODYGUARD_FACE_PLAY 1282
#define BODYGUARD_FACE_SCENARIO 1283
#define BODYGUARD_FACE_SCENARIO_STOP 1284
#define BODYGUARD_FACE_OUCH 1286
#define BODYGUARD_FACE_STOP 1287
#define BODYGUARD_CONVOY_ADD_NEAREST 1
#define BODYGUARD_CONVOY_ADD_MINE 2
#define BODYGUARD_CONVOY_REMOVE 3
#define BODYGUARD_PED_SPAWN_ATTACKERS 2049
#define BODYGUARD_PED_DELETE_ATTACKERS 2050
#define BODYGUARD_PED_CLONE 2051
#define BODYGUARD_PED_DELETE_SPAWNED 2057
#define BODYGUARD_PED_VEHICLE_ATTACKERS 2058
#define BODYGUARD_PED_PASSENGERS 2059
#define BODYGUARD_PED_SENTRY 2060
#define BODYGUARD_PED_PET 2061
#define BODYGUARD_PED_CHAUFFEUR 2062
#define BODYGUARD_PED_DISMISS_CHAUFFEUR 2063
#define BODYGUARD_PED_BECOME_ANIMAL 2065
#define BODYGUARD_PED_RETURN_BODY 2066
#define BODYGUARD_PED_TENNIS 2067
#define BODYGUARD_PED_ATTACK_DOGS 2079

/* Everything a row edits or reports. All fields are int32 so MenuItem.value can point at them.
 * Zero-initialised defaults are set in bodyguard_menu.c. */
typedef struct BodyguardState {
	int32_t invincible;      /* Bodyguard Menu > Invincible */
	int32_t follow;          /* Bodyguard Menu > Follow me */
	int32_t attack_target;   /* Bodyguard Menu > Attack my target */
	int32_t hold_fire;       /* Bodyguard Menu > Hold fire until I shoot */
	int32_t play_on;         /* Animations > Play on */
	int32_t radius;          /* Animations > Radius (m): area the animation is applied in */
	int32_t loop;            /* Animations > Loop */
	int32_t blend;           /* Animations > Blend (smooth loop) */
	int32_t walk_style;      /* Animations > Walk style (mood) */
	int32_t sync_partner;    /* Animations > Sync with partner (?) */
	int32_t max_chase;       /* Bodyguard Menu > Max chase distance (m) */
	int32_t count;           /* Bodyguard Menu > Count */
	int32_t weapon;          /* Bodyguard Menu > Weapon */
	int32_t formation;       /* Bodyguard Menu > Formation */
	int32_t spacing;         /* Bodyguard Menu > Spacing (m) */
	int32_t guard_to_dress;  /* 0 = all guards */
	int32_t guard_to_use;    /* 0 = all guards */
	int32_t face_dict;       /* Face, scenarios, voice > Face dict */
	int32_t face_clip;       /* Face, scenarios, voice > Face clip # */
	int32_t scenario;        /* Face, scenarios, voice > Scenario */
	int32_t pain_sound;      /* Face, scenarios, voice > Pain sound type */
	int32_t convoy;          /* Vehicle convoy > Convoy (guards drive behind me) */
	int32_t attacker_model;  /* Spawn and attackers > Model */
	int32_t attacker_count;  /* Spawn and attackers > Count */
	int32_t attacker_weapon; /* Spawn and attackers > Weapon */
	int32_t vehicle_attackers; /* Spawn and attackers > Vehicle attackers */
	int32_t clone_as;        /* Spawn and attackers > Clone of me as */
	int32_t pet;             /* Other peds > Pet */
	int32_t chauffeur;       /* Other peds > Chauffeur to waypoint */
	int32_t walk_me;         /* Player actions > Walk me to waypoint */
	int32_t pending_action;  /* last action queued for the game side, 0 = none */
	int32_t pending_arg;
	uint32_t requests;       /* how many requests were queued since load */
} BodyguardState;

extern BodyguardState g_bodyguard;

int bodyguard_menu_is_page(int page);
int bodyguard_menu_count(int page);
/* Row accessor: copies the static row, or composes the convoy status text into label. */
int bodyguard_menu_item(int page, int index, MenuItem* item, char* label);
/* Queues a v0.6 action (50/53/58/74). Other actions are ignored. */
void bodyguard_menu_action(unsigned action, int32_t arg);
const char* bodyguard_menu_page_title(int page);

#endif
