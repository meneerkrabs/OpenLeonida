/* Stock home history and a private read-only snapshot, never a save file. */
#include "host.h"
#include "internal.h"
#include <limits.h>
#include <string.h>

typedef struct { VwStockTile tiles[10]; int count; } Grid;
static struct {
    Grid next, seen;
    int generation;
    bool open, watching, rendered, loaded;
    VwPhoneBook book;
    VhPhoneThread threads[64];
} phone;

void vw_phone_reset(void)
{
    memset(&phone, 0, sizeof phone);
}

static void publish(void)
{
    phone.seen = phone.next;
    phone.generation = phone.generation == INT_MAX ? 1 : phone.generation + 1;
}

void vw_phone_open(bool open)
{
    if (open && !phone.open) publish();
    phone.open = open;
    phone.rendered = open && phone.watching;
}

BOOL phoneScreenOpen(void)
{
    if (!vw_participant()) return FALSE;
    phone.watching = true;
    return phone.rendered;
}

int vw_stock_slot(uint32_t id)
{
    for (int i = 0; i < phone.next.count; ++i)
        if (phone.next.tiles[i].id == id) return i;
    return -1;
}

bool vw_stock_home(const VwStockTile *tiles, unsigned count)
{
    if (!vw_idle_driver() || count > 10 || (count && !tiles)) return false;
    Grid next = {.count = (int)count};
    for (unsigned i = 0; i < count; ++i) {
        uint32_t id = tiles[i].id;
        if (!id || phoneAppShown(id) >= 0 || vw_gameui_app(id)) return false;
        for (unsigned j = 0; j < i; ++j) if (tiles[j].id == id) return false;
        next.tiles[i] = tiles[i];
    }
    if (memcmp(&next, &phone.next, sizeof next)) {
        uint32_t focus = vw_gameui_focus();
        bool stock = vw_stock_slot(focus) >= 0;
        phone.next = next;
        if (phone.open) {
            publish();
            if (stock) vw_gameui_home(true, focus, vw_stock_slot(focus));
        }
    }
    return true;
}

int phoneHomeGeneration(void)
{
    return vw_in_script() ? phone.generation : -1;
}

static int home_tiles(uint32_t *ids, uint32_t *flags, int cap)
{
    if (!vw_in_script() || cap < 0 || (cap && !ids)) return -1;
    for (int i = 0; i < cap && i < phone.seen.count; ++i) {
        ids[i] = phone.seen.tiles[i].id;
        if (flags) flags[i] = phone.seen.tiles[i].flags;
    }
    return phone.seen.count;
}

int phoneHomeStatus(uint32_t *ids, uint32_t *flags, int cap)
{
    if (cap && !flags) return -1;
    return home_tiles(ids, flags, cap);
}

int phoneHomeApps(uint32_t *out, int cap)
{
    return home_tiles(out, NULL, cap);
}

static int sim_index(const VwPhoneBook *b, uint32_t sim)
{
    for (unsigned i = 0; i < b->sim_count; ++i)
        if (b->sims[i].sim == sim) return (int)i;
    return -1;
}

static int thread_index(const VwPhoneBook *b, uint32_t thread)
{
    for (unsigned i = 0; i < b->thread_count; ++i)
        if (b->threads[i].id == thread) return (int)i;
    return -1;
}

