/* VOL1 relay transport. No waits, allocation, DNS, game calls, or password logging. */
#include "vo_relay.h"
#include "vo_net.h"
#include <stddef.h>
#include <string.h>

#define OFF(f) offsetof(struct ol_vo_box, f)
#define QUEUE 64u
#define KEEP_MS 2000u
#define RETRY_MS 500u
#define OPEN_MS 5000u
#define DEAD_MS 12000u

enum { CREATE = 1, JOIN, LEAVE, ROSTER, FRAME, KEEP, ERROR };

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t *p, uint32_t x)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(x >> (8 * i));
}
static void wipe(void *buf, unsigned n)
{
    volatile uint8_t *p = buf;
    while (n--) *p++ = 0;
}

/* RFC 7693 BLAKE2s compression; VOL1 only uses one-shot keyed mode. */
static const uint32_t iv[8] = {
    0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
};
static const uint8_t sigma[10][16] = {
    {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15}, {14,10,4,8,9,15,13,6,1,12,0,2,11,7,5,3},
    {11,8,12,0,5,2,15,13,10,14,3,6,7,1,9,4}, {7,9,3,1,13,12,11,14,2,6,5,10,4,0,15,8},
    {9,0,5,7,2,4,10,15,14,1,11,12,6,8,3,13}, {2,12,6,10,0,11,8,3,4,13,7,5,15,14,1,9},
    {12,5,1,15,14,13,4,10,0,7,6,3,9,2,8,11}, {13,11,7,14,12,1,3,9,5,0,15,4,8,6,2,10},
    {6,15,14,9,11,3,0,8,12,2,13,7,1,4,10,5}, {10,2,8,4,7,6,1,5,15,11,9,14,3,12,13,0}
};
static uint32_t ror(uint32_t x, unsigned n) { return x >> n | x << (32 - n); }
static void mix(uint32_t *v, unsigned a, unsigned b, unsigned c, unsigned d, uint32_t x, uint32_t y)
{
    v[a] += v[b] + x; v[d] = ror(v[d] ^ v[a], 16);
    v[c] += v[d];     v[b] = ror(v[b] ^ v[c], 12);
    v[a] += v[b] + y; v[d] = ror(v[d] ^ v[a], 8);
    v[c] += v[d];     v[b] = ror(v[b] ^ v[c], 7);
}
static void compress(uint32_t *h, const uint8_t *p, uint32_t count, bool last)
{
    uint32_t m[16], v[16];
    for (unsigned i = 0; i < 16; ++i) m[i] = get32(p + i * 4);
    memcpy(v, h, sizeof iv);
    memcpy(v + 8, iv, sizeof iv);
    v[12] ^= count;
    if (last) v[14] = ~v[14];
    for (unsigned i = 0; i < 10; ++i) {
        const uint8_t *s = sigma[i];
        mix(v,0,4,8,12,m[s[0]],m[s[1]]);   mix(v,1,5,9,13,m[s[2]],m[s[3]]);
        mix(v,2,6,10,14,m[s[4]],m[s[5]]); mix(v,3,7,11,15,m[s[6]],m[s[7]]);
        mix(v,0,5,10,15,m[s[8]],m[s[9]]); mix(v,1,6,11,12,m[s[10]],m[s[11]]);
        mix(v,2,7,8,13,m[s[12]],m[s[13]]); mix(v,3,4,9,14,m[s[14]],m[s[15]]);
    }
    for (unsigned i = 0; i < 8; ++i) h[i] ^= v[i] ^ v[i + 8];
    wipe(m, sizeof m);
    wipe(v, sizeof v);
}
static void hash(uint8_t *out, unsigned outlen, const uint8_t *key, unsigned keylen,
                 const uint8_t *data, unsigned len)
{
    uint8_t block[64] = {0};
    uint32_t h[8], count = 64;
    memcpy(h, iv, sizeof h);
    h[0] ^= 0x01010000u | keylen << 8 | outlen;
    memcpy(block, key, keylen);
    compress(h, block, count, false);
    while (len > 64) { count += 64; compress(h, data, count, false); data += 64; len -= 64; }
    memset(block, 0, sizeof block);
    memcpy(block, data, len);
    compress(h, block, count + len, true);
    for (unsigned i = 0; i < outlen / 4; ++i) put32(out + i * 4, h[i]);
    wipe(block, sizeof block);
    wipe(h, sizeof h);
}

static int fd = -1;
static uint32_t state, error, sid, roster_count, roster_rev;
static uint8_t nonce[8], key[32], open_body[81], peer_slot, open_kind;
static char peer[VO_TEXT_ROOM];
static uint64_t opened_at, sent_at, heard_at;
static struct { uint32_t len; uint8_t bytes[VO_FRAME_ROOM]; } rx[QUEUE];
static unsigned head, queued;
static uint32_t done_seq;
static VoBridgeResp response;
static bool publish_pending;

