/* ViceOnline Menu (Leonida v0.6 p67, p31, p229): page lookup, session state machine, chat, teleport requests and
 * the partner's map blip. Wire formats: vo_wire.c. Transport: vo_net.h. Game calls: fx.h only.
 *
 * Every rule below that comes from v0.6 names the function it was read from (Ghidra addresses, menu vaddr +
 * 0x100000); parity/v06/viceonline-protocol.md has the quotes. What v0.6 does and this file does not is listed
 * in REPORT.md: above all there is no ped for the other player here (no "ghost"). */
#include "viceonline_menu.h"
#include "loose_rows.h"
#include "vo_net.h"
#include "vo_wire.h"
#include "fx.h"
#include "osk.h"
#include "offsets.h"
#ifdef OL_VO_RELAY
#include "vo_bridge.h"
#endif

int32_t g_voHostWorld = 1;
int32_t g_voSyncArea = 1;
int32_t g_voSharedRadius = 500;
int32_t g_voFriendlyFire;
int32_t g_voAcceptTeleport = 1;
int32_t g_voNameTag = 1;
int32_t g_voMapBlip = 1;
int32_t g_voShareWaypoint = 1;
int32_t g_voStatusBar = 1;
int32_t g_voDebugOverlay;
int32_t g_voSyncEngine;

char g_voTextStatus[64] = "Offline";   /* v0.6 .data 0x119480 */
char g_voTextNick[64] = "-";
char g_voTextHost[64] = "-";
char g_voTextId[64] = "-";
char g_voTextName[64] = "-";
char g_voTextPlayer[2][64] = {"-", "-"};
char g_voTextPartner[48] = "off";      /* v0.6 .data 0x119680 */
char g_voTextPartnerInfo[48] = "-";

int32_t g_voState;
uint32_t g_voSessionId;
int32_t g_voPeerHere;
float g_voPeerPos[3];
float g_voPeerVel[3];
int32_t g_voPeerRtt = -1;
char g_voPeerNick[24];
uint32_t g_voRecvFrames, g_voSentFrames, g_voBadFrames;
char g_voNote[112];
uint32_t g_voNoteSeq;
uint32_t g_voTextRev;
int32_t g_voTagOn;
float g_voTagPos[3];

/* Native handlers (runtime addresses = v0.6 image offset + 0x400000; shapes: parity/v06/actions/resolve_shape.py).
 * GET_ENTITY_SPEED_VECTOR: tools/game/native_handlers.tsv "0x6f64340 ... GET_ENTITY_SPEED_VECTOR Entity p0, BOOL
 *   relative Vector3"; v0.6 FUN_00188c7a "FUN_0015b9cf(0x6b64340,local_450,3,local_530)" with the ped handle in
 *   slots 0..1 and slot 2 = 0, result copied to record +0x2c (menu .text call 0x88d22).
 * Blip natives, all from v0.6 FUN_0018dae2 / FUN_00184e63 (hash-only in the tsv, menu .text call sites):
 *   0x8dbc1 / 0x8dc21: FUN_0015b9cf(0x6d12f00,local_68,3,local_88)  style hash, x|y, z -> handle
 *   0x8db74: FUN_0015b9cf(0x6d14910,local_68,3,local_88)  handle, x|y, z (move)
 *   0x84e94: FUN_0015b9cf(0x6d13d60,&local_18,1,local_38) address of the handle (remove) */
#define VO_NATIVE_SPEED_VECTOR ((uintptr_t)0x6f64340)
/* 0x188c7a.c: native image address 0x6bc4550, zero slots, binary32 seconds;
 * parity/v06/actions/shapes.json confirms the result store (no input-slot loads). */
#define VO_NATIVE_FRAME_SECONDS 0x6fc4550u
static const char kVoVersion[] = "OpenLeonida/1"; /* protocol build identifier, not the closed v0.6 release */
static uint8_t s_peerFps, s_localFps;
static uint16_t s_peerVersion;
#define VO_NATIVE_BLIP_ADD ((uintptr_t)0x7112f00)
#define VO_NATIVE_BLIP_MOVE ((uintptr_t)0x7114910)
#define VO_NATIVE_BLIP_REMOVE ((uintptr_t)0x7113d60)
#define VO_BLIP_STYLE 0x4849ba91u       /* v0.6 FUN_00175d31: "uVar60 = 0x4849ba91; if (DAT_00219700 == 0) ..." */
#define VO_BLIP_STYLE_PLAIN 0xfaab68a9u /* "... uVar60 = 0xfaab68a9": the style v0.6 falls back to */

#define VO_FRAME_USEC 0x8235u   /* v0.6 FUN_00175d31: "DAT_00262cb0 = (ulong)(uint)DAT_0021a348 * 0x8235" */
#define VO_SILENT_TICKS 150     /* v0.6 "no frame for 5 s" at that 30 frames per second clock */
#define VO_TAG_RANGE 400.0f     /* v0.6 DAT_001d3704 */
#define VO_RING 32              /* v0.6 FUN_001843a2: slot (seq & 0x1f), refused when 0x21 are unacknowledged */

static const char kPrefix[] = "~BLIP_AMBIENT_TOGETHER~ ViceOnline: ";   /* v0.6 .rodata 0xe9e7f */
static const char kChatPrefix[] = "~BLIP_AMBIENT_TOGETHER~ ";           /* v0.6 .rodata 0xdc02e */

/* v0.6 error texts, index = error number (pointer table at .data.rel.ro 0xbe2a0). */
static const char* const kErrors[16] = {
	"ViceOnline error", "Server not reachable", "Update the menu", "Session is full", "Wrong ID or password",
	"Wrong ID or password", "Session uses another menu version", "Could not connect (NAT)", "Server busy, try again",
	"Nickname is empty", "Other player lost", "Disconnected by the server", "No network", "Online error",
	"Helper not running", "Timed out",
};

