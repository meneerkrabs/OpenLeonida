/* No transport: the PS5 build links this until the loader offers the datagram relay described in
 * INTEGRATION.md. The menu itself is freestanding and has no socket calls (neither has the v0.6 menu). */
#include "vo_net.h"

int vo_net_open(VoNetConfig* cfg) { (void)cfg; return -VO_ERR_NO_HELPER; }
int vo_net_send(const uint8_t* data, uint32_t len) { (void)data; (void)len; return 0; }
int vo_net_recv(uint8_t* data, uint32_t cap) { (void)data; (void)cap; return 0; }
void vo_net_close(void) {}
int vo_net_peer_nick(char out[24]) { (void)out; return 0; }
