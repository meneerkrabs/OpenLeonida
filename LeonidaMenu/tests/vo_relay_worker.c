#include "vo_relay.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

volatile struct ol_vo_box ol_vo_box = {.magic = VO_BOX_MAGIC};
static uint8_t sent[VO_DGRAM_MAX], incoming[VO_DGRAM_MAX + 1];
static unsigned sent_len, incoming_len, sends, closes;
static uint64_t now;
static int fail_publish;

int vo_udp_open(const uint8_t ip[4], uint16_t port)
{
    assert(ip[0] == 192 && ip[3] == 13 && port == 47371);
    return 17;
}
void vo_udp_close(int fd) { assert(fd == 17); ++closes; }
int vo_udp_send(int fd, const uint8_t *buf, unsigned n)
{
    assert(fd == 17 && n <= sizeof sent);
    memcpy(sent, buf, n);
    sent_len = n;
    ++sends;
    return 1;
}
int vo_udp_recv(int fd, uint8_t *buf, unsigned cap)
{
    assert(fd == 17 && incoming_len <= cap);
    unsigned n = incoming_len;
    memcpy(buf, incoming, n);
    incoming_len = 0;
    return (int)n;
}
uint64_t vo_udp_now(void) { return now; }
uint64_t vo_udp_random(void) { return 123456; }

static bool rd(void *ctx, uint64_t off, void *out, uint32_t len)
{
    assert(off + len <= sizeof ol_vo_box);
    memcpy(out, (uint8_t *)ctx + off, len);
    return true;
}
static bool wr(void *ctx, uint64_t off, const void *in, uint32_t len)
{
    if (off == offsetof(struct ol_vo_box, response_seq) && fail_publish) {
        fail_publish = 0;
        return false;
    }
    assert(off + len <= sizeof ol_vo_box);
    memcpy((uint8_t *)ctx + off, in, len);
    return true;
}
static void step(void) { vo_relay_step((void *)&ol_vo_box, rd, wr); }
static void req(unsigned op)
{
    ol_vo_box.req.op = op;
    ++ol_vo_box.request_seq;
    step();
}
static void load(const char *path)
{
    FILE *f = fopen(path, "rb");
    assert(f);
    incoming_len = (unsigned)fread(incoming, 1, sizeof incoming, f);
    assert(incoming_len > 0);
    fclose(f);
}
static void same(const char *path)
{
    load(path);
    assert(sent_len == incoming_len && !memcmp(sent, incoming, sent_len));
    incoming_len = 0;
}
int main(int argc, char **argv)
{
    assert(argc == 7);
    ol_vo_box.req.mode = 1;
    ol_vo_box.req.ip[0] = 192;
    ol_vo_box.req.ip[1] = 168;
    ol_vo_box.req.ip[2] = 178;
    ol_vo_box.req.ip[3] = 13;
    ol_vo_box.req.port = 47371;
    memcpy((void *)ol_vo_box.req.password, "secret", 6);
    memcpy((void *)ol_vo_box.req.name, "Session", 7);
    memcpy((void *)ol_vo_box.req.nick, "Host", 4);
    fail_publish = 1;
    req(VO_REQ_OPEN);
    assert(!ol_vo_box.response_seq && sends == 1);
    step();
    assert(ol_vo_box.response_seq == 1 && sends == 1);
    assert(ol_vo_box.resp.state == VO_LINK_OPENING);
    same(argv[1]);
    now = 500;
    step();
    assert(sends == 2);
    same(argv[1]);
    load(argv[2]);
    req(VO_REQ_POLL);
    assert(ol_vo_box.resp.state == VO_LINK_OPEN && ol_vo_box.resp.roster_count == 2);
    assert(ol_vo_box.resp.session_id == 123456 && !memcmp((const void *)ol_vo_box.resp.peer, "Guest", 6));
    load(argv[3]);
    incoming[incoming_len - 1] ^= 1;
    req(VO_REQ_POLL);
    assert(!ol_vo_box.resp.len);
    load(argv[3]);
    ol_vo_box.req.len = 3;
    memcpy((void *)ol_vo_box.req.frame, "out", 3);
    req(VO_REQ_POLL);
    assert(ol_vo_box.resp.len == 3 && !memcmp((const void *)ol_vo_box.resp.frame, "in!", 3));
    same(argv[4]);
    ol_vo_box.req.len = 0;
    incoming_len = sizeof incoming;
    memset(incoming, 0, incoming_len);
    req(VO_REQ_POLL);
    assert(!ol_vo_box.resp.len);
    now = 2500;
    step();
    same(argv[5]);
    req(VO_REQ_CLOSE);
    same(argv[6]);
    assert(ol_vo_box.resp.state == VO_LINK_IDLE && closes == 1);
    req(VO_REQ_OPEN);
    now += 5000;
    req(VO_REQ_POLL);
    assert(ol_vo_box.resp.state == VO_LINK_ERROR && ol_vo_box.resp.error == 15 && closes == 2);
    vo_relay_stop();
    puts("loader: Python vectors, retries, publication, auth, frames, keep, leave, timeout OK");
}