static char s_nick[24];
static char s_name[24];
static char s_password[17]; /* FUN_001845cb: first 16 bytes, plus a local terminator */
static void clear_secret(char* buf, unsigned len)
{
	volatile char* p = buf;
	for (unsigned i = 0; i < len; ++i) p[i] = 0;
}
static uint8_t s_host;          /* we created the session */
static uint32_t s_tick;
static uint32_t s_boot;
static uint32_t s_seq;
static uint8_t s_ring[VO_RING][VO_EV_SIZE];
static uint16_t s_evHead, s_evTail;       /* newest event made, newest event the partner confirmed */
static uint32_t s_peerBoot, s_peerSeq, s_peerClock, s_peerClockAt;
static uint16_t s_peerEvent;              /* newest event of the partner that was handled here */
static uint8_t s_peerRecords;
static uint32_t s_peerAt;                 /* tick of the partner's last record */
static uint32_t s_blip;
static float s_blipPos[3];
static uint8_t s_blipPlain;
static uint32_t s_waypointBlip;
static struct { uint16_t revision; uint8_t on, resend; float x, y; } s_waypoint;
static uint8_t s_tpPending, s_tpBusy, s_peerPosValid;
static uint32_t s_padArg; /* one command; page is implied by the validated arg */
static float s_tp[3];
static uint8_t s_kb, s_kbNext, s_kbBlocked; /* keyboard dialog that is open / that opens next */
static uint16_t s_kbWait;
static uint32_t s_kbId;
static uint32_t s_cfgId;
static uint8_t s_cfgMode;

static char* put(char* d, const char* end, const char* s)
{
	while (*s && d < end) *d++ = *s++;
	*d = 0;
	return d;
}

static char* put_u32(char* d, const char* end, uint32_t v)
{
	char t[10];
	int n = 0;
	do t[n++] = (char)('0' + v % 10); while ((v /= 10) != 0);
	while (n && d < end) *d++ = t[--n];
	*d = 0;
	return d;
}

static void note2(const char* prefix, const char* who, const char* text)
{
	char* d = g_voNote;
	const char* end = g_voNote + sizeof g_voNote - 1;
	d = put(d, end, prefix);
	d = put(d, end, who);
	put(d, end, text);
	++g_voNoteSeq;
}

static const char* nick_or_player(const char* nick) { return nick[0] ? nick : "Player"; }   /* v0.6 FUN_001848d6 */
static const char* error_text(int err) { return kErrors[err > 0 && err < 16 ? err : 0]; }

/* v0.6 FUN_00184203: leading and trailing spaces dropped; printable ASCII kept except " & < > \ and ~ (mask
 * 0x400000014000011 over c - 0x22, then "bVar10 != 0x7e"); well formed multi-byte UTF-8 kept; cap - 1 bytes. */
static int clean_name(char* out, const char* in, int cap)
{
	const uint8_t* p = (const uint8_t*)in;
	int n = 0;
	while (*p == ' ') ++p;
	while (*p && n < cap - 1) {
		uint8_t c = *p;
		int len = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : (c & 0xf8) == 0xf0 ? 4 : 0, ok = len != 0;
		for (int i = 1; ok && i < len; ++i) ok = (p[i] & 0xc0) == 0x80;
		if (len == 1) ok = c >= 0x20 && c < 0x7e && c != '"' && c != '&' && c != '<' && c != '>' && c != '\\';
		if (ok && n + len < cap)
			for (int i = 0; i < len; ++i) out[n++] = (char)p[i];
		p += ok && len > 1 ? len : 1;
	}
	while (n && out[n - 1] == ' ') --n;
	out[n] = 0;
	return n;
}

static void session_reset(void)
{
	s_evHead = s_evTail = 0;
	s_peerBoot = s_peerSeq = 0;
	s_peerEvent = 0;
	s_peerRecords = 0;
	s_seq = 0;
	g_voPeerHere = 0;
	g_voPeerRtt = -1;
	s_peerPosValid = s_tpPending = s_blipPlain = 0;
	g_voPeerNick[0] = 0;
	g_voTagOn = 0;
}

static void blip_remove(void)
{
	if (s_blip) {
		uint64_t arg = (uint64_t)(uintptr_t)&s_blip;
		fx_native(VO_NATIVE_BLIP_REMOVE, &arg, 1, 0);
	}
	s_blip = 0;   /* v0.6 FUN_00184e63: "*param_1 = 0" after the call */
}

/* v0.6 FUN_0018dae2: create with the style hash, fall back to the plain style when the game returns 0, move an
 * existing blip. The blip's name (native 0x6d179b0 with a string object built in menu memory) is not ported. */
static void blip_update(const float* pos)
{
	uint64_t args[3], out[4] = {0, 0, 0, 0};
	args[1] = fx_xy(pos[0], pos[1]);
	args[2] = fx_float(pos[2]);
	if (s_blip) {
		if (pos[0] == s_blipPos[0] && pos[1] == s_blipPos[1] && pos[2] == s_blipPos[2]) return;
		args[0] = s_blip;
		fx_native(VO_NATIVE_BLIP_MOVE, args, 3, out);
	} else {
		args[0] = s_blipPlain ? VO_BLIP_STYLE_PLAIN : VO_BLIP_STYLE;
		fx_native(VO_NATIVE_BLIP_ADD, args, 3, out);
		s_blip = (uint32_t)out[0];
		if (!s_blip && !s_blipPlain) {
			s_blipPlain = 1;
			args[0] = VO_BLIP_STYLE_PLAIN;
			fx_native(VO_NATIVE_BLIP_ADD, args, 3, out);
			s_blip = (uint32_t)out[0];
		}
	}
	for (int i = 0; i < 3; ++i) s_blipPos[i] = pos[i];
}

/* v0.6 FUN_001843a2: an event needs a connected partner, at most 0x38 bytes and a free ring slot. */
static int event_push(uint16_t type, const uint8_t* data, uint32_t len)
{
	uint16_t seq = (uint16_t)(s_evHead + 1);
	if (!g_voPeerHere || len > VO_EV_DATA || (uint16_t)(seq - s_evTail) >= VO_RING + 1) return 0;
	vo_event_build(s_ring[seq & (VO_RING - 1)], s_boot, seq, type, data, len);
	s_evHead = seq;
	return 1;
}

static void waypoint_remove(void)
{
	if (s_waypointBlip) {
		const uint64_t arg = (uintptr_t)&s_waypointBlip;
		fx_native(VO_NATIVE_BLIP_REMOVE, &arg, 1, 0);
		s_waypointBlip = 0;
	}
}

