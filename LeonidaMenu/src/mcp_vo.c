#include "mcp_json.h"
#include "vo_bridge.h"
#include "viceonline_menu.h"

#define OK  ",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\""
#define ERR ",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\""
#define END "\"}]}}"

static int uint_text(char **p, char *end, uint32_t n)
{
    char digits[10], *q = digits + sizeof digits;
    do { *--q = (char)('0' + n % 10); n /= 10; } while (n);
    return addn(p, end, q, digits + sizeof digits);
}

/* Plain-text copy of a JSON string slice: printable ASCII without escapes only, so a password or chat line is never
   reinterpreted. Returns the length, or -1 on any other byte or when it does not fit. */
static int plain(Slice v, char *dst, unsigned cap)
{
	unsigned n = 0;
	if (!v.s || !v.e || v.e - v.s < 2) return -1;
	for (const char *q = v.s + 1; q + 1 < v.e; ++q) {
		if ((unsigned char)*q < 32 || (unsigned char)*q > 126 || *q == '\\' || n + 1 >= cap) return -1;
		dst[n++] = *q;
	}
	dst[n] = 0;
	return (int)n;
}

static int same(const char *a, const char *b)
{
	while (*a && *a == *b) { ++a; ++b; }
	return !*a && !*b;
}

static void wipe(char *s, unsigned n) { for (unsigned i = 0; i < n; ++i) s[i] = 0; }

static int put(char **p, char *end, int ok, const char *a, const char *b, const char *c)
{
	return add(p, end, ok ? OK : ERR) && add(p, end, a) && (!b || add(p, end, b)) && (!c || add(p, end, c)) && add(p, end, END);
}

/* vo_status {} and vo_session {"op": create|join|leave|chat, "name", "password", "id", "text"}. */
int ol_mcp_vo(Slice name, Slice args, char **out, char *end)
{
	char *p = *out;
	int empty = 1;
	if (args.s) {
		Reader r = {args.s, args.e};
		empty = eat(&r, '{') && eat(&r, '}');
		ws(&r);
		empty = empty && r.p == r.end;
	}
	if (eq(name, "vo_session")) {
		Slice op = field(args, "op"), nm = field(args, "name"), pw = field(args, "password"), tx = field(args, "text"), ids = field(args, "id");
		char name_[24], text[96], opn[8];
		double id = 0;
		uint32_t kind = 0;
		int queued;
		wipe(name_, sizeof name_); wipe(text, sizeof text); wipe(opn, sizeof opn);
		if (plain(op, opn, sizeof opn) < 0) { if (!put(&p, end, 0, "vo_session needs op: create, join, leave or chat", 0, 0)) return 0; }
		else {
			if (same(opn, "create") && plain(nm, name_, sizeof name_) > 0 && plain(pw, text, sizeof text) > 0) kind = VO_MCP_CREATE;
			else if (same(opn, "join") && num(ids, &id) && id >= 1 && id <= 4294967295.0 && plain(pw, text, sizeof text) > 0) kind = VO_MCP_JOIN;
			else if (same(opn, "leave")) kind = VO_MCP_LEAVE;
			else if (same(opn, "chat") && plain(tx, text, sizeof text) > 0) kind = VO_MCP_CHAT;
			if (!kind) { if (!put(&p, end, 0, "create needs name and password, join needs id and password, chat needs text", 0, 0)) { wipe(text, sizeof text); return 0; } }
			else {
				queued = viceonline_mcp_request(kind, (uint32_t)id, name_, text);
				if (!add(&p, end, OK "queued=") || !add(&p, end, queued ? "1" : "0") || !add(&p, end, " op=") ||
				    !add(&p, end, opn) || !add(&p, end, END)) { wipe(text, sizeof text); return 0; }
			}
		}
		wipe(text, sizeof text); wipe(name_, sizeof name_);
		*out = p;
		return 1;
	}
	if (!empty) { if (!put(&p, end, 0, "vo_status takes no arguments", 0, 0)) return 0; }
	else {
		const VoBridgeResp *s = vo_net_status();
		static const char *const states[] = {"idle", "opening", "open", "error"};
		int last = viceonline_mcp_result();
		if (!add(&p, end, OK "state=") || !add(&p, end, states[s->state <= VO_LINK_ERROR ? s->state : VO_LINK_ERROR]) ||
		    !add(&p, end, " session_id=") || !uint_text(&p, end, s->session_id) ||
		    !add(&p, end, " roster_count=") || !uint_text(&p, end, s->roster_count) ||
		    !add(&p, end, " error=") || !uint_text(&p, end, s->error) ||
		    !add(&p, end, " last=") || !add(&p, end, last < 0 ? "-1" : last > 0 ? "1" : "0") || !add(&p, end, END)) return 0;
	}
	*out = p;
	return 1;
}
