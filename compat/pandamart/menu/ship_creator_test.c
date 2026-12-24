#include "ship_creator.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct fake { int ctx, creates, pins, unpins, status; uint64_t model, task, lo, hi; uint32_t ti, token; int pinfail, unpinfail; };
static int f_ctx(void *p, uint64_t *ti) { struct fake *f=p; if (!f->ctx) return 0; *ti=f->ti; return 1; }
static int f_create(void *p, uint64_t model, uint32_t ti, uint64_t out[4]) { struct fake *f=p; f->creates++; f->model=model; f->ti=ti; out[0]=f->task; return f->task != 0; }
static int f_pin(void *p, uint64_t h[4], uint64_t task) { struct fake *f=p; f->pins++; h[0]=task; return !f->pinfail; }
static int f_unpin(void *p, uint64_t h[4]) { struct fake *f=p; (void)h; f->unpins++; return !f->unpinfail; }
static uint32_t f_status(void *p, uint64_t t) { struct fake *f=p; (void)t; return (uint32_t)f->status; }
static uint64_t f_lo(void *p, uint64_t t) { struct fake *f=p; (void)t; return f->lo; }
static uint64_t f_hi(void *p, uint64_t t) { struct fake *f=p; (void)t; return f->hi; }
static ss_creator_ops ops={f_ctx,f_create,f_pin,f_unpin,f_status,f_lo,f_hi};
int main(void) {
    ss_creator c; struct fake f = {1,0,0,0,3, 0,0,0,0, 0x5a3,0,0,0};
    sc_init(&c);
    assert(sc_begin(&c,&ops,&f,0,1)==-1 && f.creates==0);
    f.ctx=0; assert(sc_begin(&c,&ops,&f,1,1)==-1 && f.creates==0); f.ctx=1;
    f.task=0x1000; assert(sc_begin(&c,&ops,&f,0xdf8cca00be5bd741ULL,1)==0);
    assert(f.creates==1 && f.pins==1 && f.ti==0x5a3 && c.state==SC_WAIT);
    assert(sc_begin(&c,&ops,&f,1,2)==-1); /* BUSY while waiting */
    assert(sc_poll(&c,&ops,&f)==0);
    f.status=5; f.lo=0xaa; f.hi=0xbb;
    assert(sc_poll(&c,&ops,&f)==1 && c.state==SC_DONE && c.handle[0]==0xaa && f.unpins==1);
    assert(sc_release(&c,&ops,&f)==1 && c.state==SC_OFF);
    /* time-out quarantines old task; new token cannot reuse it */
    sc_init(&c); f.task=0x2000; f.status=3; f.unpins=0; f.pins=0; f.creates=0;
    assert(sc_begin(&c,&ops,&f,0xdf8cca00be5bd741ULL,3)==0);
    for (int i=0;i<600;i++) assert(sc_poll(&c,&ops,&f)==0);
    assert(sc_poll(&c,&ops,&f)==-1 && c.state==SC_QUARANTINE);
    assert(sc_begin(&c,&ops,&f,1,4)==-1 && f.creates==1);
    f.ctx=0; assert(sc_release(&c,&ops,&f)==0); f.ctx=1;
    assert(sc_release(&c,&ops,&f)==1 && f.unpins==1 && c.state==SC_OFF);
    /* pin failure never yields a handle and stays quarantined */
    sc_init(&c); f.task=0x3000; f.pinfail=1; f.pins=0; f.unpins=0;
    assert(sc_begin(&c,&ops,&f,1,5)==-1 && c.state==SC_QUARANTINE && c.task==0x3000);
    assert(sc_poll(&c,&ops,&f)==-1);
    puts("PASS ship creator contract"); return 0;
}