/* 0x188c7a.c: sample every eight frames, publish only on an edge or >1 m movement.
 * 0x15cca6.c: read disabled byte +0x14a and packed XY +0xd0. Preserve the last
 * published sample when the reliable ring is full so the next sample retries. */
static void waypoint_send(void)
{
	if (!g_voPeerHere || (!s_waypoint.resend && (s_tick & 7) && (g_voShareWaypoint || !s_waypoint.on))) return;
	float pos[3] = {0, 0, 0};
	int on = 0;
	if (g_voShareWaypoint) {
		uintptr_t blip = fx_read64(GAME_WAYPOINT_BLIP);
		if (blip && !(fx_read32(blip + 0x148) & 0x00ff0000u)) {
			uint64_t raw[4] = {fx_read64(blip + 0xd0), 0, 0, 0};
			FxVec3 at = fx_vec3(raw);
			pos[0] = at.x;
			pos[1] = at.y;
			on = vo_pos_ok(pos);
		}
	}
	float dx = pos[0] - s_waypoint.x, dy = pos[1] - s_waypoint.y;
	int changed = on != s_waypoint.on || (on && dx * dx + dy * dy > 1.0f);
	if (!changed && !s_waypoint.resend) return;
	uint16_t revision = (uint16_t)(s_waypoint.revision + changed);
	uint8_t data[12] = {(uint8_t)revision, (uint8_t)(revision >> 8), (uint8_t)on, 0};
	vo_put_f32(data + 4, on ? pos[0] : 0.0f);
	vo_put_f32(data + 8, on ? pos[1] : 0.0f);
	if (!event_push(VO_EV_WAYPOINT, data, sizeof data)) return;
	s_waypoint.revision = revision;
	s_waypoint.on = (uint8_t)on;
	s_waypoint.x = on ? pos[0] : 0.0f;
	s_waypoint.y = on ? pos[1] : 0.0f;
	s_waypoint.resend = 0;
}

/* v0.6 0x175d31.c: this has its own handle, uses style 0xfaab68a9,
 * and uses Z=0 when ground height is unavailable. The wire carries XY only. */
static void waypoint_receive(const uint8_t* data)
{
	float pos[3] = {vo_get_f32(data + 4), vo_get_f32(data + 8), 0};
	if (data[2] != 1 || !vo_pos_ok(pos)) {
		waypoint_remove();
		return;
	}
	uint64_t args[3] = {s_waypointBlip ? s_waypointBlip : VO_BLIP_STYLE_PLAIN, fx_xy(pos[0], pos[1]), 0};
	uint64_t out[4] = {0};
	fx_native(s_waypointBlip ? VO_NATIVE_BLIP_MOVE : VO_NATIVE_BLIP_ADD, args, 3, out);
	if (!s_waypointBlip) s_waypointBlip = (uint32_t)out[0];
}

static void peer_gone(const char* text)
{
	if (g_voPeerHere) note2(kPrefix, nick_or_player(g_voPeerNick), text);
	blip_remove();
	waypoint_remove();
	s_waypoint.on = s_waypoint.resend = 0;
	s_peerBoot = 0;
	s_peerRecords = 0;
	s_evTail = s_evHead;
	s_peerPosValid = s_tpPending = 0;
	g_voPeerHere = 0;
	g_voPeerRtt = -1;
	g_voTagOn = 0;
	if (g_voState == VO_PLAYING) g_voState = VO_WAITING;
}

static void session_end(int err)
{
	vo_net_close();
	blip_remove();
	waypoint_remove();
	s_waypoint.revision = s_waypoint.on = s_waypoint.resend = 0;
	session_reset();
	clear_secret(s_password, sizeof s_password);
	g_voSessionId = 0;
	g_voState = err ? VO_FAILED : VO_OFFLINE;
	if (err) put(g_voTextStatus, g_voTextStatus + sizeof g_voTextStatus - 1, error_text(err));
}

int viceonline_take_teleport(float out[3])
{
	if (!s_tpPending) return 0;
	s_tpPending = 0;
	for (int i = 0; i < 3; ++i) out[i] = s_tp[i];
	return 1;
}

int viceonline_set_nick(const char* text)
{
	char clean[24];
	if (!clean_name(clean, text, sizeof clean)) return 0;
	put(s_nick, s_nick + sizeof s_nick - 1, clean);
	return 1;
}

static int session_begin(uint8_t mode, uint32_t id, const char* name, const char* password)
{
	int n = 0;
	if (g_voState != VO_OFFLINE && g_voState != VO_FAILED) return 0;
	if (!password || !password[0]) {
		/* v0.6 FUN_0013b821: "ViceOnline: a session needs a password" */
		if (mode == VO_NET_CREATE) note2("ViceOnline: a session needs a password", "", "");
		return 0;
	}
	if (mode == VO_NET_JOIN && !id) return 0;
	while (password[n] && n < (int)sizeof s_password - 1) { s_password[n] = password[n]; ++n; }
	s_password[n] = 0;
	/* v0.6 FUN_0013b821: session name = at most 0x17 bytes, everything outside 0x20..0x7e becomes '?' */
	for (n = 0; name && name[n] && n < 23; ++n) s_name[n] = (uint8_t)name[n] < 0x20 || (uint8_t)name[n] > 0x7e ? '?' : name[n];
	s_name[n] = 0;
	session_reset();
	s_host = mode == VO_NET_CREATE;
	s_cfgMode = mode;
	s_cfgId = id;
	g_voSessionId = 0;
	g_voState = VO_OPENING;
	return 1;
}

int viceonline_create(const char* name, const char* password) { return session_begin(VO_NET_CREATE, 0, name, password); }
int viceonline_join(uint32_t id, const char* password) { return session_begin(VO_NET_JOIN, id, 0, password); }

void viceonline_leave(void)
{
	if (g_voState == VO_OFFLINE || g_voState == VO_FAILED) { g_voState = VO_OFFLINE; return; }
	session_end(0);
}

