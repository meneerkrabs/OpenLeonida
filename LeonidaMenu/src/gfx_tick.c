#include "community_favorites_menu.h"
#include "mdsl_runtime.h"
#include "community_presets_menu.h"
#include "gfx.h"
#include "bodyguard_model_picker.h"
#include "layout.h"
#include "menu_presentation.h"
#include "layout_anchor.h"
#include "menu_geometry.h"
#include "globals.h"
#include "items.h"
#include "spooner_menu.h"
#include "spooner_browser.h"
#include "objectbrowser.h"
#include "fun_menu.h"
#include "consumables_menu.h"
#include "weapon_menu.h"
#include "bodyguard_menu.h"
#include "self_menu.h"
#include "teleport_rest_menu.h"
#include "world_rest_menu.h"
#include "debug_menu.h"
#include "camera_menu.h"
#include "playermodel_menu.h"
#include "esp_menu.h"
#include "vehsub_menu.h"
#include "paint_preview.h"
#include "vehx_menu.h"
#include "xml_slots_effects.h"
#include "xml_slots_menu.h"
#include "patches_menu.h"
#include "settings_hotkeys_menu.h"
#include "wanted_menu.h"
#include "stats_menu.h"
#include "viceonline_menu.h"
#include "ipl_menu.h"
#include "particles_menu.h"
#include "gamemods_menu.h"
#include "pad.h"
#include "runtime.h"
#include "tables.h"
#include "offsets.h"

#define TICK_SET ((UiMemberFn)(uintptr_t)GAME_UI_SET_MEMBER)
#define TICK_GET ((UiMemberFn)(uintptr_t)GAME_UI_GET_MEMBER)
#define TICK_CREATE ((UiCreateFn)(uintptr_t)GAME_UI_CREATE_OBJECT)
#define TICK_INVOKE ((UiInvokeFn)(uintptr_t)GAME_UI_INVOKE_METHOD)

// Inlined into gfx_tick at 0xc610-0xfe9e.
static UiValue* tick_value(UiValue* v, uint32_t type, uint64_t bits)
{
	v->extra = 0;
	v->value = bits;
	*(UiValueHead*)v = (UiValueHead){UINT64_MAX, UINT64_MAX, 0, type, 0};
	return v;
}

// Inlined into gfx_tick at 0xc610-0xfe9e.
static void tick_set(UiValue* v, void* movie, uintptr_t object, const char* name, uint32_t type, uint64_t value)
{
	TICK_SET(movie, object, name, tick_value(v, type, value), 0, 0);
}

// Inlined into gfx_tick at 0xc610-0xfe9e.
static void tick_number(UiValue* v, void* movie, uintptr_t object, const char* name, double number)
{
	union {
		double d;
		uint64_t u;
	} bits = {.d = number};
	tick_set(v, movie, object, name, 5, bits.u);
}

// Inlined into gfx_tick at 0xc610-0xd59c.
static void tick_add_child(void* movie, UiValue* field)
{
	TICK_INVOKE(movie, UI_ROOT, 0, "addChild", field, 1);
}

// Inlined into gfx_tick at 0xc610-0xd59c.
static void tick_ensure_field(void* movie, unsigned offset)
{
	UiValue* field = UI_FIELD(offset);
	if (!field->type) new_field(movie, field);
}

// Inlined into gfx_tick at 0xc610-0xd59c.
static void tick_shape(void* movie, unsigned offset, unsigned graphics_offset)
{
	UiValue *shape = UI_FIELD(offset), *graphics = UI_FIELD(graphics_offset);
	if (shape->type) return;
	*shape = (UiValue){UINT64_MAX, UINT64_MAX, 0, 0, 0, 0, 0};
	if (TICK_CREATE(movie, shape, "flash.display.Shape", 0, 0, 0)) {
		tick_add_child(movie, shape);
		*graphics = (UiValue){UINT64_MAX, UINT64_MAX, 0, 0, 0, 0, 0};
		TICK_GET(movie, shape->value, "graphics", graphics, 0, 0);
	}
}

