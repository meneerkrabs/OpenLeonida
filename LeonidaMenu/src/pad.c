#include "pad_watch.h"
#include "menu_confirm.h"
#include "mdsl_runtime.h"
#ifdef OL_PANDAMART
#include "shop.h"
#endif
#include "community_favorites_menu.h"
#include "community_presets_menu.h"
#include "spooner_menu.h"
#include "spooner_effects.h"
#include "spooner_browser.h"
#include "objectbrowser.h"
#include "spooner_trailer.h"
#include "bodyguard_more.h"
#include "chaos_more.h"
#include "ship_link.h"
#include "consumables_menu.h"
#include "consumables_effects.h"
#include "anim_effects.h"
#include "fun_menu.h"
#include "fun_ped_effects.h"
#include "fun_effects.h"
#include "fun_extra.h"
#include "weapon_menu.h"
#include "weapon_gameplay.h"
#include "bodyguard_menu.h"
#include "bodyguard_effects.h"
#include "bodyguard_extra.h"
#include "self_menu.h"
#include "self_effects.h"
#include "teleport_rest_menu.h"
#include "world_rest_menu.h"
#include "debug_menu.h"
#include "camera_menu.h"
#include "playermodel_menu.h"
#include "playermodel_effects.h"
#include "esp_menu.h"
#include "vehsub_menu.h"
#include "paint_preview.h"
#include "vehx_menu.h"
#include "vehsub_parts.h"
#include "xml_slots_menu.h"
#include "patches_menu.h"
#include "settings_hotkeys_menu.h"
#include "wanted_menu.h"
#include "stats_menu.h"
#include "world_effects.h"
#include "viceonline_menu.h"
#include "ipl_menu.h"
#include "particles_menu.h"
#include "gamemods_menu.h"
#include "nearveh.h"
#include "maploc.h"
#include "savedloc.h"
#include "savedloc.h" /* added by the console-side session during coordination: pad.c calls savedloc_reload() */
#include "pad.h"
#include "bodyguard_model_picker.h"
#include "globals.h"
#include "layout.h"
#include "layout_anchor.h"
#include "items.h"
#include "runtime.h"
#include "scan.h"
#include "tables.h"
#include "offsets.h"
#include "settings.h"

static OlDeletePrompt deletion;

bool pad_confirming_delete(void)
{
	return ol_delete_pending(&deletion);
}

// 0x19be0
double num_of(uintptr_t object, const void* movie, uintptr_t name)
{
	union {
		uint64_t bits;
		double number;
		int32_t signed_value;
		uint32_t unsigned_value;
	} value;
	UiValue* v = UI_SCRATCH;
	*v = (UiValue){UINT64_MAX, UINT64_MAX, 0, 0, 0, 0, 0};
	uintptr_t root = *(const uintptr_t*)((const uint8_t*)movie + 0x20);
	if (!((UiMemberFn)(uintptr_t)GAME_UI_GET_MEMBER)((void*)object, root, (const char*)name, v, 0, 0)) return 0;
	value.bits = v->value;
	switch (v->type) {
	case 3: return (double)value.signed_value;
	case 4: return (double)value.unsigned_value;
	case 5: return value.number;
	default: return 0;
	}
}