/* v0.6 FUN_001844ec: the line shown for a chat message; bytes below 0x20, above 0x7d and < > become spaces. */
static void chat_note(const char* who, const uint8_t* text, uint32_t len)
{
	char line[60];
	uint32_t n = len < 0x38 ? len : 0x38;
	for (uint32_t i = 0; i < n; ++i) {
		uint8_t c = text[i];
		line[i] = (char)((c & 0xfd) == 0x3c || c > 0x7d || c < 0x20 ? ' ' : c);
	}
	line[n] = 0;
	g_voNote[0] = 0;
	{
		char* d = put(g_voNote, g_voNote + sizeof g_voNote - 1, kChatPrefix);
		d = put(d, g_voNote + sizeof g_voNote - 1, who);
		d = put(d, g_voNote + sizeof g_voNote - 1, ": ");
		put(d, g_voNote + sizeof g_voNote - 1, line);
	}
	++g_voNoteSeq;
}

int viceonline_chat(const char* text)
{
	uint32_t len = 0;
	while (text[len]) ++len;
	/* v0.6 FUN_0013b821: at most 0x38 bytes, cut back to the start of a UTF-8 sequence */
	if (len > VO_EV_DATA) {
		len = VO_EV_DATA;
		while (len && ((uint8_t)text[len] & 0xc0) == 0x80) --len;
	}
	if (!len || !event_push(VO_EV_CHAT, (const uint8_t*)text, len)) {
		note2("ViceOnline: message not sent (no player connected)", "", "");
		return 0;
	}
	chat_note("You", (const uint8_t*)text, len);
	return 1;
}

/* v0.6 FUN_00175d31, switch on the event type's high byte, case 7. */
static void event_handle(const uint8_t* ev)
{
	uint16_t type = vo_event_type(ev);
	uint8_t len = vo_event_len(ev);
	const uint8_t* data = vo_event_data(ev);
	const char* who = nick_or_player(g_voPeerNick);
	if (type == VO_EV_CHAT) {
		if (len >= 1 && len <= VO_EV_DATA) chat_note(who, data, len);
	} else if (type == VO_EV_SUMMON && len == 0x10) {
		/* x, y, z, heading. Refused when requests are off or the position is outside the v0.6 box
		 * (DAT_001d43a0 = 20000, 20000, 5000, 10). v0.6 also refuses while its own menu is busy. */
		float pos[4];
		uint8_t ok = 0;
		for (int i = 0; i < 4; ++i) pos[i] = vo_get_f32(data + 4 * i);
		if (g_voAcceptTeleport && !s_tpBusy && !s_tpPending && vo_pos_ok(pos) && pos[3] > -10.0f && pos[3] < 10.0f) {
			for (int i = 0; i < 3; ++i) s_tp[i] = pos[i];
			s_tpPending = 1;
			ok = 1;
		}
		note2(kPrefix, who, ok ? " brought you over" : " asked you over (requests off)");
		event_push(VO_EV_SUMMON_REPLY, &ok, 1);
	} else if (type == VO_EV_WAYPOINT && len == 12) {
		waypoint_receive(data);
	} else if (type == VO_EV_WAYPOINT_ASK && !len) {
		s_waypoint.resend = 1;
	} else if (type == VO_EV_SUMMON_REPLY && len == 1) {
		note2(kPrefix, who, data[0] == 1 ? " is coming" : " did not come (busy or requests off)");
	}
	/* Every other v0.6 event is confirmed and ignored. */
}

static void frame_in(const uint8_t* in, uint32_t len)
{
	uint32_t boot;
	uint16_t first;
	const uint8_t *rec, *events;
	VoState st;
	int count = vo_frame_parse(in, len, &boot, &first, &rec, &events);
	if (count < 0 || !vo_record_parse(rec, &st) || !(st.flags & VO_FLAG_VALID) || !st.boot || st.boot != boot) {
		++g_voBadFrames;
		return;
	}
	if (st.boot != s_peerBoot) {
		if (s_peerBoot) peer_gone(" left the session");
		s_peerBoot = st.boot;
		s_peerPosValid = s_tpPending = 0;
		s_peerRecords = 0;
		s_peerEvent = (uint16_t)(first - 1);
	} else if ((int32_t)(st.seq - s_peerSeq) <= 0) {
		return;   /* repeated or older record: v0.6 "iVar31 < 1" */
	}
	s_peerSeq = st.seq;
	s_peerFps = st.fps;
	s_peerVersion = st.version;
	s_peerClock = st.clock;
	s_peerClockAt = s_tick;
	s_peerAt = s_tick;
	++g_voRecvFrames;
	if (s_peerRecords < 8) ++s_peerRecords;
	s_peerPosValid = !(st.flags & VO_FLAG_NO_PED) && vo_pos_ok(st.pos);
	if (s_peerPosValid)
		for (int i = 0; i < 3; ++i) { g_voPeerPos[i] = st.pos[i]; g_voPeerVel[i] = st.vel[i]; }
	/* v0.6: the confirmation counts only when it names our boot id and lies inside what we sent. */
	if (st.ack >> 16 == (s_boot & 0xffff)) {
		uint16_t ack = (uint16_t)st.ack;
		if ((int16_t)(ack - s_evTail) > 0 && (int16_t)(s_evHead - ack) >= 0) s_evTail = ack;
	}
	/* v0.6: round trip = now - echoed clock - hold * 16 microseconds (flag 8). */
	if (st.flags & VO_FLAG_ECHO) {
		uint32_t us = s_tick * VO_FRAME_USEC - st.echo - (uint32_t)st.hold * 16;
		if (us < 10000000u) g_voPeerRtt = (int32_t)(us / 1000);
	}
	if (!g_voPeerHere && s_peerRecords >= 2) {   /* v0.6: "if (DAT_00262cb8 < 2) goto ..." before "peer here" */
		g_voPeerHere = 1;
		g_voState = VO_PLAYING;
		if (!vo_net_peer_nick(g_voPeerNick)) g_voPeerNick[0] = 0;
		note2(kPrefix, nick_or_player(g_voPeerNick), " joined the session");
	}
	if (!g_voPeerHere) return;
	/* v0.6: events are taken strictly in order; a jump means the partner dropped some ("events %d..%d lost"). */
	if ((int16_t)(s_peerEvent - first) < -1) s_peerEvent = (uint16_t)(first - 1);
	for (int round = 0; round < VO_FRAME_EVENTS; ++round) {
		const uint8_t* hit = 0;
		for (int i = 0; i < count && !hit; ++i) {
			const uint8_t* ev = events + i * VO_EV_SIZE;
			if (vo_event_seq(ev) == (uint16_t)(s_peerEvent + 1) && vo_event_ok(boot, ev)) hit = ev;
		}
		if (!hit) break;
		++s_peerEvent;
		event_handle(hit);
	}
}

