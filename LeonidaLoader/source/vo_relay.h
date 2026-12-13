#ifndef OL_VO_RELAY_H
#define OL_VO_RELAY_H
#include <stdbool.h>
#include "vo_bridge.h"

/* Same offset based proc-memory contract as bridge.h, separate mailbox and context. */
void vo_relay_step(void *ctx,
    bool (*rd)(void *, uint64_t, void *, uint32_t),
    bool (*wr)(void *, uint64_t, const void *, uint32_t));
void vo_relay_stop(void);

/* Connected non-blocking IPv4 UDP. Fake sockets implement these in the host harness.
 * recv returns length (incl. oversize sentinel) or <=0 for no data. */
int vo_udp_open(const uint8_t ip[4], uint16_t port);
void vo_udp_close(int fd);
int vo_udp_send(int fd, const uint8_t *buf, unsigned len);
int vo_udp_recv(int fd, uint8_t *buf, unsigned cap);
uint64_t vo_udp_now(void);
uint64_t vo_udp_random(void);
#endif
