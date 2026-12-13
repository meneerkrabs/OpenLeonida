/* ViceOnline wire formats of Leonida v0.6 (see vo_wire.h). Freestanding: loops only. */
#include "vo_wire.h"

static void put16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t* p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }
static uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t* p) { return (uint32_t)get16(p) | (uint32_t)get16(p + 2) << 16; }

void vo_put_f32(uint8_t* p, float v) { union { float f; uint32_t u; } b = { .f = v }; put32(p, b.u); }
float vo_get_f32(const uint8_t* p) { union { float f; uint32_t u; } b = { .u = get32(p) }; return b.f; }

/* v0.6 FUN_00184999: "param_1 = (param_1 ^ *(byte *)(param_2 + lVar1)) * 0x1000193". */
uint32_t vo_fnv(uint32_t h, const uint8_t* p, uint32_t n)
{
	for (uint32_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x1000193u;
	return h;
}

/* v0.6 FUN_00188c7a: "_DAT_0026e70c = 0; _DAT_0026e70c = FUN_00184999(0x811c9dc5,&DAT_0026e6f0,0x178)": FNV-1a
 * over the whole record with the checksum field (+0x1c) as four zero bytes. The loader checks it the same way
 * (ol_rx_frame 0x33905..0x33abb, ol_fnv_ok). */
static uint32_t record_sum(const uint8_t* rec)
{
	static const uint8_t zero[4];
	uint32_t h = vo_fnv(VO_FNV_SEED, rec, 0x1c);
	h = vo_fnv(h, zero, 4);
	return vo_fnv(h, rec + 0x20, VO_REC_SIZE - 0x20);
}

void vo_record_build(uint8_t* rec, const VoState* s)
{
	for (uint32_t i = 0; i < VO_REC_SIZE; ++i) rec[i] = 0;
	put32(rec + 0x00, VO_LAYOUT);
	put32(rec + 0x04, s->boot);
	put32(rec + 0x08, s->seq);
	put32(rec + 0x0c, s->clock);
	put32(rec + 0x10, s->echo);
	put16(rec + 0x14, s->hold);
	put16(rec + 0x16, s->flags);
	put32(rec + 0x18, s->ack);
	vo_put_f32(rec + 0x20, s->pos[0]);
	vo_put_f32(rec + 0x24, s->pos[1]);
	vo_put_f32(rec + 0x28, s->pos[2]);
	vo_put_f32(rec + 0x2c, s->vel[0]);
	vo_put_f32(rec + 0x30, s->vel[1]);
	vo_put_f32(rec + 0x34, s->vel[2]);
	vo_put_f32(rec + 0x38, s->heading);
	put16(rec + 0x142, s->version);
	rec[0x144] = s->fps;
	put16(rec + 0x146, s->waypoint);
	put32(rec + 0x1c, record_sum(rec));
}

int vo_record_parse(const uint8_t* rec, VoState* s)
{
	/* v0.6 FUN_00175d31: "mp: peer layout %x, ours %x: ignored (both menus must be the same build)". */
	if (get32(rec) != VO_LAYOUT || get32(rec + 0x1c) != record_sum(rec)) return 0;
	s->boot = get32(rec + 0x04);
	s->seq = get32(rec + 0x08);
	s->clock = get32(rec + 0x0c);
	s->echo = get32(rec + 0x10);
	s->hold = get16(rec + 0x14);
	s->flags = get16(rec + 0x16);
	s->ack = get32(rec + 0x18);
	for (int i = 0; i < 3; ++i) {
		s->pos[i] = vo_get_f32(rec + 0x20 + 4 * i);
		s->vel[i] = vo_get_f32(rec + 0x2c + 4 * i);
	}
	s->heading = vo_get_f32(rec + 0x38);
	s->version = get16(rec + 0x142);
	s->fps = rec[0x144];
	s->waypoint = get16(rec + 0x146);
	return 1;
}

/* v0.6 FUN_00175d31 (ghost creation) and the summon handler: |x| and |y| below 20000, |z| below 5000
 * (DAT_001d3acc = 20000.0, DAT_001d39a4 = 5000.0; vector DAT_001d43a0 = 20000, 20000, 5000). NaN fails. */
int vo_pos_ok(const float* pos)
{
	return pos[0] > -20000.0f && pos[0] < 20000.0f && pos[1] > -20000.0f && pos[1] < 20000.0f &&
	       pos[2] > -5000.0f && pos[2] < 5000.0f;
}

/* v0.6 FUN_0018491a: FNV-1a over the sender's boot id (4 bytes), the first 6 bytes of the event and the payload,
 * folded to 16 bits ("uVar2 ^ uVar2 >> 0x10"). The loader repeats it at ol_tick 0x13afe..0x13b93. */
static uint16_t event_sum(uint32_t boot, const uint8_t* ev)
{
	uint8_t b[4];
	uint32_t n = ev[4] < VO_EV_DATA ? ev[4] : VO_EV_DATA, h;
	put32(b, boot);
	h = vo_fnv(VO_FNV_SEED, b, 4);
	h = vo_fnv(h, ev, 6);
	h = vo_fnv(h, ev + 8, n);
	return (uint16_t)(h ^ h >> 16);
}

void vo_event_build(uint8_t* ev, uint32_t boot, uint16_t seq, uint16_t type, const uint8_t* data, uint32_t len)
{
	if (len > VO_EV_DATA) len = VO_EV_DATA;
	for (uint32_t i = 0; i < VO_EV_SIZE; ++i) ev[i] = 0;
	put16(ev, seq);
	put16(ev + 2, type);
	ev[4] = (uint8_t)len;
	for (uint32_t i = 0; i < len; ++i) ev[8 + i] = data[i];
	put16(ev + 6, event_sum(boot, ev));
}

int vo_event_ok(uint32_t boot, const uint8_t* ev)
{
	return ev[4] <= VO_EV_DATA && get16(ev + 6) == event_sum(boot, ev);
}

/* v0.6 loader ol_tick 0x13cac..0x13cfc: u32 at +0, u16 at +4, u16 at +6, count byte at +8, record copied to +0x0c
 * (memcpy of 0x178), events from +0x184, sent as peer packet 0x44 with length 0x184 + count * 0x40. */
uint32_t vo_frame_build(uint8_t* out, uint32_t boot, uint16_t first, uint16_t newest, const uint8_t* rec,
                        const uint8_t* events, uint32_t count)
{
	if (count > VO_FRAME_EVENTS) count = VO_FRAME_EVENTS;
	put32(out, boot);
	put16(out + 4, first);
	put16(out + 6, newest);
	put32(out + 8, count);
	for (uint32_t i = 0; i < VO_REC_SIZE; ++i) out[VO_FRAME_HEAD + i] = rec[i];
	for (uint32_t i = 0; i < count * VO_EV_SIZE; ++i) out[VO_FRAME_MIN + i] = events[i];
	return VO_FRAME_MIN + count * VO_EV_SIZE;
}

/* v0.6 loader ol_rx_frame 0x338c4..0x338e7: count = (len - 0x184) >> 6 must equal the count byte. */
int vo_frame_parse(const uint8_t* in, uint32_t len, uint32_t* boot, uint16_t* first, const uint8_t** rec,
                   const uint8_t** events)
{
	uint32_t count;
	if (len < VO_FRAME_MIN || len > VO_FRAME_MAX || ((len - VO_FRAME_MIN) & (VO_EV_SIZE - 1))) return -1;
	count = (len - VO_FRAME_MIN) / VO_EV_SIZE;
	if (in[8] != count) return -1;
	*boot = get32(in);
	*first = get16(in + 4);
	*rec = in + VO_FRAME_HEAD;
	*events = in + VO_FRAME_MIN;
	return (int)count;
}
