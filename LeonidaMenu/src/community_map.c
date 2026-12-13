#include "community_map.h"

typedef struct { const char *p, *end; } Span;
typedef struct { Span key, value; } Attr;
typedef struct {
    Span name;
    Attr attrs[3];
    unsigned nattrs;
    bool close, empty;
} Tag;

#define UNIT COMMUNITY_MAP_UNIT
#define SCALAR_CAP 129u
#define OK COMMUNITY_MAP_OK
#define BAD COMMUNITY_MAP_INVALID
#define FIELD COMMUNITY_MAP_UNSUPPORTED_FIELD
#define LIMIT COMMUNITY_MAP_LIMIT
#define TRY(expr) do { CommunityMapStatus status_ = (expr); if (status_ != OK) return status_; } while (0)

static bool ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static bool digit(char c) { return c >= '0' && c <= '9'; }
static bool alpha(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
static bool name_first(char c) { return alpha(c) || c == '_' || c == ':'; }
static bool name_next(char c) { return name_first(c) || digit(c) || c == '-' || c == '.'; }
static bool at(Span s, char c) { return s.p != s.end && *s.p == c; }

static bool take(Span *s, char c)
{
    if (!at(*s, c)) return false;
    ++s->p;
    return true;
}

static bool prefix(Span s, const char *lit)
{
    while (*lit) if (s.p == s.end || *s.p++ != *lit++) return false;
    return true;
}

static bool eat(Span *s, const char *lit)
{
    if (!prefix(*s, lit)) return false;
    while (*lit++) ++s->p;
    return true;
}

static bool equal(Span s, const char *lit)
{
    return eat(&s, lit) && s.p == s.end;
}

static bool same(Span a, Span b)
{
    while (a.p != a.end && b.p != b.end) if (*a.p++ != *b.p++) return false;
    return a.p == a.end && b.p == b.end;
}

static bool space(Span *s)
{
    const char *before = s->p;
    while (s->p != s->end && ws(*s->p)) ++s->p;
    return s->p != before;
}

static bool xml_char(uint32_t c)
{
    return c == 9 || c == 10 || c == 13 || (c >= 32 && c <= 0xD7FF) ||
           (c >= 0xE000 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0x10FFFF);
}

static bool valid_chars(Span s)
{
    while (s.p != s.end) {
        uint32_t c = (unsigned char)*s.p++;
        uint32_t min = 0;
        unsigned tail = 0;
        if (c >= 0xF0) { if (c > 0xF4) return false; c &= 7; tail = 3; min = 0x10000; }
        else if (c >= 0xE0) { c &= 15; tail = 2; min = 0x800; }
        else if (c >= 0xC0) { c &= 31; tail = 1; min = 0x80; }
        else if (c >= 0x80) return false;
        while (tail--) {
            if (s.p == s.end) return false;
            unsigned next = (unsigned char)*s.p++;
            if ((next & 0xC0) != 0x80) return false;
            c = (c << 6) | (next & 63);
        }
        if (c < min || !xml_char(c)) return false;
    }
    return true;
}

static int hex_digit(char c)
{
    if (digit(c)) return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool entity(Span *s, uint32_t *c)
{
    if (eat(s, "amp;")) *c = '&';
    else if (eat(s, "lt;")) *c = '<';
    else if (eat(s, "gt;")) *c = '>';
    else if (eat(s, "quot;")) *c = '"';
    else if (eat(s, "apos;")) *c = '\'';
    else if (take(s, '#')) {
        unsigned base = take(s, 'x') ? 16 : 10;
        const char *start = s->p;
        *c = 0;
        while (s->p != s->end && !at(*s, ';')) {
            int d = hex_digit(*s->p++);
            if (d < 0 || (unsigned)d >= base || *c > (0x10FFFFu - (unsigned)d) / base) return false;
            *c = *c * base + (unsigned)d;
        }
        return s->p != start && take(s, ';') && xml_char(*c);
    } else return false;
    return true;
}

/* Called only after the opening <!-- is consumed. */
static bool comment(Span *s)
{
    while (s->p != s->end) {
        if (eat(s, "--")) return take(s, '>');
        ++s->p;
    }
    return false;
}

static CommunityMapStatus misc(Span *s)
{
    do {
        space(s);
        if (!eat(s, "<!--")) return OK;
    } while (comment(s));
    return BAD;
}

static bool quoted(Span *s, Span *value)
{
    if (s->p == s->end || (*s->p != '"' && *s->p != '\'')) return false;
    char q = *s->p++;
    value->p = s->p;
    while (s->p != s->end && *s->p != q && *s->p != '<') ++s->p;
    value->end = s->p;
    return take(s, q);
}

static bool assignment(Span *s, Span *value)
{
    space(s);
    if (!take(s, '=')) return false;
    space(s);
    return quoted(s, value);
}

static bool utf8_encoding(Span value)
{
    const char *lit = "utf-8";
    while (value.p != value.end && *lit) {
        char c = *value.p++;
        if (c >= 'A' && c <= 'Z') c = (char)(c + 'a' - 'A');
        if (c != *lit++) return false;
    }
    return value.p == value.end && !*lit;
}

static bool declaration(Span *s)
{
    if (!eat(s, "<?xml")) return true;
    Span value;
    if (!space(s) || !eat(s, "version") || !assignment(s, &value) || !equal(value, "1.0")) return false;
    bool spaced = space(s);
    if (spaced && eat(s, "encoding")) {
        if (!assignment(s, &value) || !utf8_encoding(value)) return false;
        spaced = space(s);
    }
    if (spaced && eat(s, "standalone")) {
        if (!assignment(s, &value) || (!equal(value, "yes") && !equal(value, "no"))) return false;
        space(s);
    }
    return eat(s, "?>");
}

static bool xml_name(Span *s, Span *name)
{
    if (s->p == s->end || !name_first(*s->p)) return false;
    name->p = s->p++;
    while (s->p != s->end && name_next(*s->p)) ++s->p;
    name->end = s->p;
    return true;
}

static CommunityMapStatus read_tag(Span *s, Tag *t)
{
    if (!take(s, '<')) return BAD;
    t->close = take(s, '/');
    t->empty = false;
    t->nattrs = 0;
    if (!xml_name(s, &t->name)) return BAD;
    if (t->close) {
        space(s);
        return take(s, '>') ? OK : BAD;
    }
    for (;;) {
        bool spaced = space(s);
        if (take(s, '>')) return OK;
        if (eat(s, "/>")) { t->empty = true; return OK; }
        if (!spaced) return BAD;
        if (t->nattrs == sizeof(t->attrs) / sizeof(t->attrs[0])) return FIELD;
        Attr *a = &t->attrs[t->nattrs];
        if (!xml_name(s, &a->key) || !assignment(s, &a->value)) return BAD;
        for (unsigned i = 0; i < t->nattrs; ++i) if (same(t->attrs[i].key, a->key)) return BAD;
        ++t->nattrs;
    }
}

/* Input UTF-8 was already validated; re-encode numeric character references. */
static CommunityMapStatus text(Span *s, bool attr, char *out, size_t cap, size_t *len)
{
    size_t n = 0;
    while (s->p != s->end) {
        if (!attr && at(*s, '<')) {
            if (!eat(s, "<!--")) break;
            if (!comment(s)) return BAD;
            continue;
        }
        if (!attr && prefix(*s, "]]>")) return BAD;
        uint32_t c = (unsigned char)*s->p++;
        unsigned count = 1;
        char bytes[4];
        if (c == '&') {
            if (!entity(s, &c)) return BAD;
            if (c >= 0x10000) { bytes[0] = (char)(0xF0 | (c >> 18)); count = 4; }
            else if (c >= 0x800) { bytes[0] = (char)(0xE0 | (c >> 12)); count = 3; }
            else if (c >= 0x80) { bytes[0] = (char)(0xC0 | (c >> 6)); count = 2; }
            else bytes[0] = (char)c;
            for (unsigned i = 1; i < count; ++i) bytes[i] = (char)(0x80 | ((c >> (6 * (count - 1 - i))) & 63));
        } else {
            if (c == '\r') { take(s, '\n'); c = '\n'; }
            if (attr && (c == '\t' || c == '\n')) c = ' ';
            bytes[0] = (char)c;
        }
        if (count >= cap - n) return LIMIT;
        for (unsigned i = 0; i < count; ++i) out[n++] = bytes[i];
    }
    out[n] = '\0';
    *len = n;
    return OK;
}

static CommunityMapStatus scalar(Span *s, Tag *t, char *buf, size_t cap, Span *value)
{
    size_t len = 0;
    if (t->nattrs) return FIELD;
    if (t->empty) buf[0] = '\0';
    else {
        Tag close;
        TRY(text(s, false, buf, cap, &len));
        TRY(read_tag(s, &close));
        if (!close.close || !same(t->name, close.name)) return BAD;
    }
    *value = (Span){buf, buf + len};
    return OK;
}

static Span trim(Span s)
{
    space(&s);
    while (s.p != s.end && ws(s.end[-1])) --s.end;
    return s;
}

static bool unsigned_number(Span s, uint64_t *out)
{
    unsigned base = 10;
    if (eat(&s, "0x") || eat(&s, "0X")) base = 16;
    if (s.p == s.end) return false;
    uint64_t u = 0;
    while (s.p != s.end) {
        int d = hex_digit(*s.p++);
        if (d < 0 || (unsigned)d >= base || u > (UINT64_MAX - (unsigned)d) / base) return false;
        u = u * base + (unsigned)d;
    }
    *out = u;
    return true;
}

static bool signed_number(Span s, uint64_t *out, bool *negative)
{
    *negative = take(&s, '-');
    if (!*negative) take(&s, '+');
    if (!unsigned_number(s, out)) return false;
    if (!*out) *negative = false;
    return true;
}

/* Exact decimal math. Track the first/last nonzero mantissa digits; neither
 * leading zeros nor trailing zeros consume precision, even with exponents. */
static CommunityMapStatus fixed(Span s, int64_t lo, int64_t hi, int64_t *out)
{
    bool negative = take(&s, '-');
    if (!negative) take(&s, '+');
    const char *start = s.p, *first = NULL, *last = NULL;
    int frac = 0;
    bool dot = false, any = false;
    while (s.p != s.end) {
        char c = *s.p;
        if (digit(c)) {
            any = true;
            if (dot) ++frac;
            if (c != '0') { if (!first) first = s.p; last = s.p; }
        } else if (c == '.' && !dot) dot = true;
        else break;
        ++s.p;
    }
    if (!any) return BAD;
    const char *mantissa_end = s.p;
    int exp = 0;
    if (take(&s, 'e') || take(&s, 'E')) {
        bool minus = take(&s, '-');
        if (!minus) take(&s, '+');
        if (s.p == s.end || !digit(*s.p)) return BAD;
        while (s.p != s.end && digit(*s.p)) {
            if (exp < 1000) exp = exp * 10 + (*s.p - '0');
            ++s.p;
        }
        if (minus) exp = -exp;
    }
    if (s.p != s.end || mantissa_end == start) return BAD;
    int64_t value = 0;
    if (first) {
        int shift = 14 + exp - frac;
        for (const char *p = last + 1; p != mantissa_end; ++p) if (*p != '.') ++shift;
        if (shift < 0) return LIMIT;
        if (shift >= 19) return BAD;
        for (const char *p = first; p <= last; ++p) if (*p != '.') {
            int d = *p - '0';
            if (value > (INT64_MAX - d) / 10) return BAD;
            value = value * 10 + d;
        }
        while (shift--) {
            if (value > INT64_MAX / 10) return BAD;
            value *= 10;
        }
    }
    if (negative) value = -value;
    if (value < lo || value > hi) return BAD;
    *out = value;
    return OK;
}

static bool boolean(Span value, bool *out)
{
    if (equal(value, "true") || equal(value, "1")) *out = true;
    else if (equal(value, "false") || equal(value, "0")) *out = false;
    else return false;
    return true;
}

static bool hash_label(Span s)
{
    for (; s.p != s.end; ++s.p) {
        char c = *s.p;
        if (!alpha(c) && !digit(c) && c != '_' && c != ' ' && c != '.' && c != '-') return false;
    }
    return true;
}

static const char *const axes[] = {"X", "Y", "Z", "Pitch", "Roll", "Yaw"};
static const int64_t lower[] = {-12000 * UNIT, -12000 * UNIT, -200 * UNIT, -360 * UNIT, -360 * UNIT, -360 * UNIT};
static const int64_t upper[] = { 12000 * UNIT,  12000 * UNIT, 3000 * UNIT,  360 * UNIT,  360 * UNIT,  360 * UNIT};

static int key_index(Span key, const char *const *keys, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) if (equal(key, keys[i])) return (int)i;
    return -1;
}

static CommunityMapStatus coords(Span *s, const Tag *parent, int64_t *pos, int64_t *rot)
{
    if (parent->nattrs) return FIELD;
    if (parent->empty) return BAD;
    unsigned count = rot ? 6 : 3, seen = 0;
    for (;;) {
        char buf[SCALAR_CAP];
        Span value;
        Tag t;
        TRY(misc(s));
        TRY(read_tag(s, &t));
        if (t.close) return same(t.name, parent->name) && seen == (1u << count) - 1u ? OK : BAD;
        int axis = key_index(t.name, axes, count);
        if (axis < 0) return FIELD;
        unsigned bit = 1u << axis;
        if (seen & bit) return BAD;
        seen |= bit;
        TRY(scalar(s, &t, buf, sizeof(buf), &value));
        TRY(fixed(trim(value), lower[axis], upper[axis], axis < 3 ? &pos[axis] : &rot[axis - 3]));
    }
}

static CommunityMapStatus attachment(Span *s, const Tag *t)
{
    if (!t->nattrs) return BAD;
    if (t->nattrs != 1 || !equal(t->attrs[0].key, "isAttached")) return FIELD;
    Span value = t->attrs[0].value;
    char buf[SCALAR_CAP];
    size_t n;
    bool attached;
    TRY(text(&value, true, buf, sizeof(buf), &n));
    if (!boolean(trim((Span){buf, buf + n}), &attached)) return BAD;
    if (attached) return COMMUNITY_MAP_UNSUPPORTED_ATTACHMENT;
    if (t->empty) return OK;
    TRY(misc(s));
    Tag end;
    TRY(read_tag(s, &end));
    if (!end.close) return COMMUNITY_MAP_UNSUPPORTED_ATTACHMENT;
    return same(end.name, t->name) ? OK : BAD;
}

static const char *const prop_keys[] = {
    "ModelHash", "Type", "HashName", "InitialHandle", "FrozenPos", "IsVisible",
    "IsInvincible", "IsCollisionProof", "Scale", "PositionRotation", "Attachment"
};
enum { MODEL, TYPE, HASH_NAME, HANDLE, FROZEN, VISIBLE, INVINCIBLE, COLLISION, SCALE, TRANSFORM, ATTACHMENT };

static CommunityMapStatus placement(Span *s, const Tag *parent, CommunityMapProp *p)
{
    const unsigned required = (1u << MODEL) | (1u << TYPE) | (1u << TRANSFORM);
    unsigned seen = 0;
    if (parent->nattrs) return FIELD;
    if (parent->empty) return BAD;
    p->visible = true;
    p->scale = UNIT;
    for (;;) {
        Tag t;
        char buf[SCALAR_CAP];
        Span value;
        TRY(misc(s));
        TRY(read_tag(s, &t));
        if (t.close) return same(t.name, parent->name) && (seen & required) == required ? OK : BAD;
        /* These blocks belong to placement types outside the static subset. */
        if (equal(t.name, "VehicleProperties") || equal(t.name, "PedProperties")) return COMMUNITY_MAP_UNSUPPORTED_TYPE;
        int key = key_index(t.name, prop_keys, sizeof(prop_keys) / sizeof(prop_keys[0]));
        if (key < 0) return FIELD;
        unsigned bit = 1u << key;
        if (seen & bit) return BAD;
        seen |= bit;
        if (key == TRANSFORM) { TRY(coords(s, &t, p->position, p->rotation)); continue; }
        if (key == ATTACHMENT) { TRY(attachment(s, &t)); continue; }
        if (key == HASH_NAME) {
            TRY(scalar(s, &t, p->hash_name, sizeof(p->hash_name), &value));
            if (!hash_label(value)) return BAD;
            p->has_hash_name = true;
            continue;
        }
        TRY(scalar(s, &t, buf, sizeof(buf), &value));
        value = trim(value);
        switch (key) {
        case MODEL:
            if (!unsigned_number(value, &p->model_hash) || !p->model_hash) return BAD;
            break;
        case TYPE: {
            uint64_t kind;
            bool negative;
            if (!signed_number(value, &kind, &negative)) return BAD;
            if (negative || kind != 3) return COMMUNITY_MAP_UNSUPPORTED_TYPE;
            break;
        }
        case HANDLE:
            if (!signed_number(value, &p->initial_handle, &p->handle_negative)) return BAD;
            p->has_initial_handle = true;
            break;
        case FROZEN: if (!boolean(value, &p->frozen)) return BAD; break;
        case VISIBLE: if (!boolean(value, &p->visible)) return BAD; break;
        case INVINCIBLE: if (!boolean(value, &p->invincible)) return BAD; break;
        case COLLISION: if (!boolean(value, &p->collision_proof)) return BAD; break;
        case SCALE: TRY(fixed(value, UNIT / 10, UNIT * 10, &p->scale)); break;
        }
    }
}

static bool unique_handle(const CommunityMap *map, size_t i)
{
    const CommunityMapProp *p = &map->props[i];
    if (!p->has_initial_handle) return true;
    if (p->handle_negative && !p->initial_handle) return false;
    for (size_t j = 0; j < i; ++j) {
        const CommunityMapProp *q = &map->props[j];
        if (q->has_initial_handle && q->initial_handle == p->initial_handle && q->handle_negative == p->handle_negative)
            return false;
    }
    return true;
}

static CommunityMapStatus document(Span s, CommunityMap *m)
{
    static const char *const root_keys[] = {"version", "name", "author"};
    Tag root;
    eat(&s, "\xEF\xBB\xBF");
    if (!declaration(&s)) return BAD;
    TRY(misc(&s));
    TRY(read_tag(&s, &root));
    if (root.close) return BAD;
    if (equal(root.name, "Vehicle")) return COMMUNITY_MAP_UNSUPPORTED_TYPE;
    if (!equal(root.name, "SpoonerPlacements")) return BAD;
    for (unsigned i = 0; i < root.nattrs; ++i) {
        Span value = root.attrs[i].value;
        size_t len;
        char version[SCALAR_CAP];
        switch (key_index(root.attrs[i].key, root_keys, 3)) {
        case 0:
            TRY(text(&value, true, version, sizeof(version), &len));
            if (!equal((Span){version, version + len}, "1")) return FIELD;
            break;
        case 1: TRY(text(&value, true, m->name, sizeof(m->name), &len)); m->has_name = true; break;
        case 2: TRY(text(&value, true, m->author, sizeof(m->author), &len)); m->has_author = true; break;
        default: return FIELD;
        }
    }
    if (!root.empty) for (;;) {
        Tag t;
        TRY(misc(&s));
        TRY(read_tag(&s, &t));
        if (t.close) {
            if (!same(t.name, root.name)) return BAD;
            break;
        }
        if (equal(t.name, "ReferenceCoords")) {
            if (m->has_reference) return BAD;
            TRY(coords(&s, &t, m->reference, NULL));
            m->has_reference = true;
        } else if (equal(t.name, "Placement")) {
            if (m->prop_count == COMMUNITY_MAP_PROP_MAX) return LIMIT;
            TRY(placement(&s, &t, &m->props[m->prop_count]));
            if (!unique_handle(m, m->prop_count)) return BAD;
            ++m->prop_count;
        } else return FIELD;
    }
    TRY(misc(&s));
    return s.p == s.end ? OK : BAD;
}

CommunityMapStatus community_map_parse(const char *xml, size_t len, CommunityMap *out)
{
    if (!xml || !out || !len) return BAD;
    if (len > COMMUNITY_MAP_XML_MAX) return LIMIT;
    Span input = {xml, xml + len};
    if (!valid_chars(input)) return BAD;
    CommunityMap local;
    /* Do not let large struct initialization/copy require a libc symbol. */
    volatile unsigned char *scratch = (volatile unsigned char *)&local;
    for (size_t i = 0; i < sizeof(local); ++i) scratch[i] = 0;
    TRY(document(input, &local));
    for (size_t i = 0; i < sizeof(local); ++i) ((unsigned char *)out)[i] = scratch[i];
    return OK;
}

typedef struct { char *buf; size_t len; } Writer;

static void emit(Writer *w, char c)
{
    if (w->buf) w->buf[w->len] = c;
    ++w->len;
}

static void literal(Writer *w, const char *s)
{
    while (*s) emit(w, *s++);
}

static void escaped(Writer *w, const char *s)
{
    for (; *s; ++s) switch (*s) {
    case '&': literal(w, "&amp;"); break;
    case '<': literal(w, "&lt;"); break;
    case '>': literal(w, "&gt;"); break;
    case '"': literal(w, "&quot;"); break;
    case '\t': literal(w, "&#9;"); break;
    case '\n': literal(w, "&#10;"); break;
    case '\r': literal(w, "&#13;"); break;
    default: emit(w, *s); break;
    }
}

static void integer(Writer *w, uint64_t value, unsigned base)
{
    static const char hex[] = "0123456789ABCDEF";
    char buf[20]; /* UINT64_MAX has 20 decimal or 16 hex digits. */
    unsigned n = 0;
    do { buf[n++] = hex[value % base]; value /= base; } while (value);
    while (n) emit(w, buf[--n]);
}

static void decimal(Writer *w, int64_t value)
{
    if (value < 0) { emit(w, '-'); value = -value; }
    integer(w, (uint64_t)(value / UNIT), 10);
    value %= UNIT;
    if (value) {
        emit(w, '.');
        for (int64_t place = UNIT / 10; value; place /= 10) {
            emit(w, (char)('0' + value / place));
            value %= place;
        }
    }
}

static void opening(Writer *w, const char *key) { emit(w, '<'); literal(w, key); emit(w, '>'); }
static void closing(Writer *w, const char *key) { literal(w, "</"); literal(w, key); emit(w, '>'); }

static void attribute(Writer *w, const char *key, const char *value)
{
    emit(w, ' '); literal(w, key); literal(w, "=\""); escaped(w, value); emit(w, '"');
}

static void coordinate(Writer *w, unsigned i, int64_t value)
{
    opening(w, axes[i]); decimal(w, value); closing(w, axes[i]);
}

static void property(Writer *w, unsigned key, bool value)
{
    literal(w, "    "); opening(w, prop_keys[key]); literal(w, value ? "true" : "false");
    closing(w, prop_keys[key]); emit(w, '\n');
}

static void render(Writer *w, const CommunityMap *m)
{
    literal(w, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<SpoonerPlacements version=\"1\"");
    if (m->has_name) attribute(w, "name", m->name);
    if (m->has_author) attribute(w, "author", m->author);
    literal(w, ">\n");
    if (m->has_reference) {
        literal(w, "  <ReferenceCoords>");
        for (unsigned i = 0; i < 3; ++i) coordinate(w, i, m->reference[i]);
        literal(w, "</ReferenceCoords>\n");
    }
    for (size_t i = 0; i < m->prop_count; ++i) {
        const CommunityMapProp *p = &m->props[i];
        literal(w, "  <Placement>\n    <ModelHash>0x"); integer(w, p->model_hash, 16);
        literal(w, "</ModelHash>\n    <Type>3</Type>\n");
        if (p->has_hash_name) { literal(w, "    <HashName>"); escaped(w, p->hash_name); literal(w, "</HashName>\n"); }
        if (p->has_initial_handle) {
            literal(w, "    <InitialHandle>");
            if (p->handle_negative) emit(w, '-');
            integer(w, p->initial_handle, 10); literal(w, "</InitialHandle>\n");
        }
        property(w, FROZEN, p->frozen);
        property(w, VISIBLE, p->visible);
        property(w, INVINCIBLE, p->invincible);
        property(w, COLLISION, p->collision_proof);
        literal(w, "    <Scale>"); decimal(w, p->scale); literal(w, "</Scale>\n    <PositionRotation>");
        for (unsigned j = 0; j < 3; ++j) coordinate(w, j, p->position[j]);
        for (unsigned j = 0; j < 3; ++j) coordinate(w, j + 3, p->rotation[j]);
        literal(w, "</PositionRotation>\n    <Attachment isAttached=\"false\"/>\n  </Placement>\n");
    }
    literal(w, "</SpoonerPlacements>\n");
}

static bool label(const char *str, size_t cap, bool hash)
{
    for (size_t i = 0; i < cap; ++i) if (!str[i]) {
        Span value = {str, str + i};
        return hash ? hash_label(value) : valid_chars(value);
    }
    return false;
}

static bool in_bounds(const int64_t *data, unsigned start)
{
    for (unsigned i = 0; i < 3; ++i) if (data[i] < lower[start + i] || data[i] > upper[start + i]) return false;
    return true;
}

size_t community_map_write(const CommunityMap *m, char *xml, size_t cap)
{
    if (!m || !xml || m->prop_count > COMMUNITY_MAP_PROP_MAX ||
        (m->has_name && !label(m->name, sizeof(m->name), false)) ||
        (m->has_author && !label(m->author, sizeof(m->author), false)) ||
        (m->has_reference && !in_bounds(m->reference, 0))) return 0;
    for (size_t i = 0; i < m->prop_count; ++i) {
        const CommunityMapProp *p = &m->props[i];
        if (!p->model_hash || !unique_handle(m, i) || !in_bounds(p->position, 0) || !in_bounds(p->rotation, 3) ||
            p->scale < UNIT / 10 || p->scale > UNIT * 10 ||
            (p->has_hash_name && !label(p->hash_name, sizeof(p->hash_name), true))) return 0;
    }
    Writer w = {NULL, 0};
    render(&w, m);
    if (w.len >= cap) return 0;
    w = (Writer){xml, 0};
    render(&w, m);
    xml[w.len] = '\0';
    return w.len;
}