/* 0x184e49.c and 0x188c7a.c: FNV-1a, fold to the 16-bit version field. */
static uint16_t version_key(const char* label, uint32_t len)
{
	uint32_t h = vo_fnv(VO_FNV_SEED, (const uint8_t*)label, len);
	return (uint16_t)(h ^ (h >> 16));
}

static uint8_t local_fps(void)
{
	uint64_t out[4] = {0};
	fx_native(VO_NATIVE_FRAME_SECONDS, 0, 0, out);
	union { uint32_t bits; float seconds; } dt = {.bits = (uint32_t)out[0]};
	/* v0.6 leonida06-menu.elf .rodata 0xd3650/0xd3aa4/0xd3960: 1, .001, 255. */
	if (!(dt.seconds > 0.001f && dt.seconds < 1.0f)) return 0;
	float fps = 1.0f / dt.seconds;
	return fps >= 255.0f ? 255 : (uint8_t)fps;
}

static void frame_out(void)
{
	static uint8_t rec[VO_REC_SIZE], frame[VO_FRAME_MAX], events[VO_FRAME_EVENTS * VO_EV_SIZE];
	VoState st;
	FxEntity me;
	FxVec3 pos;
	uint32_t count = 0, now = s_tick * VO_FRAME_USEC;
	st.boot = s_boot;
	st.seq = ++s_seq;
	st.clock = now;
	st.echo = 0;
	st.hold = 0;
	st.flags = VO_FLAG_VALID;
	st.ack = (uint32_t)s_peerEvent | s_peerBoot << 16;
	st.heading = 0.0f;
	for (int i = 0; i < 3; ++i) st.pos[i] = st.vel[i] = 0.0f;
	if (fx_player(&me) && fx_coords(me, &pos)) {
		uint64_t args[3] = {me.slot[0], me.slot[1], 0}, out[4] = {0, 0, 0, 0};
		FxVec3 v;
		fx_native(VO_NATIVE_SPEED_VECTOR, args, 3, out);
		v = fx_vec3(out);
		st.pos[0] = pos.x; st.pos[1] = pos.y; st.pos[2] = pos.z;
		st.vel[0] = v.x; st.vel[1] = v.y; st.vel[2] = v.z;
	} else {
		st.flags |= VO_FLAG_NO_PED;   /* v0.6 FUN_00188c7a: "if (param_2 == 0) { uVar54 = 4; ..." */
	}
	if (s_peerRecords) {
		uint32_t held = (s_tick - s_peerClockAt) * VO_FRAME_USEC;
		if (held + 0xf < 0x10000f) {   /* v0.6: "if (uVar58 + 0xf < 0x10000f)" */
			st.flags |= VO_FLAG_ECHO;
			st.echo = s_peerClock;
			st.hold = (uint16_t)(held / 16);
		}
	}
	waypoint_send();
	st.waypoint = s_waypoint.revision;
	st.version = version_key(kVoVersion, sizeof kVoVersion - 1);
	if (st.seq == 1 || !(s_tick & 7)) s_localFps = local_fps();
	st.fps = s_localFps;
	vo_record_build(rec, &st);
	while (count < VO_FRAME_EVENTS && (uint16_t)(s_evTail + 1 + count) != (uint16_t)(s_evHead + 1)) {
		const uint8_t* ev = s_ring[(uint16_t)(s_evTail + 1 + count) & (VO_RING - 1)];
		for (int i = 0; i < VO_EV_SIZE; ++i) events[count * VO_EV_SIZE + i] = ev[i];
		++count;
	}
	if (vo_net_send(frame, vo_frame_build(frame, s_boot, (uint16_t)(s_evTail + 1), s_evHead, rec, events, count)))
		++g_voSentFrames;
}

static void texts_fill(void);

/* The row renderer caches texts per menu revision (gfx_tick.c, g_rev), so a change of any status text is
 * published as a counter; v0.6 does the same in FUN_00184cb7 ("DAT_0021a3c4 = DAT_0021a3c4 + 1"). */
static void texts(void)
{
	static uint32_t last;
	uint32_t h = VO_FNV_SEED;
	texts_fill();
	h = vo_fnv(h, (const uint8_t*)g_voTextStatus, sizeof g_voTextStatus);
	h = vo_fnv(h, (const uint8_t*)g_voTextNick, sizeof g_voTextNick);
	h = vo_fnv(h, (const uint8_t*)g_voTextHost, sizeof g_voTextHost);
	h = vo_fnv(h, (const uint8_t*)g_voTextId, sizeof g_voTextId);
	h = vo_fnv(h, (const uint8_t*)g_voTextName, sizeof g_voTextName);
	h = vo_fnv(h, (const uint8_t*)g_voTextPlayer, sizeof g_voTextPlayer);
	h = vo_fnv(h, (const uint8_t*)g_voTextPartner, sizeof g_voTextPartner);
	h = vo_fnv(h, (const uint8_t*)g_voTextPartnerInfo, sizeof g_voTextPartnerInfo);
	if (h != last) { last = h; ++g_voTextRev; }
}