// Inlined into gfx_tick at 0xc610-0xd59c.
static bool tick_init(void* movie, void* hud)
{
	if (UI_U64(0) != UI_CONTROL_MAGIC || UI_U64(8) != (uintptr_t)hud) {
		UiValue* root = UI_FIELD(0x18);
		*root = (UiValue){UINT64_MAX, UINT64_MAX, 0, 0, 0, 0, 0};
		if (!((UiCreateFn)(uintptr_t)GAME_UI_FIND_OBJECT)(movie, root, "root", 0, 0, 0)) return false;
		new_field(movie, UI_FIELD(0x48));
		new_field(movie, UI_FIELD(0x78));
		UI_U64(0x10) = 0;
		UI_U64(0) = UI_CONTROL_MAGIC;
		UI_U64(8) = (uintptr_t)hud;
	} else if (UI_U32(0x14) == 0x23)
		return true;

	/* The original unrolls the field groups of this table completely (each
	   row becomes an inline "if (!field->type) new_field(...)" chain) but
	   keeps the 18-row groups as loops; the pragmas reproduce that. */
#define TICK_UNROLL _Pragma("clang loop unroll(full)")
	const unsigned first[] = {0x138, 0xd8, 0x108};
	TICK_UNROLL for (unsigned i = 0; i < sizeof(first) / sizeof(first[0]); ++i) tick_ensure_field(movie, first[i]);
	for (unsigned i = 0; i < 18; ++i) tick_ensure_field(movie, 0x168 + i * 0x30);
	const unsigned fields[] = {0x4c8, 0x500, 0x530, 0x560, 0x590, 0x5c0, 0x1180, 0x11e0, 0x1210, 0x11b0, 0x1240};
	TICK_UNROLL for (unsigned i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i)
		tick_ensure_field(movie, fields[i]);
	TICK_UNROLL for (unsigned i = 0; i < 20; ++i) tick_ensure_field(movie, 0x980 + i * 0x30);
	for (unsigned i = 0; i < 18; ++i) {
		tick_ensure_field(movie, 0x620 + i * 0x30);
		((uint8_t*)UI_PTR(0xd40))[i] = 0xff;
	}
	for (unsigned i = 0; i < 6; ++i) tick_shape(movie, 0xd58 + i * 0x30, 0xe78 + i * 0x30);
	icons_init(movie);
	icons_style(movie);
	(void)pm_init(movie);
	const unsigned overlays[] = {0x5c0, 0x500, 0x530, 0x560, 0x590, 0xd8, 0x108};
	TICK_UNROLL for (unsigned i = 0; i < sizeof(overlays) / sizeof(overlays[0]); ++i)
		tick_add_child(movie, UI_FIELD(overlays[i]));
	rect(movie, UI_FIELD(0x4c8), 0x2ec4, 2804.0, 604.0, 805.0, 64.0, 1.0);
	for (unsigned i = 0; i < 18; ++i) tick_add_child(movie, UI_FIELD(0x168 + i * 0x30));
	TICK_UNROLL for (unsigned i = 0; i < 31; ++i) tick_ensure_field(movie, 0x1270 + i * 0x30);
	tick_shape(movie, 0x1840, 0x1870);
	UI_U32(0x4fc) = UINT32_MAX;
	UI_U32(0x14) = 0x23;
	return true;
}

/* The 15-frame gate: the original reloads the stored frame before both the
   resync store and the "due" comparison, so the comparison sees the value
   read at entry (see 0xd726/0xd8e0).  Returns the reloaded value. */
static uint32_t tick_resync_frame(uint32_t* stored)
{
	uint32_t due = *stored;
	if ((int32_t)(due - (uint32_t)g_frame) >= 16) *stored = (uint32_t)g_frame;
	return due;
}

