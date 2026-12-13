/* In-memory vo_net.h for host tests: two queues of whole frames. The test moves frames from one menu instance's
 * out queue to the other's in queue, so it is also the place where frames get dropped, repeated or reordered.
 * No sockets, no server. A tiny stand-in for the rendezvous step lives in vo_net_open(): the test scripts the
 * result and reads back what the menu asked for. */
#include "vo_net.h"
#include <string.h>

#define VO_MEM_FRAMES 64
#define VO_MEM_BYTES 1024
typedef struct VoMemQueue { uint8_t data[VO_MEM_FRAMES][VO_MEM_BYTES]; uint32_t len[VO_MEM_FRAMES]; uint32_t head, count; } VoMemQueue;
static VoMemQueue s_out, s_in;

int vo_mem_open_result = 1;      /* what vo_net_open() answers: 1, 0 (still opening) or -VO_ERR_x */
uint32_t vo_mem_new_id = 4711;   /* the id a created session gets */
int vo_mem_recv_error;           /* next vo_net_recv() result when non-zero (then cleared) */
int vo_mem_opened, vo_mem_closed, vo_mem_is_open;
uint8_t vo_mem_mode;
uint32_t vo_mem_join_id;
char vo_mem_name[64], vo_mem_password[64], vo_mem_nick[64], vo_mem_peer[24];

static int push(VoMemQueue* q, const uint8_t* data, uint32_t len)
{
	uint32_t at;
	if (q->count == VO_MEM_FRAMES || len > VO_MEM_BYTES) return 0;
	at = (q->head + q->count++) % VO_MEM_FRAMES;
	memcpy(q->data[at], data, len);
	q->len[at] = len;
	return 1;
}
static int pop(VoMemQueue* q, uint8_t* data, uint32_t cap)
{
	uint32_t len;
	if (!q->count) return 0;
	len = q->len[q->head];
	if (len > cap) len = cap;
	memcpy(data, q->data[q->head], len);
	q->head = (q->head + 1) % VO_MEM_FRAMES;
	--q->count;
	return (int)len;
}
static void copy(char* d, const char* s, size_t cap) { d[0] = 0; if (s) { strncpy(d, s, cap - 1); d[cap - 1] = 0; } }

int vo_net_open(VoNetConfig* cfg)
{
	++vo_mem_opened;
	vo_mem_mode = cfg->mode;
	vo_mem_join_id = cfg->session_id;
	copy(vo_mem_name, cfg->name, sizeof vo_mem_name);
	copy(vo_mem_password, cfg->password, sizeof vo_mem_password);
	copy(vo_mem_nick, cfg->nick, sizeof vo_mem_nick);
	if (vo_mem_open_result <= 0) return vo_mem_open_result;
	if (cfg->mode == VO_NET_CREATE) cfg->session_id = vo_mem_new_id;
	memset(&s_out, 0, sizeof s_out);
	memset(&s_in, 0, sizeof s_in);
	vo_mem_is_open = 1;
	return 1;
}
int vo_net_send(const uint8_t* data, uint32_t len) { return vo_mem_is_open ? push(&s_out, data, len) : 0; }
int vo_net_recv(uint8_t* data, uint32_t cap)
{
	if (vo_mem_recv_error) { int e = vo_mem_recv_error; vo_mem_recv_error = 0; return e; }
	return vo_mem_is_open ? pop(&s_in, data, cap) : 0;
}
void vo_net_close(void) { ++vo_mem_closed; vo_mem_is_open = 0; }
int vo_net_peer_nick(char out[24]) { if (!vo_mem_peer[0]) return 0; copy(out, vo_mem_peer, 24); return 1; }

/* The wire, driven by the test. */
int vo_mem_take(uint8_t* data, uint32_t cap) { return pop(&s_out, data, cap); }      /* a frame this side sent */
int vo_mem_give(const uint8_t* data, uint32_t len) { return push(&s_in, data, len); } /* a frame for this side */