static void texts_fill(void)
{
	char* d;
	const char* me = nick_or_player(s_nick);
	const char* peer = nick_or_player(g_voPeerNick);
	const char* end = g_voTextStatus + sizeof g_voTextStatus - 1;
	int open = g_voState == VO_WAITING || g_voState == VO_PLAYING;
	char* info = g_voTextPartnerInfo;
	const char* info_end = info + sizeof g_voTextPartnerInfo - 1;
	if (!open || !g_voPeerHere) put(info, info_end, "-");
	else {
		d = s_peerFps ? put_u32(info, info_end, s_peerFps) : put(info, info_end, "?");
		d = put(d, info_end, " fps, ");
		if (s_peerVersion == version_key(kVoVersion, sizeof kVoVersion - 1)) put(d, info_end, kVoVersion);
		else if (s_peerVersion == version_key("v0.6", 4)) put(d, info_end, "v0.6 (different)");
		else put(d, info_end, s_peerVersion ? "unknown version (different)" : "unknown version");
	}
	switch (g_voState) {
	case VO_OFFLINE: put(g_voTextStatus, end, "Offline"); break;
	case VO_OPENING: put(g_voTextStatus, end, s_host ? "Contacting server..." : "Joining..."); break;
	case VO_WAITING:
		d = put(g_voTextStatus, end, "Waiting for players (");
		d = put_u32(d, end, 1);
		put(d, end, "/2)");
		break;
	case VO_PLAYING:
		d = put(g_voTextStatus, end, "Playing with ");
		d = put(d, end, peer);
		if (g_voPeerRtt >= 0 && g_voPeerRtt < 10000) {
			d = put(d, end, ", ");
			d = put_u32(d, end, (uint32_t)g_voPeerRtt);
			put(d, end, " ms");
		}
		break;
	default: break;   /* VO_FAILED keeps the error text */
	}
	put(g_voTextNick, g_voTextNick + 63, s_nick[0] ? s_nick : "-");
	if (!open) {
		put(g_voTextHost, g_voTextHost + 63, "-");
		put(g_voTextId, g_voTextId + 63, "-");
		put(g_voTextName, g_voTextName + 63, "-");
		put(g_voTextPlayer[0], g_voTextPlayer[0] + 63, "-");
		put(g_voTextPlayer[1], g_voTextPlayer[1] + 63, "-");
		put(g_voTextPartner, g_voTextPartner + 47, "off");
		return;
	}
	put_u32(g_voTextId, g_voTextId + 63, g_voSessionId);
	put(g_voTextName, g_voTextName + 63, s_name[0] ? s_name : "(a friend's session)");
	/* Host first, like the v0.6 roster order; "(you)" marks this console. */
	d = put(g_voTextHost, g_voTextHost + 63, s_host ? me : g_voPeerHere ? peer : "-");
	if (s_host) put(d, g_voTextHost + 63, " (you)");
	for (int i = 0; i < 2; ++i) {
		int mine = (i == 0) == (s_host != 0);
		char* t = g_voTextPlayer[i];
		if (!mine && !g_voPeerHere) { put(t, t + 63, "-"); continue; }
		d = put(t, t + 63, mine ? me : peer);
		if (mine) put(d, t + 63, " (you)");
		else if (g_voPeerRtt >= 0 && g_voPeerRtt < 10000) {
			d = put(d, t + 63, ", ");
			d = put_u32(d, t + 63, (uint32_t)g_voPeerRtt);
			put(d, t + 63, " ms");
		}
	}
	if (!g_voPeerHere) put(g_voTextPartner, g_voTextPartner + 47, "searching...");
	else {
		d = put(g_voTextPartner, g_voTextPartner + 47, peer);
		if (g_voPeerRtt >= 0 && g_voPeerRtt < 10000) {
			d = put(d, g_voTextPartner + 47, ", ");
			d = put_u32(d, g_voTextPartner + 47, (uint32_t)g_voPeerRtt);
			put(d, g_voTextPartner + 47, " ms");
		}
	}
}

/* Keyboard dialogs, v0.6 FUN_0013b821: kind 1 nickname, 4 session name then 2 password, 5 session id then 3
 * password, 6 chat message. */
static const char* kb_title(uint8_t kind)
{
	switch (kind) {
	case 1: return "ViceOnline nickname";
	case 2: return "Session password";
	case 3: return "Password";
	case 4: return "Session name";
	case 5: return "Session ID";
#ifdef OL_VO_RELAY
	case 7: return "Relay IPv4:port";
#endif
	default: return "Message";
	}
}

static int kb_open(uint8_t kind)
{
#ifdef OL_VO_RELAY
	const char* initial = kind == 7 ? g_voRelayEndpoint : 0;
#else
	const char* initial = 0;
#endif
	if (s_kb || s_kbNext || s_kbBlocked || !ol_osk_open(kb_title(kind), initial)) return 0;
	s_kb = kind;
	return 1;
}

static void kb_done(uint8_t kind, const char* text)
{
	switch (kind) {
	case 1:
		if (viceonline_set_nick(text)) fx_sound_ok(); else fx_sound_fail();
		break;
	case 4:
		for (int i = 0; i < 24; ++i) s_name[i] = 0;
		for (int i = 0; text[i] && i < 23; ++i) s_name[i] = text[i];
		s_kbNext = 2;
		s_kbWait = 0;
		break;
	case 5: {
		/* v0.6: digits and spaces only, 1..0xffffffff, else "ViceOnline: the session ID is a number" */
		uint64_t id = 0;
		for (int i = 0; text[i] && id <= 0xffffffffu; ++i) {
			if (text[i] >= '0' && text[i] <= '9') id = id * 10 + (uint64_t)(text[i] - '0');
			else if (text[i] != ' ') id = UINT64_C(0x10000000000);
		}
		if (id - 1 < 0xffffffffu) { s_kbId = (uint32_t)id; s_kbNext = 3; s_kbWait = 0; }
		else { fx_sound_fail(); note2("ViceOnline: the session ID is a number", "", ""); }
		break;
	}
	case 2: {
		char name[24];
		for (int i = 0; i < 24; ++i) name[i] = s_name[i];
		if (!viceonline_create(name, text)) fx_sound_fail();
		break;
	}
	case 3:
		if (!viceonline_join(s_kbId, text)) fx_sound_fail();
		break;
#ifdef OL_VO_RELAY
	case 7:
		if (vo_net_set_endpoint(text)) { ++g_voTextRev; fx_sound_ok(); }
		else { note2("ViceOnline: enter a valid IPv4:port", "", ""); fx_sound_fail(); }
		break;
#endif
	default:
		if (!viceonline_chat(text)) fx_sound_fail();
		break;
	}
}