bool vw_phone_book(const VwPhoneBook *b)
{
    if (!vw_idle_driver() || !b || b->sim_count > 8 || b->contact_count > 64 ||
        b->thread_count > 64 || b->message_count > 256) return false;
    VhPhoneThread threads[64] = {0};
    for (unsigned i = 0; i < b->sim_count; ++i)
        if (!b->sims[i].sim || sim_index(b, b->sims[i].sim) != (int)i) return false;
    for (unsigned i = 0; i < b->contact_count; ++i) {
        const VhPhoneContact *c = &b->contacts[i];
        if (!c->contact || c->simCount < 0 || c->simCount > (int)b->sim_count) return false;
        for (unsigned j = 0; j < i; ++j) if (b->contacts[j].contact == c->contact) return false;
        for (int j = 0; j < 4; ++j) {
            if (j >= c->simCount) { if (c->sims[j]) return false; continue; }
            if (sim_index(b, c->sims[j]) < 0) return false;
            for (int k = 0; k < j; ++k) if (c->sims[k] == c->sims[j]) return false;
        }
    }
    for (unsigned i = 0; i < b->thread_count; ++i) {
        uint32_t id = b->threads[i].id;
        if (!id || thread_index(b, id) != (int)i || !b->threads[i].sim_mask ||
            b->threads[i].sim_mask >> b->sim_count) return false;
        threads[i].thread = id;
    }
    for (unsigned i = 0; i < b->message_count; ++i) {
        int index = thread_index(b, b->messages[i].thread);
        uint32_t key = b->messages[i].key;
        int flags = b->messages[i].flags;
        if (index < 0 || !key || flags < -1) return false;
        for (unsigned j = 0; j < i; ++j) if (b->messages[j].key == key) return false;
        VhPhoneThread *t = &threads[index];
        ++t->messages;
        t->newest = key;
        if (flags == -1) t->unread = -1;
        else if (t->unread >= 0 && (flags & 0xff000) == 0x1000) ++t->unread;
    }
    phone.book = *b;
    memcpy(phone.threads, threads, sizeof threads);
    for (unsigned i = 0; i < b->sim_count; ++i) {
        phone.book.sims[i].newest = 0;
        for (unsigned j = 0; j < b->thread_count; ++j) {
            if (!(b->threads[j].sim_mask & (1u << i))) continue;
            phone.book.sims[i].newest = b->threads[j].id;
            break;
        }
    }
    phone.loaded = true;
    return true;
}

static bool readable(void *out, int cap)
{
    return vw_in_script() && phone.loaded && cap >= 0 && (!cap || out);
}

int phoneThreads(VhPhoneThread *out, int cap)
{
    if (!readable(out, cap)) return -1;
    int n = (int)phone.book.thread_count;
    for (int i = 0; i < cap && i < n; ++i) out[i] = phone.threads[i];
    return n;
}

int phoneContacts(VhPhoneContact *out, int cap)
{
    if (!readable(out, cap)) return -1;
    int n = (int)phone.book.contact_count;
    for (int i = 0; i < cap && i < n; ++i) out[i] = phone.book.contacts[i];
    return n;
}

int phoneSims(VhPhoneSim *out, int cap)
{
    if (!readable(out, cap)) return -1;
    int n = (int)phone.book.sim_count;
    for (int i = 0; i < cap && i < n; ++i) out[i] = phone.book.sims[i];
    return n;
}

int phoneSimThreads(uint32_t sim, uint32_t *out, int cap)
{
    if (!readable(out, cap)) return -1;
    int index = sim_index(&phone.book, sim), n = 0;
    if (index < 0) return -1;
    for (unsigned i = 0; i < phone.book.thread_count; ++i) {
        if (!(phone.book.threads[i].sim_mask & (1u << index))) continue;
        if (n < cap) out[n] = phone.book.threads[i].id;
        ++n;
    }
    return n;
}

int phoneMessages(uint32_t thread, uint32_t *out, int cap)
{
    if (!readable(out, cap) || thread_index(&phone.book, thread) < 0) return -1;
    int n = 0;
    for (unsigned i = 0; i < phone.book.message_count; ++i) {
        if (phone.book.messages[i].thread != thread) continue;
        if (n < cap) out[n] = phone.book.messages[i].key;
        ++n;
    }
    return n;
}

int phoneMessageState(uint32_t message)
{
    if (!vw_in_script() || !phone.loaded) return -1;
    for (unsigned i = 0; i < phone.book.message_count; ++i)
        if (phone.book.messages[i].key == message) return phone.book.messages[i].flags;
    return -1;
}
