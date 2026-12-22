/* An in-memory shop, not a save backend. IDs 1/2/3 are synthetic stock. */
#include "world.h"
#include <limits.h>

enum { CLOTH = 1, WEAPON, SUPPLY, MAX_ITEMS = 43, MAX_ROWS = 64 };
typedef struct {
    uint32_t key, kind, price;
    float stat[4];
    bool held[4];
} Item;
typedef struct {
    uint32_t key, item;
    bool granted;
} Award;
typedef struct {
    int counts[MAX_ITEMS];
    VhAmmo ammo[MAX_ITEMS];
    int weapons;
} Bag;
static struct {
    Item items[MAX_ITEMS];
    Bag bags[VW_POOL];
    Award awards[MAX_ITEMS];
    uint32_t shop[MAX_ROWS][2], wardrobe[MAX_ITEMS];
    int rows, clothes, swaps;
    bool added[MAX_ITEMS];
} stock;

void vw_stock_reset(void)
{
    memset(&stock, 0, sizeof stock);
    for (int i = 0; i < 3; ++i) stock.items[i] = (Item){.key = i + 1, .kind = i + 1, .price = i + 1};
    stock.awards[0] = (Award){.key = 1, .item = 1};
}

void vw_stock_retire(int kind, int slot)
{
    if (kind == VH_WORLD_PEDS) stock.bags[slot] = (Bag){0};
}

static int item(uint32_t key)
{
    if (vw_in_script() && (vw_units[0][0].id.a || vw_units[0][0].id.b))
        for (int i = 0; i < MAX_ITEMS; ++i)
            if (stock.items[i].key == key) return i;
    return -1;
}

BOOL itemInfoHas(uint32_t key)
{
    return key && item(key) >= 0;
}
BOOL itemInfoAdd(uint32_t key, uint32_t like)
{
    int i = item(0), from = item(like);
    if (!key || !like || i < 0 || from < 0 || itemInfoHas(key) || stock.swaps >= 40) return FALSE;
    ++stock.swaps;
    stock.items[i] = (Item){.key = key, .kind = stock.items[from].kind};
    return TRUE;
}

static Award *award(uint32_t key)
{
    if (vw_in_script())
        for (int i = 0; i < MAX_ITEMS; ++i)
            if (stock.awards[i].key == key) return &stock.awards[i];
    return NULL;
}

BOOL awardHas(uint32_t key)
{
    return key && award(key);
}
BOOL awardAdd(uint32_t key, uint32_t id, uint32_t like)
{
    Award *a = award(0);
    if (!a || !key || !like || awardHas(key) || !itemInfoHas(id)) return FALSE;
    for (int i = 0; i < MAX_ITEMS; ++i)
        if (stock.awards[i].item == like) {
            *a = (Award){.key = key, .item = id};
            return TRUE;
        }
    return FALSE;
}

BOOL awardRemove(uint32_t key)
{
    Award *a = award(key);
    if (!key || key == 1 || !a) return FALSE;
    *a = (Award){0};
    return TRUE;
}

BOOL itemPriceHas(uint32_t key)
{
    return itemInfoHas(key) && stock.items[item(key)].price;
}
BOOL itemPriceAdd(uint32_t key, uint32_t like)
{
    if (!itemInfoHas(key) || itemPriceHas(key) || !itemPriceHas(like) || stock.swaps >= 40) return FALSE;
    ++stock.swaps;
    stock.items[item(key)].price = stock.items[item(like)].price;
    return TRUE;
}

BOOL itemPriceRemove(uint32_t key)
{
    if (key <= 3 || !itemPriceHas(key)) return FALSE;
    stock.items[item(key)].price = 0;
    return TRUE;
}

int shopItems(uint32_t shop, uint32_t *out, int cap)
{
    if (!vw_in_script() || shop != 1) return -1;
    return vw_list(out, cap, stock.shop, stock.rows, sizeof stock.shop[0]);
}

BOOL shopItemAdd(uint32_t shop, uint32_t key, uint32_t category)
{
    if (shop != 1 || !category || !itemInfoHas(key) || stock.rows == MAX_ROWS) return FALSE;
    for (int i = 0; i < stock.rows; ++i)
        if (stock.shop[i][0] == key && stock.shop[i][1] == category) return FALSE;
    stock.shop[stock.rows][0] = key;
    stock.shop[stock.rows++][1] = category;
    return TRUE;
}

BOOL shopItemRemove(uint32_t shop, uint32_t key, uint32_t category)
{
    if (!vw_in_script() || shop != 1) return FALSE;
    int kept = 0;
    for (int i = 0; i < stock.rows; ++i) {
        if (stock.shop[i][0] == key && (!category || stock.shop[i][1] == category)) continue;
        if (i != kept) memcpy(stock.shop[kept], stock.shop[i], sizeof stock.shop[i]);
        ++kept;
    }
    bool removed = kept != stock.rows;
    stock.rows = kept;
    return removed;
}

int wardrobeItems(Ped ped, uint32_t *out, int cap)
{
    if (!vw_in_script() || vw_index(ped, 0) != 0) return -1;
    return vw_list(out, cap, stock.wardrobe, stock.clothes, sizeof *out);
}

static Bag *bag(Ped p)
{
    int i = vw_in_script() ? vw_index(p, 0) : -1;
    return i < 0 ? NULL : &stock.bags[i];
}