// Inlined into gfx_tick at 0xd59d-0xd9d9, 0xe0b7-0xe2eb.
static void tick_icon_loaders(UiValue* v, void* movie)
{
	uint8_t* ext = UI_EXT;
	if (!ext) return;
	if (g_iconsOn && (*(uint64_t*)ext != UI_ICON_MAGIC || *(uint32_t*)(ext + 0x11b0) != 2)) {
		icons_init(movie);
		icons_style(movie);
		const unsigned overlays[] = {0x5c0, 0x500, 0x530, 0x560, 0x590, 0xd8, 0x108};
		for (unsigned i = 0; i < sizeof(overlays) / sizeof(overlays[0]); ++i)
			tick_add_child(movie, UI_FIELD(overlays[i]));
		UI_U32(0x4fc) = UINT32_MAX;
	}
	if (g_iconsOn && (uintptr_t)ext != (uintptr_t)-0x8000 && *(uint64_t*)(ext + 0x8000) != UI_MARKER_MAGIC) {
		(void)pm_init(movie);
		UI_U32(0x4fc) = UINT32_MAX;
	}
	uint32_t* next = (uint32_t*)(ext + 0x11ac);
	uint32_t due = tick_resync_frame(next);
	if (g_iconsOn && *(uint64_t*)ext == UI_ICON_MAGIC && (int32_t)((uint32_t)g_frame - due) >= 0) {
		*next = (uint32_t)g_frame + 15;
		bool ready[7];
#pragma clang loop unroll(disable)
		for (unsigned i = 0; i < 7; ++i) ready[i] = txd_ready(kIconTxd[i]);
		for (unsigned i = 0; i < 69; ++i) {
			UiValue* loader = &((UiValue*)(ext + 0x430))[i];
			if (ext[0x1120 + i] || !loader->type) continue;
			if (TICK_GET(movie, loader->value, "width", tick_value(v, 0, 0), 0, 0) && v->type == 5 && v->value) {
				ext[0x1120 + i] = 1;
				continue;
			}
			unsigned dict = i < 18 ? 0 : i < 36 ? 1 : i < 54 ? 3 : i == 54 ? 2 : i < 67 ? 4 : (uint8_t)(i + 0xc2);
			if (ready[dict]) TICK_INVOKE(movie, loader->value, 0, "load", &((UiValue*)(ext + 0x10))[dict], 1);
		}
	}
	uint8_t* pm = ext + 0x8000;
	next = (uint32_t*)(pm + 0xa8c);
	due = tick_resync_frame(next);
	if (g_iconsOn && *(uint64_t*)pm == UI_MARKER_MAGIC && (int32_t)((uint32_t)g_frame - due) >= 0) {
		*next = (uint32_t)g_frame + 15;
		bool ready = txd_ready(UINT64_C(0x75c5206aef67001b));
		for (unsigned i = 0; i < 46; ++i) {
			UiValue* loader = &((UiValue*)(pm + 0x190))[i];
			if (pm[0xa30 + i] || !loader->type) continue;
			if (TICK_GET(movie, loader->value, "width", tick_value(v, 0, 0), 0, 0) && v->type == 5 && v->value)
				pm[0xa30 + i] = 1;
			else if (ready)
				TICK_INVOKE(movie, loader->value, 0, "load", &((UiValue*)(pm + 0x10))[i >= 36], 1);
		}
	}
}

// Inlined into gfx_tick at 0xf78d-0xfb48 (the original has no out-of-line copy).
static inline __attribute__((always_inline)) const char* tick_label(const char* fallback, uint32_t hash)
{
	for (unsigned i = 0; i < 64; ++i)
		if (g_lbl[i].hash == hash) return g_lbl[i].ready && g_lbl[i].text[0] ? g_lbl[i].text : fallback;
	if (!g_lblQuiet) {
		unsigned slot = (unsigned)g_lblNext++ & 63;
		g_lbl[slot].ready = 0;
		g_lbl[slot].hash = hash;
	}
	return fallback;
}