// 0x19c60
int32_t page_items(int32_t page)
{
#ifdef OL_MDSL
	if (mdsl_page(page)) return mdsl_count(page);
	if (page == 0) return (int32_t)kPages[0].count + 8; /* one permanent Menu DSL entry */
#endif
	if (objectbrowser_page(page)) return objectbrowser_count(page);

	int32_t n;
	if (ipl_menu_page(page)) return ipl_menu_count(page);
	if (particles_menu_page(page)) return particles_menu_count(page);
	if (gamemods_menu_page(page)) return gamemods_menu_count(page);
	if (viceonline_menu_page(page)) return viceonline_menu_count(page);
	if (wanted_menu_page(page)) return wanted_menu_count(page);
	if (stats_menu_page(page)) return stats_menu_count(page);
	if (settings_hotkeys_menu_page(page)) return settings_hotkeys_menu_count(page);
	if (page == 46) return 6; /* Save, Load, Load on start, Layout, Hotkeys, Status (get_item builds the rows) */
	if (playermodel_menu_page(page)) return playermodel_menu_count(page);
	if (camera_menu_page(page)) return camera_menu_count(page);
	if (debug_menu_page(page)) return debug_menu_count(page);
	if (teleport_rest_menu_page(page)) return teleport_rest_menu_count(page);
	if (world_rest_menu_page(page)) {
		return world_rest_menu_count(page);
	}
	if (esp_menu_page(esp_menu_route(page))) return esp_menu_count(esp_menu_route(page));
	if (vehsub_menu_page(page)) return vehsub_menu_count(page);
	if (vehx_menu_page(page)) return vehx_menu_count(page);
	if (xml_slots_menu_page(page)) return xml_slots_menu_count(page);
	if (patches_menu_page(page)) return patches_menu_count(page);
	if (bodyguard_model_picker_page(page)) return bodyguard_model_picker_count(page);
	if (page == 0) return (int32_t)kPages[0].count + 7; /* Particles, Game Mods, XML, IPL, Stats, Wanted, Spooner */
	if (page == COMMUNITY_GARAGE_MENU_PAGE || page == COMMUNITY_OUTFIT_MENU_PAGE)
		return community_presets_menu_count(page) + 1;
	switch (page) {
	case 9: return kImgDicts[g_imgDict].count;
	case 13: return kPlaceCats[g_placeCat].count;
	case 15: return kSecretCats[g_secretCat].count;
	case 18: return kModelCats[g_modelCat].count;
	case 20: n = g_ofCount; return n + (n == 0);
	case 23: n = g_wdN[g_wdSex]; return n + (n == 0);
	case 25: return g_wdGroupN;
	case 35: return (int32_t)kFxLists[g_fxList].count;
	case 39: return kVehClass[g_vehClass].count;
	case 41: return g_vcN ? g_vcN : 1;
	case 44: return 5;
	case OL_SELF_PAGE:
	case OL_SELF_HEALTH_PAGE:
	case OL_SELF_MOVE_PAGE:
	case OL_SELF_ABILITIES_PAGE:
	case OL_SELF_STEALTH_PAGE:
	case OL_SELF_POSSESS_PAGE:
	case OL_SELF_LOOK_PAGE:
	case OL_SELF_FLIGHT_PAGE: return self_menu_count(page);
	case 47: return savedloc_count(); /* Teleport > Saved locations (dynamic) */
	case 48: return nearveh_count();  /* Teleport > Nearby vehicles (dynamic) */
	case 49: return maploc_count();  /* Teleport > Map locations (dynamic) */
	case COMMUNITY_MAP_INDEX_PAGE:
	case COMMUNITY_VEHICLE_INDEX_PAGE:
	case COMMUNITY_GARAGE_MENU_PAGE:
	case COMMUNITY_OUTFIT_MENU_PAGE: return community_presets_menu_count(page);
	case COMMUNITY_FAVORITES_MENU_PAGE: return community_favorites_menu_count();
	case OL_SPOONER_PED_GROUPS:
	case OL_SPOONER_PED_LIST:
	case OL_SPOONER_CATEGORIES:
	case OL_SPOONER_CATALOG:
	case OL_SPOONER_FAVOURITES:
	case OL_SPOONER_DATABASE: return spooner_browser_count(page);
	case SPOONER_MENU_PAGE_OBJECTS:
	case SPOONER_MENU_PAGE_SPAWN:
	case SPOONER_MENU_PAGE_REMOVE:
	case SPOONER_MENU_PAGE_EXTRAS:
	case SPOONER_MENU_PAGE_SETTINGS:
	case SPOONER_MENU_PAGE_TOWING: return spooner_menu_count(page);
	case WEAPON_MENU_PAGE:
	case WEAPON_INVENTORY_PAGE:
	case WEAPON_AIMBOT_PAGE:
	case WEAPON_BULLETS_PAGE:
	case WEAPON_FUNGUNS_PAGE:
	case WEAPON_GUNMODES_PAGE: return weapon_menu_count(page);
	case BODYGUARD_MENU_PAGE:
	case BODYGUARD_ANIMATIONS_PAGE:
	case BODYGUARD_FACE_PAGE:
	case BODYGUARD_CONVOY_PAGE:
	case BODYGUARD_ATTACKERS_PAGE:
	case BODYGUARD_OTHER_PEDS_PAGE:
	case BODYGUARD_PLAYER_ACTIONS_PAGE: return bodyguard_menu_count(page);
	case 40:
	case 43: {
		uint32_t seen = 0;
		n = 0;
		for (int i = 0; i < g_vcRowN; ++i) {
			unsigned group = kVehCat[g_vcRows[i]].group;
			uint32_t bit = UINT32_C(1) << (group & 31);
			if (page == 43 ? g_vcGroup == (int)group : !(seen & bit)) {
				++n;
				seen |= bit;
			}
		}
		return page == 40 ? n + 1 : n + (n == 0);
	}
	default: return (int32_t)kPages[page].count;
	}
}

/* inlined into go, change @ 0x1e520-0x1eb3c */
static void pad_event(uint16_t detail)
{
	uint32_t index = (uint32_t)__atomic_fetch_add(&g_evtPos, 1, __ATOMIC_SEQ_CST) & 255;
	uint32_t frame = (uint32_t)g_frame;
	uint8_t acquire = g_acqFrame == g_frame ? (uint8_t)g_acqIdx : 0;
	uint32_t lo, hi;
	__asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
	(void)hi;
	g_evt[index] = (DebugEvent){frame, 1, acquire, detail, lo - (uint32_t)g_padTsc};
}

