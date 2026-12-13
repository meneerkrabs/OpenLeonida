/* Menu-side VOL1 adapter. The game tick only copies bounded data to its own mailbox. */
#include "vo_bridge.h"
#include "vo_net.h"

volatile struct ol_vo_box ol_vo_box = {.magic = VO_BOX_MAGIC};
char g_voRelayEndpoint[VO_ENDPOINT_ROOM] = "192.168.178.13:47371";

static VoBridgeResp status;
static uint8_t rx[VO_FRAME_ROOM], tx[VO_FRAME_ROOM];
static uint32_t rx_len, tx_len, seq;
static unsigned age;
static uint8_t flight, opened, closing, stalled;

static int endpoint(const char *text, uint8_t ip[4], uint16_t *port)
{
    const char *p = text;
    if (!p) return 0;
    for (unsigned i = 0; i < 4; ++i) {
        unsigned n = 0, digits = 0;
        while (*p >= '0' && *p <= '9' && digits < 3) { n = n * 10 + (unsigned)(*p++ - '0'); ++digits; }
        if (!digits || n > 255 || *p++ != (i == 3 ? ':' : '.')) return 0;
        ip[i] = (uint8_t)n;
    }
    unsigned n = 0, digits = 0;
    while (*p >= '0' && *p <= '9' && digits < 5) { n = n * 10 + (unsigned)(*p++ - '0'); ++digits; }
    if (*p || !n || n > 65535 || !ip[0] || ip[0] >= 224) return 0;
    *port = (uint16_t)n;
    return 1;
}

int vo_net_set_endpoint(const char *text)
{
    uint8_t ip[4]; uint16_t port;
    if (opened || !endpoint(text, ip, &port)) return 0;
    unsigned i = 0;
    for (; text[i] && i + 1 < sizeof g_voRelayEndpoint; ++i) g_voRelayEndpoint[i] = text[i];
    g_voRelayEndpoint[i] = 0;
    return 1;
}

static void wipe_request(void)
{
    for (unsigned i = 0; i < sizeof ol_vo_box.req.password; ++i) ol_vo_box.req.password[i] = 0;
}

static void copy_text(volatile char *d, const char *s, unsigned cap)
{
    unsigned i = 0;
    if (s) for (; i + 1 < cap && s[i]; ++i) d[i] = s[i];
    for (; i < cap; ++i) d[i] = 0;
}

static void local_error(unsigned code)
{
    status.state = VO_LINK_ERROR;
    status.session_id = status.roster_count = rx_len = tx_len = 0;
    status.error = code;
    status.peer[0] = 0;
}

static void reap(void)
{
    if (!flight || __atomic_load_n(&ol_vo_box.response_seq, __ATOMIC_ACQUIRE) != seq) return;
    flight = stalled = 0;
    age = 0;
    wipe_request();
    if (closing || !opened) return;
    const volatile VoBridgeResp *r = &ol_vo_box.resp;
    status.state = r->state;
    status.session_id = r->session_id;
    status.roster_count = r->roster_count;
    status.error = r->error;
    for (unsigned i = 0; i + 1 < sizeof status.peer; ++i) status.peer[i] = r->peer[i];
    status.peer[sizeof status.peer - 1] = 0;
    uint32_t len = r->len;
    if (status.state > VO_LINK_ERROR || status.roster_count > VO_MAX_PEERS || status.error > VO_ERR_TIMEOUT ||
        (status.state == VO_LINK_OPEN && (!status.session_id || !status.roster_count)) ||
        (status.state == VO_LINK_ERROR && !status.error)) { local_error(VO_ERR_INTERNAL); return; }
    if (status.state == VO_LINK_IDLE) { local_error(VO_ERR_NO_HELPER); return; }
    if (status.state == VO_LINK_OPEN && len && len <= sizeof rx) {
        for (unsigned i = 0; i < len; ++i) rx[i] = r->frame[i];
        rx_len = len;
    }
}

