/* Only producers may run concurrently. Detach the entire batch before
 * invoking mod code; reentrant emits always go to the following tick. */
#include "host.h"
#include "internal.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

enum { SUB_LIMIT = 64, NAME_LIMIT = 128, TEXT_LIMIT = 32768, QUEUE_LIMIT = 1024 };

typedef struct Event {
    struct Event *next;
    char name[NAME_LIMIT + 1];
    char json[];
} Event;

typedef struct {
    int id;
    VhEventHandler fn;
    void *ctx;
    char name[NAME_LIMIT + 1];
} Subscription;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    bool active;
    unsigned queued, count;
    Event *head, *tail;
    Subscription subs[SUB_LIMIT];
} bus;

static bool valid_name(const char *s)
{
    if (!s || !*s) return false;
    for (unsigned i = 0; s[i]; ++i) {
        char c = s[i];
        if (i == NAME_LIMIT || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || strchr("_:.-", c))) return false;
    }
    return true;
}

void vw_events_reset(bool active)
{
    pthread_mutex_lock(&lock);
    Event *head = bus.head;
    memset(&bus, 0, sizeof bus);
    bus.active = active;
    pthread_mutex_unlock(&lock);
    while (head) {
        Event *e = head;
        head = head->next;
        free(e);
    }
}

int eventSubscribe(HMODULE module, const char *name, VhEventHandler handler, void *ctx)
{
    if (!vw_owns(module) || !handler || !name || (strcmp(name, "*") && !valid_name(name))) return 0;
    pthread_mutex_lock(&lock);
    int id = bus.count < SUB_LIMIT ? vw_next_id() : 0;
    if (id) {
        Subscription *s = &bus.subs[bus.count++];
        *s = (Subscription){.id = id, .fn = handler, .ctx = ctx};
        strcpy(s->name, name);
    }
    pthread_mutex_unlock(&lock);
    return id;
}

BOOL eventUnsubscribe(int id)
{
    if (!vw_participant() || id <= 0) return FALSE;
    pthread_mutex_lock(&lock);
    unsigned i = 0;
    while (i < bus.count && bus.subs[i].id != id) ++i;
    bool found = i < bus.count;
    if (found) {
        --bus.count;
        memmove(bus.subs + i, bus.subs + i + 1, (bus.count - i) * sizeof *bus.subs);
    }
    pthread_mutex_unlock(&lock);
    return found;
}

BOOL eventEmit(const char *name, const char *json)
{
    if (!json) json = "null";
    if (!valid_name(name) || !vw_text(json, TEXT_LIMIT, false)) return FALSE;
    pthread_mutex_lock(&lock);
    bool ok = bus.active && bus.queued < QUEUE_LIMIT;
    if (ok && bus.count) {
        Event *e = malloc(sizeof *e + strlen(json) + 1);
        ok = e != NULL;
        if (e) {
            e->next = NULL;
            strcpy(e->name, name);
            strcpy(e->json, json);
            if (bus.tail) bus.tail->next = e;
            else bus.head = e;
            bus.tail = e;
            ++bus.queued;
        }
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

typedef struct { Subscription *sub; Event *event; } Delivery;
static void deliver(void *arg)
{
    Delivery *d = arg;
    d->sub->fn(d->event->name, d->event->json, d->sub->ctx);
}

bool vw_events_tick(void)
{
    pthread_mutex_lock(&lock);
    Event *head = bus.head;
    bus.head = bus.tail = NULL;
    bus.queued = 0;
    pthread_mutex_unlock(&lock);
    /* The ordered registry only changes on this participant. New IDs are
     * above the cutoff; resume after the last ID even on self-removal. */
    int cutoff = bus.count ? bus.subs[bus.count - 1].id : 0;
    bool ran = false;
    while (head) {
        Event *e = head;
        head = e->next;
        for (unsigned i = 0; i < bus.count && bus.subs[i].id <= cutoff;) {
            Subscription *s = &bus.subs[i++];
            if (strcmp(s->name, "*") && strcmp(s->name, e->name)) continue;
            int id = s->id;
            Delivery d = {s, e};
            vw_as_script(deliver, &d);
            ran = true;
            while (i && (i > bus.count || bus.subs[i - 1].id > id)) --i;
        }
        free(e);
    }
    return ran;
}