// Inlined into gfx_tick at 0xf56c-0xfb48.
static const char* tick_title(int page)
{
#ifdef OL_MDSL
	if (mdsl_page(page)) return mdsl_title(page);
#endif
	if (objectbrowser_page(page)) return objectbrowser_title(page);

	if (spooner_browser_page(page)) return spooner_browser_title(page);
	if (settings_hotkeys_menu_page(page)) return settings_hotkeys_menu_title(page);
	if (debug_menu_page(page)) return debug_menu_title(page);
	if (playermodel_menu_page(page)) return playermodel_menu_title(page);
	if (camera_menu_page(page)) return camera_menu_title(page);
	const uint8_t* wb;
	if (teleport_rest_menu_page(page)) return teleport_rest_menu_title(page);
	if (world_rest_menu_page(page)) return world_rest_menu_title(page);
	if (esp_menu_page(esp_menu_route(page))) return esp_menu_title(esp_menu_route(page));
	if (ipl_menu_page(page)) return ipl_menu_title(page);
	if (particles_menu_page(page)) return particles_menu_title(page);
	if (gamemods_menu_page(page)) return gamemods_menu_title(page);
	if (viceonline_menu_page(page)) return viceonline_menu_title(page);
	if (wanted_menu_page(page)) return wanted_menu_title(page);
	if (stats_menu_page(page)) return stats_menu_title(page);
	if (vehsub_menu_page(page)) return vehsub_menu_title(page);
	if (vehx_menu_page(page)) return vehx_menu_title(page);
	if (xml_slots_menu_page(page)) return xml_slots_menu_title(page);
	if (patches_menu_page(page)) return patches_menu_title(page);
	switch (page) {
	case 1: return "Debug Menu";
	case 2: return g_fontTarget == 0 ? "Header font" : g_fontTarget == 1 ? "Footer font" : "Options font";
	case 3: return "Sounds";
	case 4: return "Preview";
	case 5: return "Sub Menu";
	case OL_SELF_PAGE:
	case OL_SELF_HEALTH_PAGE:
	case OL_SELF_MOVE_PAGE:
	case OL_SELF_ABILITIES_PAGE:
	case OL_SELF_STEALTH_PAGE:
	case OL_SELF_POSSESS_PAGE:
	case OL_SELF_LOOK_PAGE:
	case OL_SELF_FLIGHT_PAGE: return self_menu_title(page);
	case 220:
	case 221: return bodyguard_model_picker_title(page);
	case BODYGUARD_MENU_PAGE:
	case BODYGUARD_ANIMATIONS_PAGE:
	case BODYGUARD_FACE_PAGE:
	case BODYGUARD_CONVOY_PAGE:
	case BODYGUARD_ATTACKERS_PAGE:
	case BODYGUARD_OTHER_PEDS_PAGE:
	case BODYGUARD_PLAYER_ACTIONS_PAGE: return bodyguard_menu_page_title(page);
	case WEAPON_MENU_PAGE:
	case WEAPON_INVENTORY_PAGE:
	case WEAPON_AIMBOT_PAGE:
	case WEAPON_BULLETS_PAGE:
	case WEAPON_FUNGUNS_PAGE:
	case WEAPON_GUNMODES_PAGE: return weapon_menu_title(page);
	case CONSUMABLES_MENU_PAGE: return CONSUMABLES_MENU_TITLE;
	case CONSUMABLES_FOOD_PAGE: return "Food";
	case CONSUMABLES_DRINKS_PAGE: return "Drinks";
	case CONSUMABLES_MEDICAL_PAGE: return "Medical & armor";
	case CONSUMABLES_OTHER_PAGE: return "Other";
	case FUN_MENU_PAGE: return FUN_MENU_TITLE;
	case FUN_MENU_CHAOS_PAGE: return FUN_MENU_CHAOS_TITLE;
	case FUN_MENU_NEARBY_PAGE: return FUN_MENU_NEARBY_TITLE;
	case FUN_MENU_INSANITY_PAGE: return FUN_MENU_INSANITY_TITLE;
	case FUN_MENU_WORLD_PAGE: return FUN_MENU_WORLD_TITLE;
	case FUN_MENU_ALIEN_PAGE: return FUN_MENU_ALIEN_TITLE;
	case SPOONER_MENU_PAGE_OBJECTS: return SPOONER_MENU_OBJECTS_TITLE;
	case SPOONER_MENU_PAGE_SPAWN: return SPOONER_MENU_SPAWN_TITLE;
	case SPOONER_MENU_PAGE_REMOVE: return SPOONER_MENU_REMOVE_TITLE;
	case SPOONER_MENU_PAGE_EXTRAS: return SPOONER_MENU_EXTRAS_TITLE;
	case SPOONER_MENU_PAGE_SETTINGS: return SPOONER_MENU_SETTINGS_TITLE;
	case SPOONER_MENU_PAGE_TOWING: return SPOONER_MENU_TOWING_TITLE;
	case 6: return "Textures";
	case 7: return "Blips";
	case 8: return "Images";
	case 9: return kImgDicts[g_imgDict].name;
	case 10: return "Animated";
	case 11: return "Teleport";
	case 12: return "Places";
	case 13: {
		const CategoryRow* c = &kPlaceCats[g_placeCat];
		const char* s = kPlaceText + c->text_offset;
		return ((UINT64_C(0x844800005441) >> (g_placeCat & 63)) & 1) ? s : tick_label(s, c->label_hash);
	}
	case 14: return "Secrets";
	case 15: {
		const CategoryRow* c = &kSecretCats[g_secretCat];
		const char* s = kSecretText + c->text_offset;
		return ((UINT64_C(0x3240000) >> (g_secretCat & 63)) & 1) ? s : tick_label(s, c->label_hash);
	}
	case 16: return "Personal vehicles";
	case 17: return "Model Changer";
	case 18: {
		const CategoryRow* c = &kModelCats[g_modelCat];
		const char* s = kModelText + c->text_offset;
		return g_modelCat == 11 ? tick_label(s, c->label_hash) : s;
	}
	case 19: return "Player Model Menu";
	case 20: return "Ready outfits";
	case 21: return "Notification Menu";
	case 22: return "Outfit Changer";
	case 23:
		wb = (const uint8_t*)&kWdCats[g_wdCat];
		return (wb[19] & 4) ? cat_name(kWdText + *(const uint32_t*)(wb + 8), *(const uint32_t*)(wb + 4))
		                    : kWdSex[g_wdSex];
	case 24:
		wb = (const uint8_t*)&kWdCats[g_wdCat];
		return *(const uint32_t*)(wb + 4) ? tick_label(kWdText + *(const uint32_t*)(wb + 8), *(const uint32_t*)(wb + 4))
		                                  : kWdText + *(const uint32_t*)(wb + 8);
	case 25: return kWdText + kWdGroupOff[g_wdGroup];
	case 26: return "Variants";
	case 27: return "Body shape";
	case 28: return "ESP";
	case 29: return "World Menu";
	case 30: return "Weather Menu";
	case 31: return "Main Menu";
	case 32: return "Time Menu";
	case 33: return "Misc Menu";
	case 34: return "Post effects";
	case 35: return kFxLists[g_fxList].name;
	case 36: return "Water Menu";
	case 37: return "Vehicle Menu";
	case 38: return "Spawn";
	case 39: return kVehText + kVehClass[g_vehClass].text_offset;
	case 40: return "Customize";
	case 41:
		if (g_vcStyle < -1) return paint_preview_title(g_vcStyle);
		return g_vcCat < -1 ? "Paint" : g_vcCat < 0 ? "Styles" : vc_cat_name(g_vcCat);
	case 42: return "Paint";
	case 43: {
		const ItemNamedHash* c = &kVehGroup[g_vcGroup];
		return (g_vcGroup & ~4) == 2 ? c->name : tick_label(c->name, c->hash);
	}
	case 44: {
		const VehicleCategoryRow* c = &kVehCat[g_vcCat];
		const char* s = kVehCatNames + c->name_offset;
		uint32_t mask = 1u << (g_vcCat & 31);
		return !(kShopCatHasLabel[g_vcCat >> 5] & mask) || (kShopCatGeneric[g_vcCat >> 5] & mask)
		           ? s
		           : tick_label(s, c->hash);
	}
	case 45: return "Movement & height";
	case 46: return "Settings Menu";
	case 47: return "Saved locations";
	case 48: return "Nearby vehicles";
	case 49: return "Map locations";
	case COMMUNITY_MAP_INDEX_PAGE: return "Saved maps (XML)";
	case COMMUNITY_VEHICLE_INDEX_PAGE: return "Saved vehicles (XML)";
	case COMMUNITY_GARAGE_MENU_PAGE: return COMMUNITY_GARAGE_MENU_TITLE;
	case COMMUNITY_OUTFIT_MENU_PAGE: return COMMUNITY_OUTFIT_MENU_TITLE;
	case COMMUNITY_FAVORITES_MENU_PAGE: return COMMUNITY_FAVORITES_MENU_TITLE;
	case 53: return "Animations Menu";
	case 54: return "Dances (view only)";
	case 55: return "Strip club (view only)";
	case 56: return "Sexy (view only)";
	case 57: return "Gestures (view only)";
	case 58: return "Fun (view only)";
	default: return "Main Menu";
	}
}

