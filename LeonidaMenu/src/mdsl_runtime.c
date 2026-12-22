/* Single startup read: no heap, no file-sized stack object and no replacement of
 * a view while a pad, draw or MCP reader might still have borrowed its strings. */
#include "mdsl_runtime.h"
#ifdef OL_MDSL
#include "fs_client.h"
#include "items.h"
#include "globals.h"
#include "community_presets_menu.h"
#include "community_favorites_menu.h"
#include "bodyguard_menu.h"
#include "bodyguard_model_picker.h"
#include "spooner_browser.h"
#include "spooner_menu.h"
#include "vehx_menu.h"

static const uint8_t builtin[] = {
#include "mdsl_embedded.h"
};
_Static_assert(sizeof builtin <= MD_MAX_BYTES, "embedded menu too large");
static uint8_t staging[MD_MAX_BYTES];
static md_menu active;
static unsigned ready;
static enum { IDLE, WAITING, FINISHED } phase;
static uint32_t status[3]; /* load code, active row count, source */
static unsigned used, total, ticks;
enum { CHUNK = 8192, DEADLINE = 600 };

const md_menu *mdsl_view(void)
{
    return __atomic_load_n(&ready, __ATOMIC_ACQUIRE) ? &active : NULL;
}

static int same(const char *a, const char *b)
{
    if (!a || !b) return a == b;
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

/* Live source pages may be reordered or change shape. Bind only a unique
 * exact row. Never retain get_item's temporary strings or dispatch by label
 * alone. The extra lookup on activation is intentional (also for MCP). */
const mdsl_binding *mdsl_resolve(const md_row *row, MenuItem *bound)
{
    static const mdsl_binding bindings[] = {
#define MD_ACTION(table, page, key, src, code, arg, adapter) {page, key, src, code, 0, MD_BIND_##adapter, arg, key},
#define MD_LINK(table, page, key, src, target, arg) {page, key, src, 0, target, MD_BIND_LINK, arg, key},
#define MD_ANCHOR(table, page, key, src, code, arg, adapter, label) {page, key, src, code, 0, MD_BIND_##adapter, arg, label},
#include "mdsl_routes.inc"
#undef MD_ACTION
#undef MD_LINK
#undef MD_ANCHOR
    };
    if (!row) return NULL;
    for (unsigned i = 0; i < sizeof bindings / sizeof *bindings; ++i) {
        const mdsl_binding *b = &bindings[i];
        if (!same(b->page, row->page) || !same(b->key, row->key)) continue;
#ifdef OL_NO_NEW_TICKS
        if (b->adapter == MD_BIND_MORE || b->adapter == MD_BIND_CHAOS) return NULL;
#endif
        int link = b->adapter == MD_BIND_LINK;
        int notice = b->adapter == MD_BIND_NOTICE;
        int status = notice || b->adapter == MD_BIND_STATUS;
        int toggle = b->adapter == MD_BIND_TOGGLE;
        unsigned type = toggle ? 2 : status ? 5 : link;
        unsigned op = toggle ? MD_TOGGLE : link ? MD_OWNER_LINK : status ? MD_OWNER_STATUS :
                      b->adapter == MD_BIND_BROWSER ? MD_OWNER_BROWSER : MD_OWNER_ACTION;
        if (row->op != op || (link ? !b->target : type ? b->action != 0 : !b->action)) return NULL;
        int32_t *value = NULL;
        int count = page_items(b->owner), found = 0;
        if (count < 1 || count > 256) return NULL;
        for (int j = 0; j < count; ++j) {
            MenuItem item;
            char label[256];
            if (!get_item(b->owner, j, &item, label)) return NULL;
            if (!same(item.label, notice ? b->key : b->anchor)) continue;
            if (found || item.type != type || item.page != b->target ||
                item.action != b->action || item.arg != b->arg) return NULL;
            if (status && (notice ? !same(item.text, b->anchor) : item.text != g_settings_status)) return NULL;
            if (toggle && (!item.value || (unsigned)*item.value > 1)) return NULL;
            value = item.value;
            found = 1;
        }
        if (!found) return NULL;
        if (bound && toggle) *bound = (MenuItem){.type = 2, .label = row->key, .value = value};
        if (bound && status) *bound = (MenuItem){.type = 5, .label = row->key,
                                                .text = notice ? b->anchor : g_settings_status};
        return b;
    }
    return NULL;
}

/* The decoder proves structure, not authority. The installed release is the
 * allowlist. Accept subsets and reordering; compare links by destination name,
 * never by an untrusted ordinal. No file-supplied state or handler addresses. */
static int approved_row(const md_menu *ref, const md_row *a, const md_menu *file, const md_row *b)
{
    if (a->op != b->op || a->when != b->when || a->hash != b->hash || a->argc != b->argc ||
        !same(a->config, b->config)) return 0;
    if (a->op == MD_SUBMENU) {
        md_page p, q;
        return md_page_at(ref, a->args[0], &p) && md_page_at(file, b->args[0], &q) && same(p.name, q.name);
    }
    for (unsigned i = 0; i < a->argc; ++i) if (a->args[i] != b->args[i]) return 0;
    return 1;
}

static int approved_page(const md_menu *ref, unsigned p, const md_menu *file, unsigned q)
{
    md_page a, b;
    if (!md_page_at(ref, p, &a) || !md_page_at(file, q, &b) || b.count > a.count) return 0;
    /* At most 2048 row indices. Keep duplicate detection off the tick stack. */
    static uint8_t seen[2048 / 8];
    for (unsigned i = 0; i < (a.count + 7u) / 8; ++i) seen[i] = 0;
    for (unsigned i = 0; i < b.count; ++i) {
        md_row x, y;
        if (!md_row_at(file, q, i, &y)) return 0;
        unsigned j;
        for (j = 0; j < a.count; ++j) {
            if (!md_row_at(ref, p, j, &x)) return 0;
            if (same(x.key, y.key)) break;
        }
        if (j == a.count || !approved_row(ref, &x, file, &y)) return 0;
        unsigned bit = 1u << (j & 7);
        if (seen[j / 8] & bit) return 0;
        seen[j / 8] |= bit;
    }
    return 1;
}

static int approved(const md_menu *ref, const md_menu *file)
{
    uint8_t seen[256 / 8] = {0};
    if (file->page_count > ref->page_count || file->row_count > ref->row_count) return 0;
    for (unsigned q = 0; q < file->page_count; ++q) {
        md_page a, b;
        if (!md_page_at(file, q, &b)) return 0;
        unsigned p;
        for (p = 0; p < ref->page_count; ++p) {
            if (!md_page_at(ref, p, &a)) return 0;
            if (same(a.name, b.name)) break;
        }
        if (p == ref->page_count || (!q && p)) return 0;
        unsigned bit = 1u << (p & 7);
        if (seen[p / 8] & bit || !approved_page(ref, p, file, q)) return 0;
        seen[p / 8] |= bit;
    }
    return 1;
}

/* Navigation present in the source UI but absent from the imported pair set.
 * Resolve once, after authorization and before publication. This does not add
 * records to the wire image, renumber rows or restore omitted file pages. */
static const struct { const char *from, *to; } navigation[] = {
#define MD_NAV(from, to) {from, to},
#include "mdsl_navigation.inc"
#undef MD_NAV
};
static struct { uint16_t parent, row, target; } shortcuts[sizeof navigation / sizeof *navigation];
static unsigned shortcut_count;

static int find_page(const char *name)
{
    md_page p;
    for (unsigned i = 0; i < active.page_count; ++i)
        if (md_page_at(&active, i, &p) && same(p.name, name)) return (int)i;
    return -1;
}

static void bind_navigation(void)
{
    for (unsigned i = 0; i < sizeof navigation / sizeof *navigation; ++i) {
        int parent = find_page(navigation[i].from), target = find_page(navigation[i].to);
        md_page p;
        if (parent < 0 || target < 0 || !md_page_at(&active, parent, &p)) continue;
        md_row r;
        unsigned row = 0;
        while (row < p.count && md_row_at(&active, parent, row, &r) && !same(r.key, navigation[i].to)) ++row;
        if (row != p.count) continue; /* never shadow a real row */
        for (unsigned j = 0; j < shortcut_count; ++j)
            if (shortcuts[j].parent == parent) ++row;
        shortcuts[shortcut_count].parent = (uint16_t)parent;
        shortcuts[shortcut_count].row = (uint16_t)row;
        shortcuts[shortcut_count++].target = (uint16_t)target;
    }
}

int mdsl_count(int page)
{
    unsigned index = (unsigned)page - MDSL_BASE;
    md_page p;
    if (!md_page_at(mdsl_view(), index, &p)) return 0;
    int count = p.count;
    for (unsigned i = 0; i < shortcut_count; ++i)
        if (shortcuts[i].parent == index) ++count;
    return count;
}

int mdsl_shortcut(unsigned page, unsigned row, md_row *out)
{
    const md_menu *view = mdsl_view();
    if (!view || !out) return 0;
    for (unsigned i = 0; i < shortcut_count; ++i) {
        if (shortcuts[i].parent != page || shortcuts[i].row != row) continue;
        md_page parent, target;
        if (!md_page_at(view, page, &parent) || !md_page_at(view, shortcuts[i].target, &target)) return 0;
        *out = (md_row){.page = parent.name, .key = target.name, .op = MD_SUBMENU,
                        .when = MD_ALWAYS, .argc = 1, .args = {shortcuts[i].target}};
        return 1;
    }
    return 0;
}

static void finish(unsigned code, unsigned source)
{
    if (source) bind_navigation();
    phase = FINISHED;
    status[0] = code;
    status[1] = active.row_count;
    status[2] = source;
    __atomic_store_n(&ready, source != 0, __ATOMIC_RELEASE);
    if (!g_page) ++g_rev; /* replace the root entry's Not ready text */
}

static void read_done(const OlFsResult *r, void *user)
{
    (void)user;
    if (phase != WAITING) return; /* late response after deadline */
    if (!r || !r->ok) {
        finish(!used && r && same(r->error, "open") ? 0x60 : 0x61, 1);
        return;
    }
    if (!used) total = r->total;
    if (total > sizeof staging || total != r->total || !r->data || !r->len ||
        r->len > CHUNK || r->len > total - used) {
        finish(0x61, 1);
        return;
    }
    for (unsigned i = 0; i < r->len; ++i) staging[used + i] = r->data[i];
    used += r->len;
    if (used < total) { phase = IDLE; return; }
    md_menu candidate;
    if (!md_open(&candidate, staging, used) || !approved(&active, &candidate)) {
        finish(0x61, 1);
        return;
    }
    active = candidate;
    finish(0x60, 2);
}

bool mdsl_tick(void *ctrl, bool scripts_ready)
{
    bool refresh;
    uint32_t action = mdsl_action_tick(scripts_ready, &refresh);
    if (phase != FINISHED) {
        if (!ticks && !md_open(&active, builtin, sizeof builtin)) finish(0x61, 0);
        else if (++ticks > DEADLINE) finish(0x61, 1);
        else if (phase == IDLE && !ol_fs_busy() &&
                 ol_fs_read("/data/leonida/menu/menu.bin", used, CHUNK, read_done, NULL)) phase = WAITING;
    }
    if (ctrl && phase == FINISHED) {
        __builtin_memcpy((uint8_t *)ctrl + 0x1b4, status, sizeof status);
        __builtin_memcpy((uint8_t *)ctrl + 0x1c0, &action, sizeof action);
    }
    return refresh;
}
#endif