static int send_packet(unsigned kind, const uint8_t *body, unsigned len)
{
    uint8_t buf[VO_DGRAM_MAX];
    memcpy(buf, "VOL1", 4);
    buf[4] = (uint8_t)kind;
    put32(buf + 5, sid);
    memcpy(buf + 9, nonce, sizeof nonce);
    if (len) memcpy(buf + VO_PACKET_HEAD, body, len);
    unsigned n = VO_PACKET_HEAD + len;
    hash(buf + n, VO_TAG_SIZE, key, sizeof key, buf, n);
    int ok = vo_udp_send(fd, buf, n + VO_TAG_SIZE);
    if (kind == CREATE) wipe(buf, n + VO_TAG_SIZE);
    return ok;
}

static void shutdown_link(uint32_t code, bool leave)
{
    if (fd >= 0) {
        if (leave && (state == VO_LINK_OPEN || state == VO_LINK_OPENING)) send_packet(LEAVE, NULL, 0);
        vo_udp_close(fd);
        fd = -1;
    }
    state = code ? VO_LINK_ERROR : VO_LINK_IDLE;
    error = code;
    sid = roster_count = roster_rev = peer_slot = head = queued = 0;
    memset(peer, 0, sizeof peer);
    wipe(key, sizeof key);
    wipe(open_body, sizeof open_body);
}

static void start(const VoBridgeReq *req, uint64_t now)
{
    uint8_t derivation[12] = "VOL1 key";
    unsigned n = 0;
    while (n < sizeof req->password && req->password[n]) ++n;
    shutdown_link(0, true);
    if (!n || (req->mode != VO_NET_CREATE && req->mode != VO_NET_JOIN) ||
        (req->mode == VO_NET_JOIN && !req->session_id) || !req->port) {
        shutdown_link(VO_ERR_INTERNAL, false);
        return;
    }
    fd = vo_udp_open(req->ip, req->port);
    if (fd < 0) { shutdown_link(VO_ERR_NO_NET, false); return; }
    uint64_t rnd = vo_udp_random();
    if (!rnd) rnd = 1;
    for (unsigned i = 0; i < sizeof nonce; ++i) nonce[i] = (uint8_t)(rnd >> (8 * i));
    sid = req->session_id;
    if (req->mode == VO_NET_CREATE) { sid = (uint32_t)vo_udp_random(); if (!sid) sid = 1; }
    put32(derivation + 8, sid);
    hash(key, sizeof key, req->password, n, derivation, sizeof derivation);
    open_kind = req->mode == VO_NET_CREATE ? CREATE : JOIN;
    if (open_kind == CREATE) {
        memcpy(open_body, key, sizeof key);
        open_body[32] = 2;  /* existing menu models one partner */
        memcpy(open_body + 33, req->name, VO_TEXT_ROOM - 1);
        memcpy(open_body + 57, req->nick, VO_TEXT_ROOM - 1);
    } else memcpy(open_body, req->nick, VO_TEXT_ROOM - 1);
    state = VO_LINK_OPENING;
    opened_at = sent_at = heard_at = now;
    send_packet(open_kind, open_body, open_kind == CREATE ? sizeof open_body : VO_TEXT_ROOM);
}

static bool take_roster(const uint8_t *body, unsigned n, uint64_t now)
{
    if (n < 6 || !body[4] || !body[5] || body[5] > VO_MAX_PEERS || n != 6u + 25u * body[5]) return false;
    uint32_t rev = get32(body);
    if (state == VO_LINK_OPEN && (int32_t)(rev - roster_rev) < 0) return false;
    unsigned mine = 0;
    const uint8_t *chosen = NULL;
    for (unsigned i = 0; i < body[5]; ++i) {
        const uint8_t *entry = body + 6 + 25 * i;
        if (!entry[0] || !entry[1] || !memchr(entry + 1, 0, VO_TEXT_ROOM)) return false;
        for (unsigned j = 0; j < i; ++j) if (body[6 + 25 * j] == entry[0]) return false;
        /* Renderer strings must not contain control or formatting bytes. */
        for (unsigned j = 1; j <= VO_TEXT_ROOM && entry[j]; ++j)
            if (entry[j] < 32 || entry[j] == 127 || entry[j] == '~') return false;
        if (entry[0] == body[4]) ++mine;
        else if (!chosen) chosen = entry;
    }
    if (mine != 1) return false;
    uint8_t next = chosen ? chosen[0] : 0;
    if (next != peer_slot) head = queued = 0;
    peer_slot = next;
    if (chosen) memcpy(peer, chosen + 1, VO_TEXT_ROOM);
    else memset(peer, 0, sizeof peer);
    roster_rev = rev;
    roster_count = body[5];
    if (state == VO_LINK_OPENING) {
        state = VO_LINK_OPEN;
        sent_at = now;
        wipe(open_body, sizeof open_body);
    }
    return true;
}

