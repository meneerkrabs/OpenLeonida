#ifndef SHIP_CREATOR_H
#define SHIP_CREATOR_H
#include <stdint.h>
#include <stddef.h>

/* Host-tested contract for the v7 async prop maker. No native or script TLS
 * access lives here; the game bridge must supply a live scrThread context,
 * the Native-module Task<Prop> type index, pin/unpin and Task reads. */
enum { SC_OFF, SC_WAIT, SC_DONE, SC_FAILED, SC_QUARANTINE };
typedef struct ss_creator {
    uint32_t request;       /* caller token; never reused as task type */
    uint32_t type_index;    /* resolved in Native module context */
    uint64_t model;
    uint64_t task;          /* task returned by maker; 0 until accepted */
    uint64_t handle[2];
    uint64_t pin[4];
    uint32_t polls;
    uint32_t state;
    int pinned;
} ss_creator;

typedef struct ss_creator_ops {
    int (*context)(void *ctx, uint64_t *type_index); /* script thread + Native module + Task<Prop> index */
    int (*create)(void *ctx, uint64_t model, uint32_t type_index, uint64_t out[4]);
    int (*pin)(void *ctx, uint64_t holder[4], uint64_t task);
    int (*unpin)(void *ctx, uint64_t holder[4]);
    uint32_t (*status)(void *ctx, uint64_t task);
    uint64_t (*entity_lo)(void *ctx, uint64_t task);
    uint64_t (*entity_hi)(void *ctx, uint64_t task);
} ss_creator_ops;

void sc_init(ss_creator *c);
int  sc_begin(ss_creator *c, const ss_creator_ops *ops, void *ctx, uint64_t model, uint32_t token);
int  sc_poll(ss_creator *c, const ss_creator_ops *ops, void *ctx); /* 0 wait, 1 done, -1 failed/quarantine */
int  sc_release(ss_creator *c, const ss_creator_ops *ops, void *ctx); /* unpin on script thread; 1 released, 0 needs thread */
#endif