static void kb_tick(void)
{
	static char text[160];
	if (s_kb) {
		int r = ol_osk_poll(text, sizeof text);
		if (!r) return;
		uint8_t kind = s_kb;
		s_kb = 0;
		if (r == 1) kb_done(kind, text);
		else if (r == 2 && kind == 2) kb_done(kind, "");   /* empty password: the v0.6 message */
		else fx_sound_fail();
		if (kind == 2 || kind == 3) clear_secret(text, sizeof text);
	} else if (s_kbNext) {
		/* v0.6 keeps trying to open the password dialog for 0x96 frames after the first one closed. */
		if (!s_kbBlocked && ol_osk_open(kb_title(s_kbNext), 0)) { s_kb = s_kbNext; s_kbNext = 0; }
		else if (++s_kbWait > 0x96) { s_kbNext = 0; fx_sound_fail(); }
	}
}

static const ViceOnlinePageRow* vo_page(int32_t page)
{
	for (unsigned i = 0; i < sizeof kViceOnlinePages / sizeof kViceOnlinePages[0]; ++i)
		if (kViceOnlinePages[i].page == page) return &kViceOnlinePages[i];
	return 0;
}

int viceonline_menu_page(int32_t page) { return vo_page(page) != 0; }
#ifdef OL_VO_RELAY
static const MenuItem relay_rows[] = {
	{.type = 5, .label = "Relay address", .text = g_voRelayEndpoint},
	{.type = 0, .action = 57, .arg = 107, .label = "Change relay address"},
};
#define RELAY_ROWS ((int32_t)(sizeof relay_rows / sizeof relay_rows[0]))
#endif
int32_t viceonline_menu_count(int32_t page)
{
	const ViceOnlinePageRow* p = vo_page(page);
#ifdef OL_VO_RELAY
	if (p && page == OL_VICEONLINE_OPTIONS_PAGE) return p->count + RELAY_ROWS;
#endif
	return p ? p->count : 0;
}

int viceonline_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
	const ViceOnlinePageRow* p = vo_page(page);
	(void)label;
	if (!p || row < 0) return 0;
#ifdef OL_VO_RELAY
	if (page == OL_VICEONLINE_OPTIONS_PAGE && row >= p->count && row - p->count < RELAY_ROWS) {
		*item = relay_rows[row - p->count];
		return 1;
	}
#endif
	if (row >= p->count) return 0;
	*item = p->items[row];
#ifdef OL_VO_RELAY
	if (page == OL_VICEONLINE_PAGE && row == p->count - 1) item->text = "visible to the LAN relay";
#endif
	return 1;
}

const char* viceonline_menu_title(int32_t page)
{
	const ViceOnlinePageRow* p = vo_page(page);
	return p ? p->title : "ViceOnline Menu";
}

/* v0.6 dispatcher FUN_001ab7a9 case 57 (jump table entry 56 -> 0xabdbf): "mov eax,[rbx+4]; mov [0x162b78],eax",
 * the pending word FUN_0013b821 reads as DAT_00262b78: 1 teleport to partner, 2 summon, 3 type a name, 4 console
 * name, 100 nickname, 101 create, 103 leave, 105 join, 106 message. */
static int command_known(int32_t page, uint8_t action, int32_t arg)
{
	if (action != 57) return 0;
#ifdef OL_VO_RELAY
	if (page == OL_VICEONLINE_OPTIONS_PAGE && arg == 107) return 1;
#endif
	if (page == OL_VICEONLINE_OPTIONS_PAGE) return arg == 1 || arg == 2;
	return page == OL_VICEONLINE_PAGE && (arg == 4 || arg == 100 || arg == 101 || arg == 103 || arg == 105 || arg == 106);
}

