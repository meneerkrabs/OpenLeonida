#ifndef OL_VO_BRIDGE_H
#define OL_VO_BRIDGE_H
#include <stdint.h>

#define VO_BOX_MAGIC UINT64_C(0x3142584f564c4f) /* OLVOXB1 */
#define VO_DGRAM_MAX 1024u
#define VO_PACKET_HEAD 17u
#define VO_TAG_SIZE 16u
#define VO_FRAME_ROOM (VO_DGRAM_MAX - VO_PACKET_HEAD - VO_TAG_SIZE - 1u)
#define VO_MAX_PEERS 8u
#define VO_TEXT_ROOM 24u
#define VO_ENDPOINT_ROOM 22u /* 255.255.255.255:65535 + NUL */

enum { VO_REQ_POLL, VO_REQ_OPEN, VO_REQ_CLOSE };
enum { VO_LINK_IDLE, VO_LINK_OPENING, VO_LINK_OPEN, VO_LINK_ERROR };

typedef struct VoBridgeReq {
    uint32_t op, mode, session_id, len;
    uint16_t port;
    uint8_t ip[4];
    char name[VO_TEXT_ROOM], nick[VO_TEXT_ROOM];
    uint8_t password[16];
    uint8_t frame[VO_FRAME_ROOM];
} VoBridgeReq;

typedef struct VoBridgeResp {
    uint32_t state, session_id, roster_count, error, len;
    char peer[VO_TEXT_ROOM];
    uint8_t frame[VO_FRAME_ROOM];
} VoBridgeResp;

/* Single-producer request and response. Body first, generation last. A producer never
 * touches a body again until the other side has acknowledged its generation. */
struct ol_vo_box {
    uint64_t magic;
    uint32_t request_seq, response_seq;
    VoBridgeReq req;
    VoBridgeResp resp;
};
extern volatile struct ol_vo_box ol_vo_box;

/* Menu adapter extensions, all on the script thread. */
extern char g_voRelayEndpoint[VO_ENDPOINT_ROOM];
int vo_net_set_endpoint(const char *text);
void vo_net_tick(void);
const VoBridgeResp *vo_net_status(void);
#endif
