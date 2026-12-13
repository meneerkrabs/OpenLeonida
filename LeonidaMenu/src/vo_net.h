#ifndef LEONIDA_VO_NET_H
#define LEONIDA_VO_NET_H
/* Datagram transport under the ViceOnline session code (viceonline_menu.c).
 *
 * Why an interface: in Leonida v0.6 the menu has no socket code at all. The loader owns a UDP socket, a
 * rendezvous/relay server and the encryption, and passes plain frames to the menu through game memory
 * (parity/v06/viceonline-protocol.md, sections 2 and 3). The menu side only ever sees whole frames, so that is
 * the cut: one frame in vo_net_send() is one frame out of the peer's vo_net_recv(). Delivery may drop, repeat or
 * reorder frames; the session code handles that the way v0.6 does (sequence numbers and acknowledged events).
 *
 * Implementations: tests/vo_net_mem.c (in-memory, host tests) and src/vo_net_none.c (no transport: what the
 * PS5 build links until the loader side of INTEGRATION.md exists). Nothing in this tree contacts a server. */
#include <stdint.h>

enum { VO_NET_CREATE = 1, VO_NET_JOIN = 2 };
/* Error numbers are the v0.6 ones (loader table ol_ename, menu table at .data.rel.ro 0xbe2a0). */
enum { VO_ERR_SERVER = 1, VO_ERR_VERSION = 2, VO_ERR_FULL = 3, VO_ERR_PASSWORD = 4, VO_ERR_GONE = 5,
       VO_ERR_LAYOUT = 6, VO_ERR_NAT = 7, VO_ERR_BUSY = 8, VO_ERR_NICK = 9, VO_ERR_PEER_LOST = 10,
       VO_ERR_EXPIRED = 11, VO_ERR_NO_NET = 12, VO_ERR_INTERNAL = 13, VO_ERR_NO_HELPER = 14, VO_ERR_TIMEOUT = 15 };

typedef struct VoNetConfig {
	uint8_t mode;           /* VO_NET_CREATE or VO_NET_JOIN */
	uint32_t session_id;    /* in: the id to join; out: the id of the created session */
	const char* name;       /* session name (create), at most 23 bytes */
	const char* password;   /* nonempty, first 16 bytes; borrowed only during vo_net_open() */
	const char* nick;
} VoNetConfig;

int vo_net_open(VoNetConfig* cfg);                      /* 1 = open, 0 = still opening (call again), < 0 = -VO_ERR_x */
int vo_net_send(const uint8_t* data, uint32_t len);     /* 1 = handed over, 0 = not sent */
int vo_net_recv(uint8_t* data, uint32_t cap);           /* > 0 = bytes of one frame, 0 = nothing, < 0 = -VO_ERR_x */
void vo_net_close(void);
/* Roster data. v0.6 learns the other player's nickname from the server's roster packet (protocol document,
 * section 3.3), which the menu never sees as a frame, so it cannot come through vo_net_recv(). Copies the
 * partner's nickname (NUL terminated, at most 23 bytes) and returns 1, or returns 0 when it is not known. */
int vo_net_peer_nick(char out[24]);
#endif