int itemCount(Ped p, uint32_t key)
{
    Bag *b = bag(p);
    if (!b) return -1;
    return itemInfoHas(key) ? b->counts[item(key)] : 0;
}

static bool give(Bag *b, int i, int count)
{
    Item *it = &stock.items[i];
    if (b->counts[i] > INT_MAX - count) return false;
    if (it->kind == WEAPON) {
        if (b->counts[i]) return false;
        b->ammo[b->weapons++] = (VhAmmo){it->key, 12, 12, 12};
        count = 1;
    }
    b->counts[i] += count;
    return true;
}

BOOL giveItem(Ped p, uint32_t key, int count)
{
    if (!vw_fiber() || !bag(p) || !key || key > 3 || count < 1 || count > 65535) return FALSE;
    scriptWait(0);
    Bag *b = bag(p);
    return b && give(b, item(key), count);
}

BOOL giveWeapon(Ped p, uint32_t key)
{
    return key == WEAPON && !itemCount(p, key) && giveItem(p, key, 1);
}

uint32_t itemAwardGrant(uint32_t key)
{
    Award *a = award(key);
    if (!vw_fiber() || !a || a->granted || !itemInfoHas(a->item)) return 0;
    int i = item(a->item);
    bool new_cloth = stock.items[i].kind == CLOTH;
    for (int j = 0; j < stock.clothes; ++j)
        if (stock.wardrobe[j] == a->item) new_cloth = false;
    if (new_cloth && stock.clothes == MAX_ITEMS) return 0;
    int tx = vw_next_id();
    if (!tx || !give(&stock.bags[0], i, 1)) return 0;
    if (new_cloth) stock.wardrobe[stock.clothes++] = a->item;
    a->granted = true;
    return (uint32_t)tx;
}

int pedAmmo(Ped p, VhAmmo *out, int cap)
{
    Bag *b = bag(p);
    return b ? vw_list(out, cap, b->ammo, b->weapons, sizeof *out) : -1;
}

BOOL pedAmmoSet(Ped p, uint32_t key, int rounds, int total)
{
    Bag *b = bag(p);
    if (!b || rounds < 0 || rounds > total || total > 100000) return FALSE;
    for (int i = 0; i < b->weapons; ++i) {
        VhAmmo *a = &b->ammo[i];
        if (a->weapon != key || rounds > a->magazineSize) continue;
        a->rounds = rounds;
        a->total = total;
        return TRUE;
    }
    return FALSE;
}

BOOL wheelItemHas(uint32_t key)
{
    int i = item(key);
    return key && i >= 0 && stock.items[i].kind == WEAPON && stock.bags[0].counts[i];
}

BOOL wheelItemAdd(uint32_t key)
{
    int i = item(key);
    if (!vw_fiber() || i < 0 || stock.items[i].kind != WEAPON) return FALSE;
    if (wheelItemHas(key)) return TRUE;
    stock.added[i] = give(&stock.bags[0], i, 1);
    return stock.added[i];
}

BOOL wheelItemRemove(uint32_t key)
{
    if (!vw_fiber() || !wheelItemHas(key)) return FALSE;
    int i = item(key);
    if (!stock.added[i]) return TRUE;
    Bag *b = &stock.bags[0];
    for (int j = 0; j < b->weapons; ++j)
        if (b->ammo[j].weapon == key) {
            b->ammo[j] = b->ammo[--b->weapons];
            b->counts[i] = 0;
            stock.added[i] = false;
            return TRUE;
        }
    return FALSE;
}

BOOL itemInfoRemove(uint32_t key)
{
    int i = item(key);
    if (!key || i < 3 || wheelItemHas(key)) return FALSE;
    for (int j = 0; j < MAX_ITEMS; ++j)
        if (stock.awards[j].item == key) return FALSE;
    shopItemRemove(1, key, 0);
    stock.items[i] = (Item){0};
    for (int j = 0; j < VW_POOL; ++j) stock.bags[j].counts[i] = 0;
    return TRUE;
}

static int stat_index(const char *name)
{
    static const char *const fields[] = {"accuracy_spread", "recoil_accuracy_max", "recoil_error_time",
                                         "recoil_recovery_rate"};
    if (name)
        for (int i = 0; i < 4; ++i)
            if (!strcmp(name, fields[i])) return i;
    return -1;
}

BOOL weaponStatGet(uint32_t key, const char *name, float *out)
{
    int i = item(key), j = stat_index(name);
    if (i < 0 || j < 0 || !out || stock.items[i].kind != WEAPON) return FALSE;
    *out = stock.items[i].held[j] ? stock.items[i].stat[j] : 1;
    return TRUE;
}

BOOL weaponStatSet(uint32_t key, const char *name, float value)
{
    float prev;
    if (!(value >= 0 && value <= 100) || !weaponStatGet(key, name, &prev)) return FALSE;
    Item *it = &stock.items[item(key)];
    int j = stat_index(name);
    it->stat[j] = value;
    it->held[j] = true;
    return TRUE;
}

BOOL weaponStatClear(uint32_t key, const char *name)
{
    if (!vw_in_script()) return FALSE;
    bool changed = false;
    for (int i = 0; i < MAX_ITEMS; ++i) {
        Item *it = &stock.items[i];
        if (key && key != it->key) continue;
        for (int j = 0; j < 4; ++j)
            if ((!name || j == stat_index(name)) && it->held[j]) {
                it->held[j] = false;
                changed = true;
            }
    }
    return changed;
}
