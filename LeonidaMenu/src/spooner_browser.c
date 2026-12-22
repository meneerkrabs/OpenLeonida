#include "spooner_browser.h"
#include "objectbrowser.h"
#include "tables.h"
#include "spooner_effects.h"
#include "spooner_menu.h"
#include "spooner_spawn.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
typedef struct { uint64_t model; const char* label; } CatalogObject;
/* v0.6 .rodata VMA 0xfb260 (Q + u16 name offset, stride 16), names at 0xfafe0.
 * Action 54 supplies index+1; the per-frame reader .text 0x7f09..0x7f45 queues the exact 64-bit model. */
static const CatalogObject kFavourites[] = {
    {0x54fb846b4b7d7821ULL, "Bike ramp"}, {0x5bf44c7b7cc9fe4fULL, "Bowling ramp"},
    {0xfb6b3117c230e686ULL, "Explosive barrel"}, {0x5d78aec35ae39b98ULL, "Explosive jerry can"},
    {0xe76284a5dea5c857ULL, "Explosive pumpkin"}, {0x87b6f2ea54816d80ULL, "Exploding watermelon"},
    {0xa547d832edf2e103ULL, "Biohazard barrel"}, {0x0e1145537e1fb77cULL, "Lawn flamingo"},
    {0x992c7f4de2e27e16ULL, "Inflatable flamingo"}, {0x068c16b76d9bed91ULL, "Inflatable alligator"},
    {0xa771f05517cd6fe8ULL, "Stuffed alligator"}, {0x3cd0fb9012983d63ULL, "Inflatable ice cube"},
    {0xb76fdf33b290c7eaULL, "Dinghy"}, {0xe5f2391d468c4722ULL, "Beach ball"},
    {0x2a416caecdfe9ac9ULL, "Bowling ball"}, {0xa7106ed7d653ac1eULL, "Cannon ball"},
    {0x3505fbfe0f42198fULL, "Traffic cone"}, {0xf58da3b9f8cc282eULL, "Portable toilet"},
    {0x32486c93e6f55d94ULL, "Toilet"}, {0x562d22a2b2a59d6aULL, "Dumpster"},
    {0xcf1460d522d05a67ULL, "Shopping cart"}, {0x94a3f84147ae8483ULL, "Hay bale"},
    {0xa60020e0c5a8d3b3ULL, "Garden gnome"}, {0x290e06789ac035a1ULL, "Tiki statue"},
    {0xc6bd7f71eabb3f0aULL, "Jukebox"}, {0xe59f5e488a5ed79fULL, "Piano"},
    {0x8fe45c3c4de4d871ULL, "Soda machine"}, {0x8f05406f0830a899ULL, "ATM"},
    {0x8a71eb2c1c204212ULL, "Fire hydrant"}, {0x339846d537db3765ULL, "Mailbox"},
    {0x4492d5e6432e8193ULL, "Bench"}, {0x2c89e0d0dc2be180ULL, "Sofa"},
    {0x7b6178e02aee5083ULL, "TV"}, {0xc1114394a87fb245ULL, "Surfboard"},
    {0x58fd5140111d2e7cULL, "BBQ grill"}, {0xbfbe1f3f93a833ceULL, "Coffin"},
    {0x8015f102ccd47040ULL, "Wheelchair"}, {0xcc9bee44b7cb88a4ULL, "Skull"},
    {0xced5a017fa6a2c9fULL, "Giant skull"}, {0xeb20ccf9e20a45e8ULL, "Giant tyre"},
    {0x725c3915dd86a26cULL, "Donut"}, {0xac1e7338ab198c8eULL, "Gold bar"},
    {0x43ad0f7814c886a6ULL, "Cash trolley"}, {0xd0eb066852f87a30ULL, "Cash bin bag"},
    {0xcc8b2ec5037e818dULL, "Duffel bag"}, {0x37dc370ee2ede8fcULL, "Shipping container"},
    {0x6ef495cae5017fd8ULL, "Street light"}, {0x066f8cac5c977f896ULL, "Shark jaw"},
    {0x21d04418acc5300dULL, "Drum kit"},
};

/* v0.6 p72/p73: external LSP1 catalog. The optional include is produced by
 * tools/import_spooner_catalog.py. The fallback is a status row, not a fake object list. */