/* Non-static accessor for the menu MCP tools (mcp_menu.c): the title the header would show for a page. */
const char* menu_page_title(int page)
{
	return tick_title(page);
}

#include "gfx_anim.inc"

static bool layout_member_matches(UiValue* v, void* movie, uintptr_t root, const char* name, double wanted, double tolerance)
{
	if (!TICK_GET(movie, root, name, tick_value(v, 0, 0), 0, 0) || v->type != 5) return false;
	union { uint64_t u; double d; } actual = {.u = v->value};
	double delta = actual.d - wanted;
	return delta >= -tolerance && delta <= tolerance;
}

/* The HUD can restore the root transform independently of our settings. */
static void layout_root_tick(UiValue* v, void* movie)
{
	uintptr_t root = UI_ROOT;
	if (!root) return;
	/* Settings > Layout: width, scale, anchor and offsets in one transform; the defaults give the old path. */
	OlLayoutTransform t = settings_hotkeys_transform();
	if (layout_member_matches(v, movie, root, "scaleX", t.scale_x, 0.0005) &&
	    layout_member_matches(v, movie, root, "scaleY", t.scale_y, 0.0005) &&
	    layout_member_matches(v, movie, root, "x", t.x, 0.1) &&
	    layout_member_matches(v, movie, root, "y", t.y, 0.1)) return;
	tick_number(v, movie, root, "scaleX", t.scale_x);
	tick_number(v, movie, root, "scaleY", t.scale_y);
	tick_number(v, movie, root, "x", t.x);
	tick_number(v, movie, root, "y", t.y);
}