static void network(uint64_t now)
{
    if (fd < 0) return;
    uint8_t dat[VO_DGRAM_MAX + 1], tag[VO_TAG_SIZE];
    for (unsigned i = 0; i < 16; ++i) {
        int n = vo_udp_recv(fd, dat, sizeof dat);
        if (n <= 0) break;
        if (n < (int)(VO_PACKET_HEAD + VO_TAG_SIZE) || n > (int)VO_DGRAM_MAX ||
            memcmp(dat, "VOL1", 4) || get32(dat + 5) != sid || memcmp(dat + 9, nonce, sizeof nonce)) continue;
        unsigned size = (unsigned)n - VO_TAG_SIZE;
        hash(tag, sizeof tag, key, sizeof key, dat, size);
        unsigned diff = 0;
        for (unsigned j = 0; j < sizeof tag; ++j) diff |= tag[j] ^ dat[size + j];
        if (diff) continue;
        const uint8_t *body = dat + VO_PACKET_HEAD;
        size -= VO_PACKET_HEAD;
        if (dat[4] == ROSTER && take_roster(body, size, now)) heard_at = now;
        if (dat[4] == ERROR && state == VO_LINK_OPENING && size == 1 && body[0] && body[0] <= VO_ERR_TIMEOUT) {
            shutdown_link(body[0], false);
            return;
        }
        if (dat[4] == FRAME && state == VO_LINK_OPEN && size >= 2 && peer_slot && body[0] == peer_slot) {
            if (queued == QUEUE) { head = (head + 1) % QUEUE; --queued; }
            unsigned at = (head + queued++) % QUEUE;
            rx[at].len = size - 1;
            memcpy(rx[at].bytes, body + 1, size - 1);
        }
    }
    if (state == VO_LINK_OPENING) {
        if (now - opened_at >= OPEN_MS) shutdown_link(VO_ERR_TIMEOUT, true);
        else if (now - sent_at >= RETRY_MS) {
            send_packet(open_kind, open_body, open_kind == CREATE ? sizeof open_body : VO_TEXT_ROOM);
            sent_at = now;
        }
    } else if (state == VO_LINK_OPEN) {
        if (now - heard_at >= DEAD_MS) shutdown_link(VO_ERR_EXPIRED, true);
        else if (now - sent_at >= KEEP_MS) { send_packet(KEEP, NULL, 0); sent_at = now; }
    }
}

void vo_relay_stop(void)
{
    shutdown_link(0, true);
    done_seq = 0;
    publish_pending = false;
}

void vo_relay_step(void *ctx, bool (*rd)(void *, uint64_t, void *, uint32_t),
                   bool (*wr)(void *, uint64_t, const void *, uint32_t))
{
    struct { uint64_t magic; uint32_t seq, ack; } prefix;
    if (!rd(ctx, 0, &prefix, sizeof prefix) || prefix.magic != VO_BOX_MAGIC) { vo_relay_stop(); return; }
    uint64_t now = vo_udp_now();
    network(now);
    if (!publish_pending) {
        if (prefix.seq == prefix.ack) return;
        VoBridgeReq req;
        if (!rd(ctx, OFF(req), &req, offsetof(VoBridgeReq, frame))) return;
        if (req.op == VO_REQ_OPEN) start(&req, now);
        else if (req.op == VO_REQ_CLOSE) shutdown_link(0, true);
        else if (req.op == VO_REQ_POLL && req.len && req.len <= sizeof req.frame && state == VO_LINK_OPEN) {
            if (!rd(ctx, OFF(req.frame), req.frame, req.len)) { wipe(req.password, sizeof req.password); return; }
            send_packet(FRAME, req.frame, req.len);
        }
        wipe(req.password, sizeof req.password);
        response.state = state;
        response.session_id = state == VO_LINK_OPEN ? sid : 0;
        response.roster_count = roster_count;
        response.error = error;
        memcpy(response.peer, peer, sizeof peer);
        response.len = 0;
        if (req.op == VO_REQ_POLL && queued) {
            response.len = rx[head].len;
            memcpy(response.frame, rx[head].bytes, response.len);
            head = (head + 1) % QUEUE;
            --queued;
        }
        done_seq = prefix.seq;
        publish_pending = true;
    }
    if (prefix.ack == done_seq ||
        (wr(ctx, OFF(resp), &response, (uint32_t)offsetof(VoBridgeResp, frame) + response.len) &&
         wr(ctx, OFF(response_seq), &done_seq, sizeof done_seq))) publish_pending = false;
}

#ifndef VO_RELAY_FAKE_IO
#include <fcntl.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

int vo_udp_open(const uint8_t ip[4], uint16_t port)
{
    if (!ip[0] || ip[0] >= 224) return -1;
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return -1;
    int flags = fcntl(s, F_GETFL);
    struct sockaddr_in addr = {0};
    addr.sin_len = sizeof addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    memcpy(&addr.sin_addr, ip, 4);
    if (flags < 0 || fcntl(s, F_SETFL, flags | O_NONBLOCK) < 0 ||
        connect(s, (struct sockaddr *)&addr, sizeof addr) < 0) { close(s); return -1; }
    return s;
}
void vo_udp_close(int s) { close(s); }
int vo_udp_send(int s, const uint8_t *buf, unsigned len) { return send(s, buf, len, 0) == (ssize_t)len; }
int vo_udp_recv(int s, uint8_t *buf, unsigned cap) { return (int)recv(s, buf, cap, 0); }
uint64_t vo_udp_now(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}
uint64_t vo_udp_random(void)
{
    uint64_t out;
    arc4random_buf(&out, sizeof out);
    return out;
}
#endif