typedef struct { const char* label; int first, count; } CatalogCategory;
#if defined(SPOONER_CATALOG_INCLUDE)
#include SPOONER_CATALOG_INCLUDE
#elif __has_include("spooner_catalog.inc")
#include "spooner_catalog.inc"
#else
static const CatalogCategory kCategories[0];
static const CatalogObject kObjects[0];
#endif

static int s_group = -1;
/* Separate from Model Changer selection. The generated ModelRow and CategoryRow
 * tables cover the same 17 contiguous groups as v0.6 p74/p75. No ped creation. */
static int s_ped_group;
static const CategoryRow* ped_group(void)
{
    return &kModelCats[__atomic_load_n(&s_ped_group, __ATOMIC_ACQUIRE)];
}
static int32_t s_ids[SPOONER_ROSTER_MAX];
static int s_db_count;
static uint64_t s_model;
static int s_keyboard; /* 0 idle, 1 queued, 2 owned by the script thread */

int spooner_browser_keyboard_busy(void) { return __atomic_load_n(&s_keyboard, __ATOMIC_ACQUIRE) == 2; }

/* v0.6 0x1667a6.c / 0x1669e9.c: Murmur3 x64_128 low word, seed zero.
 * Lowercase ASCII, normalize path separators, limit the prefixed key to 95 bytes. */
static uint64_t rot(uint64_t a, unsigned n) { return (a << n) | (a >> (64 - n)); }
static uint64_t finish(uint64_t h)
{
    h = (h ^ (h >> 33)) * UINT64_C(0xff51afd7ed558ccd);
    h = (h ^ (h >> 33)) * UINT64_C(0xc4ceb9fe1a85ec53);
    return h ^ (h >> 33);
}

static uint64_t name_key(const char* prefix, const char* name)
{
    const uint64_t c1 = UINT64_C(0x87c37b91114253d5), c2 = UINT64_C(0x4cf5ad432745937f);
    uint8_t bytes[95];
    unsigned n = 0;
    while (*prefix && n < sizeof bytes) bytes[n++] = (uint8_t)*prefix++;
    while (*name && n < sizeof bytes) {
        uint8_t c = (uint8_t)*name++;
        bytes[n++] = c >= 'A' && c <= 'Z' ? (uint8_t)(c + 'a' - 'A') : c == '\\' ? '/' : c;
    }
    uint64_t h1 = 0, h2 = 0;
    for (unsigned i = 0; i < n; i += 16) {
        uint64_t a = 0, b = 0;
        for (unsigned j = 0; j < 8 && i + j < n; ++j) a |= (uint64_t)bytes[i + j] << (8 * j);
        for (unsigned j = 0; j < 8 && i + 8 + j < n; ++j) b |= (uint64_t)bytes[i + 8 + j] << (8 * j);
        h1 ^= rot(a * c1, 31) * c2;
        if (n - i >= 16) h1 = (rot(h1, 27) + h2) * 5 + 0x52dce729u;
        h2 ^= rot(b * c2, 33) * c1;
        if (n - i >= 16) h2 = (rot(h2, 31) + h1) * 5 + 0x38495ab5u;
    }
    h1 = (h1 ^ n) + (h2 ^ n);
    return finish(h1) + finish((h2 ^ n) + h1);
}

static uint64_t typed_model(char* text)
{
    while (*text == ' ') ++text;
    unsigned n = 0;
    while (text[n]) ++n;
    while (n && text[n - 1] == ' ') --n;
    text[n] = 0;
    if (!n) return 0;
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        if (n < 3 || n > 18) return 0;
        uint64_t model = 0;
        for (unsigned i = 2; i < n; ++i) {
            unsigned c = (uint8_t)text[i], lower = c | 0x20;
            if (c >= '0' && c <= '9') model = (model << 4) | (c - '0');
            else if (lower >= 'a' && lower <= 'f') model = (model << 4) | (lower - 'a' + 10);
            else return 0;
        }
        return model;
    }
    /* ELF table 0xbd0e0: exact name, prop_am_, then prop_. The open creator's
     * verified native is used in place of v0.6's private registry walk. */
    static const char* const prefixes[] = {"", "prop_am_", "prop_"};
    for (unsigned i = 0; i < COUNT(prefixes); ++i) {
        uint64_t key = name_key(prefixes[i], text), out[4] = {0};
        fx_native(SPOONER_SPAWN_NAT_MODEL_VALID, &key, 1, out);
        if (out[0] & 1u) return key;
    }
    return 0;
}