int viceonline_menu_enqueue(int32_t page, uint8_t action, int32_t arg)
{
	uint32_t empty = 0;
	return command_known(page, action, arg) &&
	       __atomic_compare_exchange_n(&s_padArg, &empty, (uint32_t)arg, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

void viceonline_set_teleport_busy(int busy) { s_tpBusy = busy != 0; }
void viceonline_set_osk_blocked(int blocked) { s_kbBlocked = blocked != 0; }
int viceonline_osk_busy(void) { return s_kb || s_kbNext; } /* script tick only */

bool viceonline_menu_action(int32_t page, uint8_t action, int32_t arg)
{
	if (!command_known(page, action, arg)) return false;
	(void)viceonline_effects_action(page, action, arg);
	return true;
}

int viceonline_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	if (!command_known(page, action, arg)) return 0;
	switch (arg) {
	case 1:   /* v0.6 goes 1.5 m behind the ghost; this port only queues the peer's last valid position. */
		if (!g_voPeerHere || !s_peerPosValid || s_tpBusy || s_tpPending) {
			note2(g_voPeerHere ? "ViceOnline: teleport unavailable" : "ViceOnline: no player connected", "", "");
			break;
		}
		for (int i = 0; i < 3; ++i) s_tp[i] = g_voPeerPos[i];
		s_tpPending = 1;
		fx_sound_ok();
		return 1;
	case 2: { /* v0.6 FUN_0013b821: FUN_001843a2(0x720,local_1a8,0x10) with x, y, z, heading. */
		FxEntity me;
		FxVec3 pos;
		uint8_t data[16];
		if (!g_voPeerHere) { note2("ViceOnline: no player connected", "", ""); break; }
		if (!fx_player(&me) || !fx_coords(me, &pos)) break;
		const float xyz[3] = {pos.x, pos.y, pos.z};
		if (!vo_pos_ok(xyz)) break;
		vo_put_f32(data, pos.x);
		vo_put_f32(data + 4, pos.y);
		vo_put_f32(data + 8, pos.z);
		vo_put_f32(data + 12, 0.0f);
		if (!event_push(VO_EV_SUMMON, data, 16)) break;
		fx_sound_ok();
		return 1;
	}
	case 4: { /* Explicit local command only. Do not probe a running session or clear a typed nickname on failure. */
		if ((g_voState == VO_OFFLINE || g_voState == VO_FAILED) && !viceonline_osk_busy()) {
			uintptr_t ped = fx_read64(GAME_LOCAL_PED_POINTER);
			LrConsole c;
			lr_console_command4(&c, s_tick);
			if (ped >= 0x10000 && ped < 0x800000000000ull && !(ped & 7) &&
			    lr_console_probe(&c, s_tick, ped) && fx_read64(GAME_LOCAL_PED_POINTER) == ped &&
			    viceonline_set_nick(lr_console_name_effective(&c))) {
				fx_sound_ok();
				return 1;
			}
		}
		note2("ViceOnline: console name unavailable", "", "");
		break;
	}
	case 100: if (kb_open(1)) return 1; break;
	case 101:
		if ((g_voState == VO_OFFLINE || g_voState == VO_FAILED) && kb_open(4)) return 1;
		break;
	case 103:
		if (g_voState == VO_OFFLINE) break;
		viceonline_leave();
		fx_sound_ok();
		return 1;
	case 105:
		if ((g_voState == VO_OFFLINE || g_voState == VO_FAILED) && kb_open(5)) return 1;
		break;
#ifdef OL_VO_RELAY
	case 107:
		if ((g_voState == VO_OFFLINE || g_voState == VO_FAILED) && kb_open(7)) return 1;
		break;
#endif
	case 106:
		if (!g_voPeerHere) note2("ViceOnline: no player connected", "", "");
		else if (kb_open(6)) return 1;
		break;
	}
	fx_sound_fail();
	return 0;
}

void viceonline_menu_tick(void)
{
	uint32_t arg = __atomic_exchange_n(&s_padArg, 0, __ATOMIC_ACQUIRE);
	int options = arg <= 2;
#ifdef OL_VO_RELAY
	options |= arg == 107;
#endif
	if (arg) (void)viceonline_menu_action(options ? OL_VICEONLINE_OPTIONS_PAGE : OL_VICEONLINE_PAGE, 57, (int32_t)arg);
	viceonline_effects_tick();
#ifdef OL_VO_RELAY
	vo_net_tick();
#endif
}

/* Request box of the MCP tool vo_session: filled on the RPC thread, run by the script tick, because create, join,
   leave and chat change session state that belongs to the tick. kind: 1 create, 2 join, 3 leave, 4 chat. */
static struct { volatile uint32_t kind; uint32_t id; char name[24]; char text[96]; } s_mcp;
static volatile int32_t s_mcpLast;   /* result of the last handled request: 1 done, -1 refused */

static void copy_plain(char *dst, unsigned cap, const char *src)
{
	unsigned i;
	for (i = 0; i + 1 < cap && src && src[i]; ++i) dst[i] = src[i];
	dst[i] = 0;
}

int viceonline_mcp_request(uint32_t kind, uint32_t id, const char *a, const char *b)
{
	if (__atomic_load_n(&s_mcp.kind, __ATOMIC_ACQUIRE)) return 0;   /* one request at a time */
	copy_plain(s_mcp.name, sizeof s_mcp.name, a);
	copy_plain(s_mcp.text, sizeof s_mcp.text, b);
	s_mcp.id = id;
	__atomic_store_n(&s_mcp.kind, kind, __ATOMIC_RELEASE);
	return 1;
}

int viceonline_mcp_result(void) { return s_mcpLast; }

static void mcp_tick(void)
{
	uint32_t k = __atomic_exchange_n(&s_mcp.kind, 0, __ATOMIC_ACQ_REL);
	int r;
	if (!k) return;
	if (k == 1) r = viceonline_create(s_mcp.name, s_mcp.text);
	else if (k == 2) r = viceonline_join(s_mcp.id, s_mcp.text);
	else if (k == 3) { viceonline_leave(); r = 1; }
	else r = viceonline_chat(s_mcp.text);
	s_mcpLast = r ? 1 : -1;
	clear_secret(s_mcp.name, sizeof s_mcp.name);
	clear_secret(s_mcp.text, sizeof s_mcp.text);
}

void viceonline_effects_tick(void)
{
	static uint8_t in[VO_FRAME_MAX + 16];
	++s_tick;
	kb_tick();
	mcp_tick();
	if (g_voState == VO_OPENING) {
		VoNetConfig cfg = {s_cfgMode, s_cfgId, s_name, s_password, nick_or_player(s_nick)};
		int r = vo_net_open(&cfg);
		if (r < 0) session_end(-r);
		else if (r > 0) {
			clear_secret(s_password, sizeof s_password);
			/* Boot id: v0.6 mixes the frame counter and the clock and never uses 0 ("uVar61 + (uVar61 == 0)"). */
			s_boot = vo_fnv(vo_fnv(VO_FNV_SEED, (const uint8_t*)&s_tick, 4), (const uint8_t*)cfg.nick, 1) ^ (s_host ? 0x5a5a : 0);
			s_boot = s_boot * 0x9e3779b1u ^ cfg.session_id;
			if (!(s_boot & 0xffff)) s_boot |= 1;
			g_voSessionId = cfg.session_id;
			g_voState = VO_WAITING;
			note2(kPrefix, s_host ? "session created" : "you joined the session", "");
		}
	}
	if (g_voState == VO_WAITING || g_voState == VO_PLAYING) {
		for (int i = 0; i < 8; ++i) {
			int n = vo_net_recv(in, sizeof in);
			if (n < 0) { session_end(-n); break; }
			if (!n) break;
			frame_in(in, (uint32_t)n);
		}
	}
	if (g_voState == VO_WAITING || g_voState == VO_PLAYING) {
		if (g_voPeerHere && s_tick - s_peerAt > VO_SILENT_TICKS) peer_gone(" left the session");
		frame_out();
		if (g_voPeerHere && s_peerPosValid && g_voMapBlip) blip_update(g_voPeerPos);
		else blip_remove();
		g_voTagOn = 0;
		if (g_voPeerHere && s_peerPosValid && g_voNameTag) {
			FxEntity me;
			FxVec3 pos;
			if (fx_player(&me) && fx_coords(me, &pos)) {
				float dx = g_voPeerPos[0] - pos.x, dy = g_voPeerPos[1] - pos.y, dz = g_voPeerPos[2] - pos.z;
				if (dx * dx + dy * dy + dz * dz < VO_TAG_RANGE * VO_TAG_RANGE) {
					g_voTagOn = 1;
					for (int i = 0; i < 3; ++i) g_voTagPos[i] = g_voPeerPos[i];
				}
			}
		}
	}
	texts();
}
