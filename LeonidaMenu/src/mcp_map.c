#include "mcp_map.h"
#include "map_loader.h"

#define OK  ",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\""
#define ERR ",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\""
#define END "\"}]}}"

static int uint_text(char **p, char *end, unsigned n)
{
    char digits[10], *q = digits + sizeof digits;
    do { *--q = (char)('0' + n % 10); n /= 10; } while (n);
    return addn(p, end, q, digits + sizeof digits);
}

static int read_name(Slice args, char name[MAP_NAME_MAX + 1])
{
    if (!args.s) return 0;
    Reader r = {args.s, args.e};
    if (!eat(&r, '{')) return 0;
    ws(&r);
    Slice key = {r.p, 0};
    if (!string(&r)) return 0;
    key.e = r.p;
    if (!eq(key, "name") || !eat(&r, ':')) return 0;
    ws(&r);
    const char *s = r.p;
    if (!string(&r) || r.p - s - 2 > MAP_NAME_MAX) return 0;
    for (const char *p = s + 1; p < r.p - 1; ++p) name[p - s - 1] = *p;
    name[r.p - s - 2] = 0;
    if (!eat(&r, '}')) return 0; /* duplicate or additional arguments are not accepted */
    ws(&r);
    return r.p == r.end && map_name_valid(name); /* JSON escapes are not literal filename characters */
}

static int empty_args(Slice args)
{
    if (!args.s) return 1;
    Reader r = {args.s, args.e};
    if (!eat(&r, '{') || !eat(&r, '}')) return 0;
    ws(&r);
    return r.p == r.end;
}

int ol_mcp_map(Slice name, Slice args, char **out, char *end)
{
    char *p = *out;
    if (eq(name, "map_load")) {
        char filename[MAP_NAME_MAX + 1];
        if (!read_name(args, filename)) {
            if (!add(&p, end, ERR "invalid .xml basename" END)) return 0;
        } else {
            if (end - p < (long)(sizeof(ERR "queued=0" END) - 1)) return 0;
            if (map_load_begin(filename)) add(&p, end, OK "queued=1" END);
            else add(&p, end, ERR "queued=0" END);
        }
    } else if (eq(name, "map_status")) {
        if (!empty_args(args)) {
            if (!add(&p, end, ERR "map_status takes no arguments" END)) return 0;
        } else {
            const MapStatus *s = map_load_status();
            if (!add(&p, end, OK "state=") || !add(&p, end, map_state_name(s->state)) ||
                !add(&p, end, " total=") || !uint_text(&p, end, s->total) ||
                !add(&p, end, " placed=") || !uint_text(&p, end, s->placed) ||
                !add(&p, end, " skipped=") || !uint_text(&p, end, s->skipped) ||
                !add(&p, end, " failed=") || !uint_text(&p, end, s->failed) ||
                !add(&p, end, " error=") || !add(&p, end, s->error ? s->error : "none") ||
                !add(&p, end, END)) return 0;
        }
    } else return 0;
    *out = p;
    return 1;
}
