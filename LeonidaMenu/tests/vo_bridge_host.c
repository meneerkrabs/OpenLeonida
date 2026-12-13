/* In-process process-memory and UDP doubles. The real adapter and loader meet at ol_vo_box. */
#include "vo_relay.h"
#include <assert.h>
#include <stddef.h>
#include <string.h>

struct Packet { unsigned len; uint8_t bytes[VO_DGRAM_MAX + 1]; };
struct Queue { struct Packet data[64]; unsigned head, count; };
static struct Queue incoming, outgoing;
static uint64_t now;
uint64_t vo_host_random = 123456;
unsigned vo_host_opens, vo_host_closes;
uint16_t vo_host_port;
uint8_t vo_host_ip[4];

static int push(struct Queue *q, const uint8_t *data, unsigned len)
{
    if (!len || len > sizeof q->data[0].bytes || q->count == 64) return 0;
    struct Packet *p = &q->data[(q->head + q->count++) % 64];
    p->len = len;
    memcpy(p->bytes, data, len);
    return 1;
}
static int pop(struct Queue *q, uint8_t *data, unsigned cap)
{
    if (!q->count) return 0;
    struct Packet *p = &q->data[q->head];
    q->head = (q->head + 1) % 64;
    --q->count;
    unsigned n = p->len < cap ? p->len : cap;
    memcpy(data, p->bytes, n);
    return (int)n;
}
int vo_host_take(uint8_t *buf, unsigned cap) { return pop(&outgoing, buf, cap); }
int vo_host_give(const uint8_t *buf, unsigned n) { return push(&incoming, buf, n); }
/* Reuse the legacy test's Menu client; these aliases now carry VOL1 packets. */
int vo_mem_take(uint8_t *buf, unsigned cap) { return vo_host_take(buf, cap); }
int vo_mem_give(const uint8_t *buf, unsigned n) { return vo_host_give(buf, n); }
int vo_udp_open(const uint8_t ip[4], uint16_t port)
{
    memcpy(vo_host_ip, ip, 4);
    vo_host_port = port;
    ++vo_host_opens;
    return 7;
}
void vo_udp_close(int fd) { assert(fd == 7); ++vo_host_closes; incoming.count = 0; }
int vo_udp_send(int fd, const uint8_t *buf, unsigned len) { assert(fd == 7); return push(&outgoing, buf, len); }
int vo_udp_recv(int fd, uint8_t *buf, unsigned cap) { assert(fd == 7); return pop(&incoming, buf, cap); }
uint64_t vo_udp_now(void) { return now; }
uint64_t vo_udp_random(void) { return vo_host_random; }

static bool rd(void *ctx, uint64_t off, void *out, uint32_t len)
{
    assert(off + len <= sizeof ol_vo_box);
    memcpy(out, (uint8_t *)ctx + off, len);
    return true;
}
static bool wr(void *ctx, uint64_t off, const void *in, uint32_t len)
{
    assert(off + len <= sizeof ol_vo_box);
    memcpy((uint8_t *)ctx + off, in, len);
    return true;
}
void vo_host_step(uint64_t ms)
{
    now = ms;
    vo_relay_step((void *)&ol_vo_box, rd, wr);
}
unsigned vo_host_password_bytes(void)
{
    unsigned n = 0;
    for (unsigned i = 0; i < sizeof ol_vo_box.req.password; ++i) n += !!ol_vo_box.req.password[i];
    return n;
}