// 0x1e520 (single out-of-line copy in the original; it is called from every pad path)
__attribute__((noinline)) void go(int32_t page, int32_t selection)
{
	int32_t old_page = g_page, old_first = g_first;
	if (page != old_page || selection != g_sel) ol_delete_cancel(&deletion);
	int32_t count = page_items(page);
	/* The panel has 18 GFx slots; 19 stays a storable v0.6 value but is not a drawable row here. */
	int32_t cap = g_maxVisible < 19 ? g_maxVisible : 18;
	int32_t visible = count < cap ? count : cap;
	int32_t first = page == old_page ? old_first : 0;
	if (selection < first) first = selection;
	if (selection >= first + visible) first = selection - visible + 1;
	/* Backfill the window when the row cap grows near the end of a page. */
	if (first > count - visible) first = count - visible;
	g_page = page;
	g_first = first;
	if (selection != g_sel) pad_event((uint16_t)selection);
	g_sel = selection;
	if (page != old_page)
		++g_rev;
	else if (first != old_first)
		++g_scrollRev;
}

// 0x1e650
/* Fun "Nearby peds" rows (page 62, action 45): the pad hook only posts the arg; the script hook consumes it. */
static int32_t g_funPedPending;

int32_t fun_ped_request_take(void)
{
	return __atomic_exchange_n(&g_funPedPending, 0, __ATOMIC_ACQ_REL);
}