void spooner_browser_keyboard_tick(int available, int (*open)(const char*, const char*), int (*poll)(char*, unsigned))
{
    if (spooner_browser_keyboard_busy()) {
        char text[160] = {0};
        int result = poll(text, sizeof text);
        if (!result) return;
        __atomic_store_n(&s_keyboard, 0, __ATOMIC_RELEASE);
        if (result != 1) return;
        text[sizeof text - 1] = 0;
        uint64_t model = typed_model(text);
        if (!model || spooner_effects_count(SPOONER_KIND_ANY) >= SPOONER_ROSTER_MAX || !spooner_spawn_request(model))
            fx_sound_fail();
    } else {
        int queued = 1;
        if (__atomic_compare_exchange_n(&s_keyboard, &queued, 2, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) &&
            (!available || !open || !poll || !open("Object model name", 0))) {
            __atomic_store_n(&s_keyboard, 0, __ATOMIC_RELEASE);
            fx_sound_fail();
        }
    }
}

int spooner_browser_page(int page)
{
    return (page >= OL_SPOONER_CATEGORIES && page <= OL_SPOONER_DATABASE) ||
           page == OL_SPOONER_PED_GROUPS || page == OL_SPOONER_PED_LIST;
}

const char* spooner_browser_title(int page)
{
    switch (page) {
    case OL_SPOONER_PED_GROUPS: return "Peds & animals";
    case OL_SPOONER_PED_LIST: return kModelText + ped_group()->text_offset;
    case OL_SPOONER_CATEGORIES: return "All objects";
    case OL_SPOONER_CATALOG: {
        int group = __atomic_load_n(&s_group, __ATOMIC_ACQUIRE);
        return group >= 0 && group < COUNT(kCategories) ? kCategories[group].label : "Objects";
    }
    case OL_SPOONER_FAVOURITES: return "Favourite objects";
    case OL_SPOONER_DATABASE: return "Manage Entity Database";
    default: return 0;
    }
}

void spooner_browser_route(int parent, MenuItem* item)
{
    if (parent == SPOONER_MENU_PAGE_SPAWN && item->type == 1 &&
        item->page == OL_SPOONER_CATEGORIES && !COUNT(kCategories))
        item->page = OBJECTBROWSER_CATEGORIES;
}

int spooner_browser_enter(int page, int arg)
{
    if (page == OL_SPOONER_PED_LIST) {
        if (arg < 0 || arg >= COUNT(kModelCats)) return 0;
        __atomic_store_n(&s_ped_group, arg, __ATOMIC_RELEASE);
    } else if (page == OL_SPOONER_CATALOG) {
        if (arg < 0 || arg >= COUNT(kCategories)) return 0;
        __atomic_store_n(&s_group, arg, __ATOMIC_RELEASE);
    } else if (page == OL_SPOONER_DATABASE) {
        int32_t ids[SPOONER_ROSTER_MAX];
        int n = spooner_effects_snapshot(ids);
        if (n < 0) return 0;
        for (int i = 0; i < n; ++i) __atomic_store_n(&s_ids[i], ids[i], __ATOMIC_RELAXED);
        __atomic_store_n(&s_db_count, n, __ATOMIC_RELEASE);
    }
    return spooner_browser_page(page);
}

int spooner_browser_count(int page)
{
    switch (page) {
    case OL_SPOONER_PED_GROUPS: return COUNT(kModelCats);
    case OL_SPOONER_PED_LIST: return ped_group()->count;
    case OL_SPOONER_CATEGORIES: return COUNT(kCategories) ? COUNT(kCategories) : 1;
    case OL_SPOONER_CATALOG: {
        int group = __atomic_load_n(&s_group, __ATOMIC_ACQUIRE);
        return group >= 0 && group < COUNT(kCategories) && kCategories[group].count ? kCategories[group].count : 1;
    }
    case OL_SPOONER_FAVOURITES: return COUNT(kFavourites);
    case OL_SPOONER_DATABASE: {
        int n = __atomic_load_n(&s_db_count, __ATOMIC_ACQUIRE);
        return n ? n : 1;
    }
    default: return 0;
    }
}