static void post(unsigned op, unsigned len)
{
    ol_vo_box.req.op = op;
    ol_vo_box.req.len = len;
    flight = 1;
    age = 0;
    __atomic_store_n(&ol_vo_box.request_seq, ++seq, __ATOMIC_RELEASE);
}

void vo_net_tick(void)
{
    reap();
    if (flight) {
        if (age < 300 && ++age == 300) {
            stalled = 1;
            local_error(VO_ERR_NO_HELPER);
            wipe_request(); /* best effort if a dead loader left the open unacknowledged */
        }
        return;
    }
    if (closing) { closing = 0; post(VO_REQ_CLOSE, 0); return; }
    if (!opened || (status.state != VO_LINK_OPEN && status.state != VO_LINK_OPENING)) return;
    if (rx_len) return; /* never replace a frame not yet handed to the session code */
    for (unsigned i = 0; i < tx_len; ++i) ol_vo_box.req.frame[i] = tx[i];
    post(VO_REQ_POLL, tx_len);
    tx_len = 0;
}

int vo_net_open(VoNetConfig *cfg)
{
    reap();
    if (stalled) return -VO_ERR_NO_HELPER;
    if (opened) {
        if (status.state == VO_LINK_ERROR) return -(int)status.error;
        if (status.state != VO_LINK_OPEN) return 0;
        cfg->session_id = status.session_id;
        return 1;
    }
    if (flight || closing) return 0;
    uint8_t ip[4]; uint16_t port;
    if (!cfg->password || !cfg->password[0] || !endpoint(g_voRelayEndpoint, ip, &port)) {
        local_error(VO_ERR_INTERNAL);
        return -VO_ERR_INTERNAL;
    }
    ol_vo_box.req.mode = cfg->mode;
    ol_vo_box.req.session_id = cfg->session_id;
    ol_vo_box.req.port = port;
    for (unsigned i = 0; i < 4; ++i) ol_vo_box.req.ip[i] = ip[i];
    copy_text(ol_vo_box.req.name, cfg->name, sizeof ol_vo_box.req.name);
    copy_text(ol_vo_box.req.nick, cfg->nick, sizeof ol_vo_box.req.nick);
    unsigned n = 0;
    for (; n < sizeof ol_vo_box.req.password && cfg->password[n]; ++n) ol_vo_box.req.password[n] = (uint8_t)cfg->password[n];
    for (; n < sizeof ol_vo_box.req.password; ++n) ol_vo_box.req.password[n] = 0;
    opened = 1;
    status.state = VO_LINK_OPENING;
    status.error = status.session_id = status.roster_count = 0;
    status.peer[0] = 0;
    post(VO_REQ_OPEN, 0);
    return 0;
}

int vo_net_send(const uint8_t *data, uint32_t len)
{
    if (!opened || status.state != VO_LINK_OPEN || !len || len > sizeof tx) return 0;
    for (unsigned i = 0; i < len; ++i) tx[i] = data[i];
    tx_len = len; /* latest state wins; the session code repeats unacknowledged events */
    return 1;
}

int vo_net_recv(uint8_t *data, uint32_t cap)
{
    reap();
    if (!opened) return 0;
    if (status.state == VO_LINK_ERROR) return -(int)status.error;
    uint32_t n = rx_len;
    rx_len = 0;
    if (n > cap) return 0;
    for (unsigned i = 0; i < n; ++i) data[i] = rx[i];
    return (int)n;
}

void vo_net_close(void)
{
    if (opened) closing = 1;
    opened = 0;
    status.session_id = status.roster_count = rx_len = tx_len = 0;
    if (status.state != VO_LINK_ERROR) status.state = VO_LINK_IDLE;
    status.peer[0] = 0;
}

int vo_net_peer_nick(char out[24])
{
    if (!status.peer[0]) return 0;
    copy_text(out, status.peer, 24);
    return 1;
}

const VoBridgeResp *vo_net_status(void) { reap(); return &status; }