void run_action(const MenuItem* item)
{
#ifdef OL_MDSL
	if (mdsl_page(g_page)) { (void)mdsl_run(g_page, g_sel); return; }
	if (!g_page && item->action == MDSL_OPEN) { (void)mdsl_enter(0, g_sel); return; }
#endif
	if (g_page == OBJECTBROWSER_MODELS) {
	    if (!objectbrowser_effects_action(g_page, item->action, item->arg))
	        sound_hash(0x45021b6f);
	    return;
	}

	if (spooner_browser_page(g_page)) {
		if (!spooner_browser_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
		return;
	}
	/* Pages 171/172: action ids are per page there (48 = Reset layout on p171). */
	if (settings_hotkeys_menu_page(g_page)) {
		if (settings_hotkeys_menu_action(g_page, item->action, item->arg)) {
			go(g_page, g_sel);
			++g_valRev;
			++g_rev;
		}
		return;
	}
	if (debug_menu_page(g_page)) { (void)debug_menu_action(g_page, item->action, item->arg); return; }
	if (playermodel_menu_page(g_page)) { /* page key: v0.6 action 50/2 also exists in Self */
		if (!playermodel_menu_action(g_page, item->action, item->arg)) return;
		if (item->action == 53 && item->arg == 1 &&
		    (bodyguard_extra_keyboard_busy() || spooner_browser_keyboard_busy())) {
			sound_hash(0x45021b6f);
			return;
		}
		if (!playermodel_effects_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
		return;
	}
	if (g_page == FUN_MENU_ALIEN_PAGE && item->action == 50 && item->arg == 2) {
		if (!playermodel_effects_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
		return;
	}
	if (camera_menu_action(g_page, item->action, item->arg)) return; /* only p98/59/0 and p101/69/0 are claimed */
	if (world_rest_menu_page(g_page)) { (void)world_rest_menu_action(g_page, item->action, item->arg); return; }
	if (teleport_rest_menu_action(g_page, item->action, item->arg)) return; /* only 55/6 on p159 and 55/8 on p45 */
	/* Vehicle Menu subpages (vehsub_menu.c): 30/1 = Reset to stock, 58/533 = Clone last car; the rest falls through. */
	if (ipl_menu_page(g_page)) { (void)ipl_menu_action(g_page, item->action, item->arg); return; }
	if (particles_menu_page(g_page)) { (void)particles_menu_action(g_page, item->action, item->arg); return; }
	if (gamemods_menu_page(g_page)) { (void)gamemods_menu_action(g_page, item->action, item->arg); return; }
	if (viceonline_menu_page(g_page)) {
		if (!viceonline_menu_enqueue(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
		return;
	}
	if (wanted_menu_action(g_page, item->action, item->arg)) return;
	if (world_money_queue(g_page, item->action, item->arg)) return;
	if (stats_menu_action(g_page, item->action, item->arg)) return;
	if (vehsub_menu_action(g_page, item->action, item->arg)) return;
	int parts = vehsub_parts_post(g_page, item->action, item->arg);
	if (parts) {
		if (parts < 0) sound_hash(0xc9206cac);
		return;
	}
	if (vehx_menu_page(g_page)) {
		if (!vehx_menu_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
		return;
	}
	if (xml_slots_menu_page(g_page)) {
		uint32_t before = g_xmlSlotsReq;
		if (!xml_slots_menu_action(g_page, item->action, item->arg) || before != g_xmlSlotsReq)
			sound_hash(0x45021b6f);
		return;
	}
	/* The open page 20 shows PLAYER outfits. Do not silently dress the player
	 * when v0.6 arg 4 promised to dress a different ped. */
	if (g_page == 20 && g_depth > 0 && g_stackPage[g_depth - 1] == XML_SLOTS_OUTFIT_PAGE) {
		sound_hash(0x45021b6f);
		return;
	}
	if (esp_menu_action(esp_menu_route(g_page), item->action, item->arg)) return; /* no claim on the existing p34 action 24 */
	if (g_page == FUN_MENU_NEARBY_PAGE && item->action == 45 && (item->arg == 5 || item->arg == 6 || item->arg == 9)) {
		int32_t empty = 0;
		(void)__atomic_compare_exchange_n(&g_funPedPending, &empty, item->arg, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
		return;
	}
	if (g_page == FUN_MENU_NEARBY_PAGE && item->action == 45 && item->arg >= 11 && item->arg <= 14) {
		if (!fun_effects_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
		return;
	}

	if (item->action == 45 &&
	    ((g_page == FUN_MENU_NEARBY_PAGE && (item->arg == 7 || item->arg == 8 || item->arg == 10)) ||
	     (g_page == FUN_MENU_INSANITY_PAGE && item->arg == 15))) {
		if (!fun_extra_action(g_page, item->action, item->arg) &&
		    !chaos_more_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
		return;
	}
	/* v0.6 action ids 53 and 58 are shared by several areas; the handler picks by page. */
	if (g_page >= BODYGUARD_MENU_PAGE && g_page <= BODYGUARD_PLAYER_ACTIONS_PAGE) {
		if (!bodyguard_extra_post(g_page, item->action, item->arg) &&
		    !bodyguard_effects_post(g_page, item->action, item->arg) &&
		    !bodyguard_more_post(g_page, item->action, item->arg))
			bodyguard_menu_action(item->action, item->arg);
		return;
	}
	if (g_page >= WEAPON_MENU_PAGE && g_page <= WEAPON_GUNMODES_PAGE) {
		weapon_menu_action(item->action, item->arg);
		return;
	}
	switch (item->action) {
	case 43:
	case 50:
	case 58:
		/* Self rows only: post one mailbox request, the script tick performs it (no game
		 * call from the pad hook). Other pages with action 43/50/58 are not handled below,
		 * so they keep the fail sound they got from the old self_menu_action() fallthrough. */
		if (!self_menu_page(g_page)) { sound_hash(0x45021b6f); return; }
		if (!self_effects_request(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
		return;
	case PATCHES_ACTION_RESTORE:
		if (g_page >= OL_PATCHES_PAGE && g_page <= OL_PATCHES_MISSION_LIST_PAGE) {
			if (!patches_menu_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
			return;
		}
		break; /* action 72 of another page keeps its own handler below */
	case COMMUNITY_PRESETS_MENU_RELOAD:
	case COMMUNITY_PRESETS_MENU_READ:
		community_presets_menu_action(item->action, item->arg);
		return;
	case COMMUNITY_FAVORITES_MENU_RELOAD:
	case COMMUNITY_FAVORITES_MENU_READ:
		community_favorites_menu_action(item->action, item->arg);
		return;
	case SPOONER_MENU_ACTION_ATTACH_TRAILER:
	case SPOONER_MENU_ACTION_DETACH_TRAILER:
	case SPOONER_MENU_ACTION_TOW_PART:
		if (item->action == SPOONER_MENU_ACTION_TOW_PART && item->arg == SPOONER_TOW_TEST_MARKER) {
			ship_link_queue_current();
			return;
		}
		if (!spooner_trailer_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
		return;
	case SPOONER_MENU_ACTION_TYPE_NAME:
		if (g_page == SPOONER_MENU_PAGE_SPAWN && item->arg == 32) {
			if (!spooner_browser_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
			return;
		}
		/* fall through: the typed ped request is not handled by the browser */
	case SPOONER_MENU_ACTION_UNAVAILABLE:
	case SPOONER_MENU_ACTION_DELETE:
	case SPOONER_MENU_ACTION_MAP_ICONS:
	case SPOONER_MENU_ACTION_DROP_STASH:
	case SPOONER_MENU_ACTION_SPAWN_ANIMAL:
		if (spooner_effects_action(g_page, item->action, item->arg)) return;
		spooner_menu_action(item->action, item->arg);
		return;
	case CONSUMABLES_MENU_SPAWN:
		if (!consumables_effects_action(g_page, item->action, item->arg)) sound_hash(0x45021b6f);
		return;
	case 1:
		g_font[g_fontTarget] = item->arg;
		++g_rev;
		sound_hash(0x5e1d47a4);
		return;
	case 2: {
		typedef void (*PlaySound)(uintptr_t, uint32_t, uint32_t, int, int, float);
		((PlaySound)(uintptr_t)GAME_PLAY_SOUND)(GAME_SOUND_MANAGER, GTA6_HUD_SOUNDS[item->arg], 0xc39b8368, 0, 0,
		                                        -100.0f);
		return;
	}
	case 4:
		pad_reset_preview(g_pv);
		++g_rev;
		/* fall through */
	case 3: sound_hash(0x45021b6f); return;
	case 5: return;
	case 6:
	case 7:
	case 8:
	case 9:
	case 10:
	case 11:
	case 12: g_tpReq = item->action; return;
	case 13:
	case 14:
	case 15:
		g_tpPlace = item->arg;
		g_tpReq = item->action;
		return;
	/* Teleport > Map locations: 207 = teleport to icon row item->arg (the "Show" choice is a plain type-4 row) */
	/* Settings > Reset layout: the layout values back to their defaults */
	case 208:
		g_showScrollbar = 1;
		g_maxVisible = 18;
		g_menuScale = 100;
		g_menuAnchor = OL_LAYOUT_ANCHOR_RIGHT;
		g_menuOffX = 0;
		g_menuOffY = 0;
		go(g_page, g_sel);
		++g_valRev;
		++g_rev;
		return;
	case 207:
		g_maplocIdx = item->arg;
		g_tpReq = 104;
		return;
	/* Teleport > Nearby vehicles: 204 = warp into vehicle row item->arg, 205 = rescan */
	case 204:
		g_nvIdx = item->arg;
		g_tpReq = 103;
		return;
	case 205:
		nearveh_request_rescan();
		g_nvRescan = true;
		++g_rev;
		return;
	/* Teleport > Saved locations: 202 = go to location item->arg, 203 = reload the folder */
	case 202:
		g_tpSavedIdx = item->arg;
		g_tpReq = 102;
		return;
	case 203:
		savedloc_reload();
		return;
	case 206:
		g_tpReq = 106;
		return;
	/* Leonida v0.6 action 45 arg 4 = Teleport up, 55 arg 7 = Teleport to space. Its other 45/55 args are not ported. */
	case 45:
		if (item->arg == 4) g_tpReq = 100;
		return;
	case 55:
		if (item->arg == 7) g_tpReq = 101;
		return;
	/* Settings Menu (settings.c): 200 = save all settings, 201 = load the saved file. */
	case 200: settings_save(); return;
	case 201: settings_load(); return;
	case 16:
		g_mdlIdx = item->arg;
		g_mdlReq = 2;
		return;
	case 17:
		if (g_ofItems && item->arg >= 0 && item->arg < g_ofCount)
			g_ofReq = *(const int32_t*)((const uint8_t*)g_ofItems + (uint32_t)(item->arg << 5));
		return;
	case 18: g_nfReq = item->arg; return;
	case 19: g_wdReq = (int32_t)g_wdItems[g_wdFirst[g_wdSex] + item->arg]; return;
	case 20: g_wxReq = (int32_t)kWeather[item->arg].hash; return;
	case 21: g_wxReq = 1; return;
	case 22: g_tmReq = item->arg; return;
	case 23: g_fxReq = (int32_t)kFxLists[g_fxList].rows[item->arg].hash; return;
	case 24: g_fxReq = 1; return;
	case 25: g_vsIdx = item->arg; return;
	case 26: g_vsDelete = 1; return;
	case 27: g_vWash = 1; return;
	case 28:
		if (g_vcStyle >= -1 && (unsigned)item->arg < 2560) g_vcReq = (int32_t)g_wdItems[item->arg];
		return;
	case 29: g_rgbReq = 1; return;
	case 30: g_ncReq = 1; return;
	default: sound_hash(0x45021b6f); return;
	}
}

// 0x1e970
void change(const MenuItem* item, int32_t direction)
{
	int32_t* value = item->value;
	int32_t result;
	if (item->type == 4) {
		result = (int32_t)((uint32_t)*value + (uint32_t)direction);
		if (result < 0)
			result = item->max;
		else if (result > item->max)
			result = 0;
	} else if (item->type == 3) {
		if ((direction < 0 && *value <= item->min) || (direction > 0 && *value >= item->max)) {
			sound_hash(0xc9206cac);
			return;
		}
		result = (int32_t)((uint32_t)*value + (uint32_t)item->step * (uint32_t)direction);
		if (result < item->min)
			result = item->min;
		else if (result >= item->max)
			result = item->max;
	} else if (item->type == 2)
		result = *value ^ 1;
	else
		return;
	*value = result;
	if (value == &g_maxVisible) go(g_page, g_sel);   /* fewer rows: keep the selection inside the window */
	++g_valRev;
	pad_event(0x8000);
	sound_hash(0x5e1d47a4);
}

static void pad_change(const MenuItem *item, int32_t direction)
{
#ifdef OL_MDSL
	if (mdsl_page(g_page)) { (void)mdsl_step(g_page, g_sel, direction); return; }
#endif
	change(item, direction);
}

/* inlined into pad_hook @ 0x121d6-0x12261 (single call site, inlined in the original) */
static inline __attribute__((always_inline)) void pad_find_outfits(void)
{
	g_ofItems = 0;
	g_ofCount = 0;
	const uint8_t* table = *(const uint8_t* const*)(uintptr_t)GAME_OUTFIT_TABLE;
	const uint8_t* player = *(const uint8_t* const*)(uintptr_t)GAME_LOCAL_PED_POINTER;
	if (!table || !player) return;
	uint32_t count = *(const uint32_t*)table;
	const uint8_t* entries = *(const uint8_t* const*)(table + 8);
	if (!count || !entries) return;
	uint32_t hash = *(const uint32_t*)(*(const uint8_t* const*)(player + 0x20) + 0x68);
	uint32_t slot = hash;
	for (uint32_t left = count; left; --left, ++slot) {
		const uint8_t* entry = entries + (size_t)(slot & (count - 1)) * 24;
		uint32_t key = *(const uint32_t*)entry;
		if (!key) break;
		if (key == hash) {
			g_ofItems = *(void* const*)(entry + 16);
			if (g_ofItems) g_ofCount = *(const int32_t*)(entry + 12);
			break;
		}
	}
}

static int32_t debug_entry_arg[9];
static void pad_remember_current(void)
{
	if (g_depth > 0 && g_depth <= 8)
		debug_remember_row(g_page, g_stackPage[g_depth - 1], debug_entry_arg[g_depth], g_sel);
}

/* Shared with menu_run. The controller ignores the success flag. */
int pad_enter(const MenuItem* item, int source, int row)
{
	int page = esp_menu_route(item->page), arg = item->arg, parent = g_page;
	if (objectbrowser_page(page) && (g_depth >= 8 ||
	    (page == OBJECTBROWSER_MODELS && !objectbrowser_select_category(arg)))) {
	    sound_hash(0x45021b6f);
	    return 0;
	}

	if (page == OL_PATCHES_MISSION_LIST_PAGE &&
	    (g_depth >= 8 || !patches_menu_select_chapter(source >= 0 ? source : parent, arg))) {
		sound_hash(0x45021b6f);
		return 0;
	}
	if (spooner_browser_page(page) && (g_depth >= 8 || !spooner_browser_enter(page, arg))) {
		sound_hash(0x45021b6f);
		return 0;
	}
	if ((ipl_menu_page(page) || gamemods_menu_page(page)) && !page_items(page)) { sound_hash(0x45021b6f); return 0; }
	if (page == OL_WORLD_PICK_PEDS_PAGE && !world_rest_menu_count(page)) { sound_hash(0x45021b6f); return 0; } /* v0.6 p150 has no static rows yet */
	if (page == 41) {
		int from = source >= 0 ? source : parent;
		if (from == OL_VEHSUB_PAINT_PAGE) {
			if (g_depth >= 8 || !paint_preview_style(from, arg)) return 0;
		} else if (arg == 84 || (arg >= 111 && arg < 1000)) return 0;
	}
	/* MCP selects a source row only after validation. The pad is already on that row. */
	if (source >= 0) {
		go(source, row);
		parent = source;
	}
	pad_remember_current();
	if (g_depth < 8) {
		g_stackPage[g_depth] = g_page;
		g_stackSel[g_depth] = g_sel;
		++g_depth;
	}
	debug_entry_arg[g_depth] = arg;
	switch (page) {
	case 2:
		g_fontTarget = arg;
		go(page, g_font[arg]);
		break;
	case 9:
		g_imgDict = arg;
		if ((UINT64_C(0x3fffffffe3cf01) >> (arg & 63)) & 1)
			g_reqTxd = (uint64_t)kImgDicts[arg].hash | (uint64_t)kImgDicts[arg].label_hash << 32;
		goto special;
	case 13: g_placeCat = arg; goto special;
	case 15: g_secretCat = arg; goto special;
	case 16: {
		pv_scan();
		goto special;
	}
	case 18: g_modelCat = arg; goto special;
	case BMP_MODELS_PAGE: bodyguard_model_picker_select(arg); goto special;
	case 20: pad_find_outfits(); goto special;
	case 23:
		if (arg >= 16) {
			g_wdCat = arg - 16;
			wd_scan();
			arg = 2;
		}
		g_wdSex = arg;
		goto special;
	case 24: {
		g_wdCat = arg;
		wd_scan();
		goto special;
	}
	case 25:
		g_wdGroup = arg;
		g_wdGroupN = 0;
		g_wdGroupFirst = 0;
		for (int i = 0; i < 515; ++i) {
			if (((const uint8_t*)&kWdCats[i])[18] == arg) {
				if (!g_wdGroupN) g_wdGroupFirst = i;
				++g_wdGroupN;
			}
		}
		goto special;
	case 26:
		g_wvN = 0;
		g_wvScan = 1;
		goto special;
	case 27: g_bsScan = 1; goto special;
	case 35: g_fxList = arg; goto special;
	case 39: g_vehClass = arg; goto special;
	case 40:
		g_vcRowN = 0;
		g_vcScan = 2;
		goto special;
	case 41:
		if (parent == OL_VEHSUB_PAINT_PAGE) {
			g_vcCat = -1;
			g_vcStyle = paint_preview_style(parent, arg);
		} else if (arg < 1000) {
			g_vcCat = arg;
			g_vcStyle = -1;
		} else
			g_vcStyle = arg - 1000;
		g_vcN = 0;
		g_vcScan = 1;
		goto special;
	case 43: g_vcGroup = arg; goto special;
	case 44:
		g_vcCat = arg;
		goto special;
	special:
		go(page, 0);
		++g_rev;
		break;
	default: {
		int selection = -1, count = page_items(page);
		MenuItem candidate;
		char label[256];
		g_lblQuiet = true;
		int recalled = debug_recalled_row(page, parent, arg, count);
		if (recalled >= 0 && get_item(page, recalled, &candidate, label) && candidate.type != 5 && candidate.type != 6)
			selection = recalled;
		for (int i = 0; selection < 0 && i < count; ++i) {
			if (get_item(page, i, &candidate, label) && candidate.type != 5 && candidate.type != 6) {
				selection = i;
				break;
			}
		}
		g_lblQuiet = false;
		go(page, selection);
		break;
	}
	}
	++g_rev;
	sound_hash(0x45021b6f);
	return 1;
}

/* inlined into pad_hook @ 0x123e0-0x126ca */
static bool pad_repeat(int held, int32_t* previous, int32_t* frames, bool* repeated)
{
	if (held != *previous) {
		*previous = held;
		*frames = 0;
		*repeated = false;
		return held != 0;
	}
	uint32_t old = (uint32_t)*frames;
	uint32_t next = old + 1;
	*frames = (int32_t)next;
	*repeated = held && next != 0;
	return held && (!next || next >= 14 || ((old & 1) && old - 5 < 8));
}

#include "pad_preview.inc"

// 0x10170
uint32_t g_padButtons;

/* Tick watchdog bookkeeping lives in pad_watch.h (host-tested); the resident loader reads the words it writes once a second. */
static PadWatch g_padWatch;

int pad_hook(int handle, uint32_t* pad)
{
	typedef int (*PadCallback)(int, uint32_t*);
	int result = ((PadCallback)g_orig)(handle, pad);
	int forced = pad_watch_call(&g_padWatch, (volatile uint32_t*)g_args, &g_handle0, handle);
	if (handle != g_handle0 || result || !pad) {
		if (handle == g_handle0) ol_delete_cancel(&deletion);
#ifdef OL_PANDAMART
		if (handle == g_handle0) pm_cancel();
#endif
#ifdef OL_PAD_TICK
		/* The gate blocks (foreign handle, failing pad read) but the loader's watchdog saw no tick and asked for one. */
		if (forced) {
			void script_hook(void);
			++g_frame;
			script_hook();
		}
#else
		(void)forced;
#endif
		return result;
	}
	pad_watch_passed(&g_padWatch, (volatile uint32_t*)g_args);

	++g_frame;
	unsigned log_index = (unsigned)__atomic_fetch_add(&g_hookPos, 1, __ATOMIC_SEQ_CST);
	g_hookLog[log_index & 63] = 0x50;
	uint32_t buttons = *pad;
	g_padButtons = buttons;   /* tick-side readers (noclip) want the raw word, not the menu-filtered copy */
	if (g_dbgOn) {
		uint32_t lo, hi;
		__asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
		g_padTsc = (uint64_t)hi << 32 | lo;
	}
	if (g_dbgOn == 2) {
		uint32_t index = (uint32_t)__atomic_fetch_add(&g_evtPos, 1, __ATOMIC_SEQ_CST) & 255;
		uint32_t frame = (uint32_t)g_frame;
		uint8_t acquire = g_acqFrame == g_frame ? (uint8_t)g_acqIdx : 0;
		uint32_t lo, hi;
		__asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
		(void)hi;
		g_evt[index] = (DebugEvent){frame, 7, acquire, 0, lo - (uint32_t)g_padTsc};
	}
	if (g_fakeFrames) {
		buttons |= (uint32_t)g_fakePad;
		--g_fakeFrames;
	}
	dbg_sample();
	if (!(g_frame & 31)) pv_scan();
	pad_preview_sort();

	/* ctrl+0x800 header: ext pointer at +0, status/ack/value words at +0x10/+0x14/+0x18 */
	volatile uint32_t* external = (volatile uint32_t*)(uintptr_t)UI_EXT_POINTER_ADDRESS;
	if (external[4] == 1) {
		external[6] = (uint32_t)g_open;
		g_open = 0;
		++g_rev;
		external[4] = 2;
		external[5] = 1;
	}
#ifdef OL_PANDAMART
	/* Before menu edges, repeats and the slower script tick. Never forward
	 * synthetic pad samples to the shop or a modal button to the game. */
	uint32_t consumed = pm_pad_filter(*pad);
	*pad &= ~consumed;
	g_padButtons &= ~consumed;
	buttons &= ~consumed;
#endif
	/* Settings > Hotkeys: every valid sample feeds the chord detector, blocked ones included (they only
	 * advance its previous-sample word). Blocked while the menu is open, a game UI or our OSK is up, or the
	 * menu toggle itself (L3 + Square) is held: nothing is consumed then, so the toggle keeps its buttons.
	 * The `buttons` copy above stays whole for the existing menu logic; R3 itself is never consumed. */
	const uint32_t hotkey_buttons = settings_hotkeys_pad(buttons,
		g_open || g_ui_active || savedloc_osk_busy() || (buttons & 0x8002) == 0x8002);
	*pad &= ~hotkey_buttons;
	*pad = weapon_gravity_filter(*pad, g_open || g_ui_active || savedloc_osk_busy());
	if (!g_open || g_ui_active) ol_delete_cancel(&deletion);
	bool search_release = debug_search_release(buttons, g_open && !g_ui_active && g_debugSearchPage);
	if (!g_open) (void)debug_search_take(-1, 0, 0);
	if (!g_ui_active) {
		int back = (buttons >> 13) & 1, ok = (buttons >> 14) & 1;
		bool back_edge = back && !g_prevBack, ok_edge = ok && !g_prevOk;
		int combo = (buttons & 0x8002) == 0x8002;
		if (combo && !g_prevCombo) {
			ol_delete_cancel(&deletion);
			if (g_open) pad_remember_current();
			g_open ^= 1;
			g_reqUi = g_open;
			sound_hash(kMenuSound[g_open == 0]);
			g_depth = 0;
			g_lblQuiet = false;
			go(0, 0);
			++g_rev;
		}
		g_prevCombo = combo;
		g_prevBack = back;
		g_prevOk = ok;
		if (g_open) {
			pad_preview_refresh();
			if (g_lblNew) {
				g_lblNew = 0;
				++g_rev;
			}
			g_lblQuiet = true;
			int32_t match = debug_search_take(g_page, page_items(g_page), get_item);
			g_lblQuiet = false;
			if (match >= 0 && !back_edge && !ok_edge && !combo) go(g_page, match);
			if (search_release) (void)debug_search_post(g_page, g_sel, page_items(g_page));
			MenuItem item;
			char label[256];
			int valid = get_item(g_page, g_sel, &item, label);
			/* Pad-only guard: MCP run_action is deliberately unaffected. */
			bool handled = ol_delete_filter(&deletion, g_page, g_sel, valid ? &item : NULL,
			                                (uint32_t)g_frame, buttons, ok_edge, back_edge);
			if (!handled && back_edge) {
				pad_remember_current();
				if (!g_depth) {
					g_open = 0;
					sound_hash(0x2505a370);
				} else {
					--g_depth;
					go(g_stackPage[g_depth], g_stackSel[g_depth]);
					sound_hash(0x37418674);
				}
				++g_rev;
			} else if (!handled && ok_edge && valid) {
				if (item.type == 1)
					pad_enter(&item, -1, 0);
				else if ((item.type == 4 && item.action) || item.type == 0)
					run_action(&item);
				else if (item.type == 4 || item.type == 2)
					pad_change(&item, 1);
				else if (item.type == MENU_ITEM_BROWSE && g_page >= 54 && g_page <= 58)
					anim_effects_quick(g_page - 54, g_sel, g_animTarget); /* Quick preset rows, v0.6 action 53 */
			}
#ifdef OL_PANDAMART
			if (ok_edge && pm_focused()) { /* Cross opened the modal on this sample */
				consumed = pm_pad_filter(*pad);
				*pad &= ~consumed;
				g_padButtons &= ~consumed;
				buttons &= ~consumed;
			}
#endif
			int nav = (int)((buttons >> 4) & 1) | (int)((buttons >> 5) & 2);
			bool repeated;
			if (pad_repeat(nav, &g_navHeld, &g_navFrames, &repeated) && nav != 3) {
				int count = page_items(g_page), selection = g_sel, direction = (nav & 2) - 1;
				g_lblQuiet = true;
				for (int i = 0, candidate = selection + direction; i < count; ++i, candidate += direction) {
					int index = ((candidate % count) + count) % count;
					MenuItem row;
					char row_label[256];
					if (get_item(g_page, index, &row, row_label) && row.type != 5 && row.type != 6) {
						selection = index;
						break;
					}
				}
				g_lblQuiet = false;
				go(g_page, selection);
				sound_hash(0xa36048b4);
			}
			int lr = (int)((buttons >> 7) & 1) | (int)((buttons >> 4) & 2);
			if (pad_repeat(lr, &g_lrHeld, &g_lrFrames, &repeated) && lr != 3 && !back_edge && !ok_edge && valid &&
			    (!repeated || item.type != 2))
				pad_change(&item, (lr & 2) - 1);
		}
	}
	pad_preview_draw();
	g_args->pad_status = *pad;
	if (!g_args->probe_trigger) run_probe(g_args);
#ifdef OL_PAD_TICK
	/* De menu-tick vanuit de padtick, zonder enige patch in de codepagina van het spel.
	 * Niet elke padtick: de volledige tick met alle modules is te zwaar voor de invoercallback
	 * en het spel viel na een minuut om. Eén op de vier houdt hem op ongeveer 10 Hz. */
	{
		void script_hook(void);
#ifndef OL_TICK_DIV
#define OL_TICK_DIV 4
#endif
		if (((uint32_t)g_frame % OL_TICK_DIV) == 0 || forced) script_hook();
	}
#else
	(void)forced;
#endif
	return result;
}