// 0xc610
void gfx_tick(void* hud)
{
	uintptr_t holder = *(uintptr_t*)((uint8_t*)hud + 0xc0);
	if (!holder) return;
	void* movie = *(void**)(holder + 0x18);
	if (!movie || !tick_init(movie, hud)) return;
	UiValue* v = UI_SCRATCH;
	tick_icon_loaders(v, movie);
	layout_root_tick(v, movie);
	bool visible = g_open && !g_ui_active;
	anim_tick(v, movie, UI_ROOT, hud, !visible);
	int32_t row_count = page_items(g_page);
	OlMenuGeometry geometry = settings_hotkeys_geometry(row_count);
	/* Redraw when the body size changes or when one of the layout settings that repaint rows/icons changed. */
	static double last_body_height = -1.0;
	static int32_t last_header_height = -1, last_row_height = -1, last_header_images = -1, last_row_icons = -1,
	               last_version_text = -1;
	bool geometry_changed = last_body_height != geometry.body_height;
	geometry_changed |= last_header_height != g_olHeaderHeight;
	geometry_changed |= last_row_height != g_olRowHeight;
	geometry_changed |= last_header_images != g_olHeaderImages;
	geometry_changed |= last_row_icons != g_olRowIcons;
	geometry_changed |= last_version_text != g_olVersionText;
	last_body_height = geometry.body_height;
	last_header_height = g_olHeaderHeight;
	last_row_height = g_olRowHeight;
	last_header_images = g_olHeaderImages;
	last_row_icons = g_olRowIcons;
	last_version_text = g_olVersionText;
	/* The old credit and sprites stay hidden. */
	footer_anim_tick(v, movie, UI_ROOT, hud, false, geometry.footer_center_y);
	/* Live status refresh of the XML slot pages: a changed info text repaints the page. */
	static const char* xml_slot_text;
	const char* showing = 0;
	if (g_page == XML_SLOTS_GARAGE_PAGE)
		showing = xml_slots_slot_status(g_page, g_xmlGarageSlot);
	if (g_page == XML_SLOTS_OUTFIT_PAGE)
		showing = xml_slots_slot_status(g_page, g_xmlOutfitSlot);
	if (showing != xml_slot_text) {
		xml_slot_text = showing;
		if (showing) ++g_rev;
	}
	int revision = g_rev;
	static int32_t last_scrollbar = -1;
	bool scrollbar_changed = last_scrollbar != g_showScrollbar;
	last_scrollbar = g_showScrollbar;
	bool cached = !geometry_changed && !scrollbar_changed && revision == (int32_t)UI_U32(0x4fc) &&
	              (uint32_t)visible == UI_U32(0x10);
	/* The optional navigation hint and the mandatory confirmation share
	 * the reserved fields. Search accepts static pages only (debug_search_post). */
	static const char* last_hint;
	bool confirm = visible && pad_confirming_delete();
	const char* hint = confirm ? "Delete group?   X: Confirm   O: Cancel" :
	                   debug_menu_hints(visible, (uint32_t)g_page < 256 && row_count >= 2);
	if (!cached || hint != last_hint) {
		if (hint) {
			char hint_html[256];
			rect(movie, UI_FIELD(0x78), confirm ? 0x791e24 : 0x101729, 2804, geometry.footer_y, 805, 64, .98);
			html_c(hint_html, "center", g_font[2], confirm ? 37 : 30, hint);
			center_text(movie, UI_FIELD(0x5c0), hint_html, 2804, 805, geometry.footer_y, 64);
		}
		tick_set(v, movie, UI_FIELD(0x78)->value, "visible", 2, hint != 0);
		tick_set(v, movie, UI_FIELD(0x5c0)->value, "visible", 2, hint != 0);
		last_hint = hint;
	}
	if (cached) {
		if (!visible) return;
		if (g_scrollRev != (int32_t)UI_U32(0x1088)) {
			UI_U32(0x1088) = g_scrollRev;
			UI_U32(0xd54) = g_valRev;
			rows_layout(movie, 1);
			dbg_log(2, (uint16_t)g_sel | 0x100);
			return;
		}
		if (g_sel != (int32_t)UI_U32(0x4f8)) {
			int old = (int32_t)UI_U32(0x4f8) - g_first;
			UI_U32(0x4f8) = g_sel;
			tick_number(v, movie, UI_FIELD(0x4c8)->value, "y", settings_hotkeys_row_y(g_sel - g_first));
			position_text(movie, g_page, g_sel);
			pv_layout(movie, 1);
			draw_row(movie, old, 1);
			draw_row(movie, g_sel - g_first, 1);
			dbg_log(2, g_sel);
		}
		if (g_valRev != (int32_t)UI_U32(0xd54)) {
			UI_U32(0xd54) = g_valRev;
			draw_row(movie, g_sel - g_first, 1);
			icons_layout(movie, 1);
			pm_layout(movie, 1);
		}
		return;
	}
	UI_U32(0xd54) = g_valRev;
	UI_U32(0x1088) = g_scrollRev;
	rect(movie, UI_FIELD(0x48), 0x2ec4, 2804, 367, 805, (double)g_olHeaderHeight, 0);	/* header bar: not drawn any more */
	rect(movie, UI_FIELD(0x138), 0xa0a0a, 2804, settings_hotkeys_body_y(), 805, geometry.body_height, 0.95);
	const double strip = settings_hotkeys_strip_y();
	/* Distinguish the strip from a blue first-row selection. Keep the
	 * canonical page title (also used by MCP) separate from the source. */
	rect(movie, UI_FIELD(0x500), 0x102354, 2804, strip, 805, 64, 1);
	char html[512], title[OL_CAPTION_BYTES];
	html_c(html, "left", g_font[2], 35, ol_menu_context(ol_virtual_page(g_page)));
	center_text(movie, UI_FIELD(0x530), html, OL_CONTEXT_X, OL_CONTEXT_W, strip, 64);
	html_c(html, "center", g_font[2], 39, ol_caption(title, tick_title(g_page), 25));
	center_text(movie, UI_FIELD(0x560), html, OL_TITLE_X, OL_TITLE_W, strip, 64);
	/* Branding is gone: the header title, the website line and the footer credit stay hidden. */
	tick_set(v, movie, UI_FIELD(0xd8)->value, "visible", 2, 0);
	tick_set(v, movie, UI_FIELD(0x1270)->value, "visible", 2, 0);
	tick_set(v, movie, UI_FIELD(0x108)->value, "visible", 2, 0);
	const unsigned fields[] = {0x138, 0x4c8, 0x500, 0x530, 0x560, 0x590};
	for (unsigned i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i)
		tick_set(v, movie, UI_FIELD(fields[i])->value, "visible", 2,
		         visible && (fields[i] != 0x530 || g_olVersionText));
	rows_layout(movie, visible);
	UI_U32(0x10) = visible;
	UI_U32(0x4fc) = revision;
}