static const CatalogObject* pick(int page, int row)
{
    if (page == OL_SPOONER_FAVOURITES && row >= 0 && row < COUNT(kFavourites)) return &kFavourites[row];
    int group = __atomic_load_n(&s_group, __ATOMIC_ACQUIRE);
    if (page == OL_SPOONER_CATALOG && group >= 0 && group < COUNT(kCategories)) {
        const CatalogCategory* cat = &kCategories[group];
        if (row >= 0 && row < cat->count && row < COUNT(kObjects) - cat->first)
            return &kObjects[cat->first + row];
    }
    return 0;
}

static void delete_label(char* out, int32_t id)
{
    const char* prefix = "Delete object #";
    while (*prefix) *out++ = *prefix++;
    char digits[10];
    int n = 0;
    do { digits[n++] = (char)('0' + id % 10); id /= 10; } while (id);
    while (n) *out++ = digits[--n];
    *out = 0;
}

int spooner_browser_item(int page, int row, MenuItem* item, char* label)
{
    if (row < 0 || row >= spooner_browser_count(page)) return 0;
    if (page == OL_SPOONER_PED_GROUPS) {
        *item = (MenuItem){.type = 1, .page = OL_SPOONER_PED_LIST, .arg = row,
                           .label = kModelText + kModelCats[row].text_offset};
        return 1;
    }
    if (page == OL_SPOONER_PED_LIST) {
        const CategoryRow* group = ped_group();
        if (row >= group->count || group->first + row >= COUNT(kModels)) return 0;
        *item = (MenuItem){.type = MENU_ITEM_BROWSE, .label = kModelText + kModels[group->first + row].text_offset};
        return 1;
    }
    const CatalogObject* object = pick(page, row);
    if (object) {
        *item = (MenuItem){.type = 0, .action = SPOONER_MENU_ACTION_TYPE_NAME, .arg = row, .label = object->label};
    } else if (page == OL_SPOONER_CATEGORIES && row < COUNT(kCategories)) {
        *item = (MenuItem){.type = 1, .page = OL_SPOONER_CATALOG, .arg = row, .label = kCategories[row].label};
    } else if (page == OL_SPOONER_DATABASE && row < __atomic_load_n(&s_db_count, __ATOMIC_ACQUIRE)) {
        int32_t id = __atomic_load_n(&s_ids[row], __ATOMIC_RELAXED);
        delete_label(label, id);
        *item = (MenuItem){.type = 0, .action = SPOONER_MENU_ACTION_DELETE, .arg = id, .label = label};
    } else {
        const char* text = page == OL_SPOONER_CATEGORIES ? "spawn.bin not installed" :
                           page == OL_SPOONER_DATABASE ? "No spawned objects" : "No objects in category";
        *item = (MenuItem){.type = MENU_ITEM_BROWSE, .label = text};
    }
    return 1;
}

int spooner_browser_action(int page, uint8_t action, int arg)
{
    if (page == SPOONER_MENU_PAGE_SPAWN && action == SPOONER_MENU_ACTION_TYPE_NAME && arg == 32) {
        int idle = 0;
        return __atomic_compare_exchange_n(&s_keyboard, &idle, 1, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
    }
    if (page == OL_SPOONER_DATABASE && action == SPOONER_MENU_ACTION_DELETE) {
        int n = __atomic_load_n(&s_db_count, __ATOMIC_ACQUIRE);
        for (int i = 0; i < n; ++i)
            if (__atomic_load_n(&s_ids[i], __ATOMIC_RELAXED) == arg) return spooner_effects_remove_id(arg);
        return 0;
    }
    const CatalogObject* object = pick(page, arg);
    if (action != SPOONER_MENU_ACTION_TYPE_NAME || !object) return 0;
    uint64_t empty = 0;
    return __atomic_compare_exchange_n(&s_model, &empty, object->model, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

void spooner_browser_tick(void)
{
    uint64_t model = __atomic_exchange_n(&s_model, 0, __ATOMIC_SEQ_CST);
    /* v0.6 .text 0x7f45 (favourites), 0x90bd (All objects): enqueue, not synchronous creation. */
    if (model && (spooner_effects_count(SPOONER_KIND_ANY) >= SPOONER_ROSTER_MAX || !spooner_spawn_request(model)))
        fx_sound_fail();
}
