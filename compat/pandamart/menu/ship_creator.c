#include "ship_creator.h"

void sc_init(ss_creator *c) { if (c) { *c = (ss_creator){0}; c->state = SC_OFF; } }

int sc_begin(ss_creator *c, const ss_creator_ops *ops, void *ctx, uint64_t model, uint32_t token) {
    if (!c || !ops || !token || !model || c->state == SC_WAIT || c->state == SC_QUARANTINE) return -1;
    if (!ops->context || !ops->create || !ops->pin || !ops->unpin || !ops->status || !ops->entity_lo || !ops->entity_hi) return -1;
    uint64_t ti = 0;
    if (!ops->context(ctx, &ti) || !ti || ti > 0xffffffffu) return -1;
    uint64_t out[4] = {0};
    if (!ops->create(ctx, model, (uint32_t)ti, out) || !out[0]) return -1;
    c->request = token; c->model = model; c->type_index = (uint32_t)ti; c->task = out[0];
    c->pinned = 0; c->polls = 0; c->handle[0] = c->handle[1] = 0;
    for (int i = 0; i < 4; ++i) c->pin[i] = 0;
    if (!ops->pin(ctx, c->pin, c->task)) {
        /* Never observe or reuse an unpinned task. Keep it quarantined. */
        c->state = SC_QUARANTINE; return -1;
    }
    c->pinned = 1; c->state = SC_WAIT; return 0;
}

int sc_poll(ss_creator *c, const ss_creator_ops *ops, void *ctx) {
    if (!c || !ops || !ctx) return -1;
    if (c->state == SC_QUARANTINE) return -1;
    if (c->state != SC_WAIT) return c->state == SC_DONE ? 1 : -1;
    if (++c->polls > 600) { c->state = SC_QUARANTINE; return -1; }
    uint32_t st = ops->status(ctx, c->task);
    if (st == 3) return 0;                       /* running */
    if (st != 5) { c->state = SC_QUARANTINE; return -1; } /* error/unknown */
    c->handle[0] = ops->entity_lo(ctx, c->task);
    c->handle[1] = ops->entity_hi(ctx, c->task);
    if (!ops->unpin(ctx, c->pin)) { c->state = SC_QUARANTINE; return -1; }
    c->pinned = 0; c->task = 0; c->state = SC_DONE;
    return (c->handle[0] | c->handle[1]) ? 1 : -1;
}

int sc_release(ss_creator *c, const ss_creator_ops *ops, void *ctx) {
    if (!c || !ops || !ops->unpin) return 0;
    if (c->state == SC_QUARANTINE) {
        uint64_t ti = 0;
        if (!ops->context || !ops->context(ctx, &ti)) return 0;
        if (c->pinned && ops->unpin(ctx, c->pin)) c->pinned = 0;
        c->task = 0; c->state = SC_OFF; return 1;
    }
    if (c->state == SC_DONE) { c->handle[0] = c->handle[1] = 0; c->state = SC_OFF; return 1; }
    return 0;
}
