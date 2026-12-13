/* Streaming subset of SpoonerPlacements XML. No allocation, no entity expansion. */
#include "map_xml.h"

/* Field roles form bit positions for the two required-field masks. */
enum { IGNORE, ROOT, REFERENCE, PLACEMENT, TRANSFORM,
       MODEL, HASH_NAME, HANDLE, X, Y, Z, PITCH, ROLL, YAW, FROZEN, COLLISION_PROOF, RX, RY, RZ };
enum { TEXT, TAG, COMMENT };
#define BIT(r) (1u << (r))
#define PLACE_FIELDS ((BIT(YAW + 1) - 1u) & ~(BIT(TRANSFORM) - 1u))
#define REF_FIELDS (BIT(RX) | BIT(RY) | BIT(RZ))

static int white(unsigned c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static int digit(unsigned c) { return c >= '0' && c <= '9'; }
static int first(unsigned c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int next(unsigned c) { return first(c) || digit(c) || c == '-' || c == '.'; }
static int same(const char *s, unsigned n, const char *literal)
{
    unsigned i = 0;
    while (i < n && literal[i] && s[i] == literal[i]) ++i;
    return i == n && !literal[i];
}
static int same_folded(const char *s, unsigned n, const char *literal)
{
    unsigned i = 0;
    for (; i < n && literal[i]; ++i) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + ('a' - 'A'));
        if (c != literal[i]) return 0;
    }
    return i == n && !literal[i];
}
static int reject(MapXml *p, const char *error) { p->error = error; return MAP_XML_ERROR; }

void map_xml_init(MapXml *p)
{
    p->total = p->have_reference = p->bytes = p->depth = p->root = p->declaration = 0;
    p->tag_n = p->text_n = p->quote = p->comment_dash = 0;
    p->ref_seen = p->placement_seen = 0;
    p->reference[0] = p->reference[1] = p->reference[2] = 0;
    p->error = 0;
    p->lexical = TEXT;
}

static int integer(const char *s, const char *end, uint64_t *out, unsigned base)
{
    uint64_t x = 0;
    if (s == end) return 0;
    for (; s < end; ++s) {
        unsigned c = (unsigned char)*s;
        unsigned d = digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 :
                     c >= 'A' && c <= 'F' ? c - 'A' + 10 : 255u;
        if (d >= base || x > (UINT64_MAX - d) / base) return 0;
        x = x * base + d;
    }
    *out = x;
    return 1;
}

static int decimal(const char *s, const char *end, float *out)
{
    int neg = s < end && *s == '-';
    if (s < end && (*s == '-' || *s == '+')) ++s;
    double n = 0.0, divisor = 1.0;
    int digits = 0;
    while (s < end && digit((unsigned char)*s)) { n = n * 10.0 + (*s++ - '0'); ++digits; }
    if (s < end && *s == '.') {
        ++s;
        while (s < end && digit((unsigned char)*s)) {
            n = n * 10.0 + (*s++ - '0'); divisor *= 10.0; ++digits;
        }
    }
    if (!digits) return 0;
    n /= divisor;
    if (s < end && (*s == 'e' || *s == 'E')) {
        ++s;
        int minus_exp = s < end && *s == '-';
        if (s < end && (*s == '-' || *s == '+')) ++s;
        uint64_t e;
        if (!integer(s, end, &e, 10) || e > 128) return 0;
        double power = 1.0;
        for (; e; --e) power *= 10.0;
        if (minus_exp) n /= power; else n *= power;
        s = end;
    }
    if (s != end || n > __FLT_MAX__) return 0;
    *out = (float)(neg ? -n : n);
    return 1;
}

static int field_value(MapXml *p, unsigned role)
{
    const char *s = p->text, *e = s + p->text_n;
    while (s < e && white((unsigned char)*s)) ++s;
    while (e > s && white((unsigned char)e[-1])) --e;
    if (s == e) return 0;
    uint64_t u;
    switch (role) {
    case MODEL:
        return e - s > 2 && e - s <= 18 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') &&
               integer(s + 2, e, &p->placement.model, 16) && p->placement.model != 0;
    case HANDLE:
        if (!integer(s, e, &u, 10) || u > UINT32_MAX) return 0;
        p->placement.initial_handle = (uint32_t)u;
        return 1;
    case HASH_NAME: {
        unsigned i = 0;
        while (s < e) p->placement.hash_name[i++] = *s++;
        p->placement.hash_name[i] = 0;
        return 1;
    }
    case FROZEN:
    case COLLISION_PROOF: {
        uint8_t *flag = role == FROZEN ? &p->placement.frozen : &p->placement.collision_proof;
        /* Loader v0.6 sx_bool .text 0x24da0..0x24e3f also accepts 1/0 and folds case. */
        if (same_folded(s, (unsigned)(e - s), "true") || same(s, (unsigned)(e - s), "1")) *flag = 1;
        else if (same_folded(s, (unsigned)(e - s), "false") || same(s, (unsigned)(e - s), "0")) *flag = 0;
        else return 0;
        return 1;
    }
    default:
        return decimal(s, e, role >= RX ? p->reference + (role - RX) :
                       role >= PITCH ? p->placement.rot + (role - PITCH) : p->placement.pos + (role - X));
    }
}

static unsigned role_of(unsigned parent, const char *name, unsigned n)
{
    if (parent == ROOT) {
        if (same(name, n, "Placement")) return PLACEMENT;
        if (same(name, n, "ReferenceCoords")) return REFERENCE;
    } else if (parent == PLACEMENT) {
        if (same(name, n, "ModelHash")) return MODEL;
        if (same(name, n, "HashName")) return HASH_NAME;
        if (same(name, n, "InitialHandle")) return HANDLE;
        if (same(name, n, "FrozenPos")) return FROZEN;
        if (same(name, n, "IsCollisionProof")) return COLLISION_PROOF;
        if (same(name, n, "PositionRotation")) return TRANSFORM;
    } else if (parent == REFERENCE || parent == TRANSFORM) {
        unsigned base = parent == REFERENCE ? RX : X;
        if (same(name, n, "X")) return base;
        if (same(name, n, "Y")) return base + 1;
        if (same(name, n, "Z")) return base + 2;
        if (parent == TRANSFORM) {
            if (same(name, n, "Pitch")) return PITCH;
            if (same(name, n, "Roll")) return ROLL;
            if (same(name, n, "Yaw")) return YAW;
        }
    }
    return IGNORE;
}

static int close_element(MapXml *p)
{
    unsigned role = p->stack[--p->depth].role;
    if (role >= MODEL && !field_value(p, role)) return reject(p, "field_value");
    if (role == ROOT) p->root = 2;
    if (role == REFERENCE) {
        if (p->ref_seen != REF_FIELDS) return reject(p, "reference_fields");
        p->have_reference = 1;
    }
    if (role != PLACEMENT) return MAP_XML_MORE;
    if ((p->placement_seen & PLACE_FIELDS) != PLACE_FIELDS) return reject(p, "placement_fields");
    ++p->total;
    return MAP_XML_PLACEMENT;
}

static void space(const char **s, const char *e)
{
    while (*s < e && white((unsigned char)**s)) ++*s;
}

/* Validate attribute tokenisation and duplicates; attribute values are not interpreted. */
static int attributes(const char *s, const char *e, int *selfclose, int declaration)
{
    const char *names[24];
    unsigned lengths[24], count = 0;
    *selfclose = 0;
    while (s < e) {
        const char *before = s;
        space(&s, e);
        if (s == e) break;
        if (!declaration && *s == '/' && s + 1 == e) { *selfclose = 1; return 1; }
        if (s == before || !first((unsigned char)*s) || count == 24) return 0;
        const char *name = s++;
        while (s < e && next((unsigned char)*s)) ++s;
        unsigned n = (unsigned)(s - name);
        for (unsigned i = 0; i < count; ++i) if (lengths[i] == n) {
            unsigned j = 0;
            while (j < n && name[j] == names[i][j]) ++j;
            if (j == n) return 0;
        }
        names[count] = name; lengths[count++] = n;
        space(&s, e);
        if (s == e || *s++ != '=') return 0;
        space(&s, e);
        if (s == e || (*s != '\'' && *s != '"')) return 0;
        char q = *s++;
        const char *value = s;
        while (s < e && *s != q && *s != '<') ++s;
        if (s == e || *s != q) return 0;
        if (declaration && count == 1 && (!same(name, n, "version") || !same(value, (unsigned)(s - value), "1.0")))
            return 0;
        ++s;
    }
    return !declaration || count != 0;
}

static int tag(MapXml *p)
{
    const char *s = p->tag, *e = s + p->tag_n;
    if (s == e) return reject(p, "xml_tag");
    if (*s == '?') {
        int ignored;
        if (p->declaration || p->root || e - s < 6 || !same(s, 4, "?xml") || e[-1] != '?' ||
            !attributes(s + 4, e - 1, &ignored, 1)) return reject(p, "xml_declaration");
        p->declaration = 1;
        return MAP_XML_MORE;
    }
    int closing = *s == '/';
    if (closing) ++s;
    if (s == e || !first((unsigned char)*s)) return reject(p, "xml_tag");
    const char *name = s++;
    while (s < e && next((unsigned char)*s)) ++s;
    unsigned n = (unsigned)(s - name);
    if (n >= MAP_XML_NAME) return reject(p, "xml_tag_limit");
    if (closing) {
        space(&s, e);
        if (s != e || !p->depth || !same(name, n, p->stack[p->depth - 1].name)) return reject(p, "xml_close");
        return close_element(p);
    }
    int selfclose;
    if (!attributes(s, e, &selfclose, 0)) return reject(p, "xml_attribute");
    if (p->depth == MAP_XML_DEPTH) return reject(p, "xml_depth_limit");
    unsigned role;
    if (!p->depth) {
        if (p->root || !same(name, n, "SpoonerPlacements")) return reject(p, "xml_root");
        p->root = 1;
        role = ROOT;
    } else {
        unsigned parent = p->stack[p->depth - 1].role;
        if (parent >= MODEL) return reject(p, "xml_field_child");
        role = role_of(parent, name, n);
    }
    if (role == PLACEMENT) {
        if (p->total == MAP_MAX_PLACEMENTS) return reject(p, "placement_limit");
        p->placement_seen = 0;
        p->placement.frozen = p->placement.collision_proof = 0;
    } else if (role == REFERENCE) {
        if (p->have_reference) return reject(p, "reference_duplicate");
    } else if (role >= TRANSFORM) {
        unsigned *seen = role >= RX ? &p->ref_seen : &p->placement_seen;
        if (*seen & BIT(role)) return reject(p, "field_duplicate");
        *seen |= BIT(role);
    }
    for (unsigned i = 0; i < n; ++i) p->stack[p->depth].name[i] = name[i];
    p->stack[p->depth].name[n] = 0;
    p->stack[p->depth++].role = role;
    p->text_n = 0;
    return selfclose ? close_element(p) : MAP_XML_MORE;
}

int map_xml_feed(MapXml *p, unsigned char c)
{
    if (p->error) return MAP_XML_ERROR;
    if (p->bytes == MAP_MAX_FILE) return reject(p, "file_limit");
    ++p->bytes;
    if (c < 32 && !white(c)) return reject(p, "xml_byte");
    if (p->lexical == COMMENT) {
        if (p->comment_dash == 2) {
            if (c != '>') return reject(p, "xml_comment");
            p->lexical = TEXT;
        } else p->comment_dash = c == '-' ? p->comment_dash + 1 : 0;
    } else if (p->lexical == TAG) {
        if (!p->quote && c == '>') { p->lexical = TEXT; return tag(p); }
        if (p->tag_n == MAP_XML_TAG) return reject(p, "xml_tag_limit");
        p->tag[p->tag_n++] = (char)c;
        if (p->tag_n == 3 && same(p->tag, 3, "!--")) { p->lexical = COMMENT; p->comment_dash = 0; }
        else if (p->quote == c) p->quote = 0;
        else if (!p->quote && (c == '\'' || c == '"')) p->quote = c;
        else if (c == '<') return reject(p, "xml_tag");
    } else if (c == '<') {
        p->lexical = TAG;
        p->tag_n = 0;
    } else {
        unsigned role = p->depth ? p->stack[p->depth - 1].role : ROOT;
        if (role >= MODEL) {
            if (c == '&') return reject(p, "xml_field_entity");
            if (p->text_n == MAP_XML_TEXT - 1) return reject(p, "xml_text_limit");
            p->text[p->text_n++] = (char)c;
        } else if (role != IGNORE && !white(c)) return reject(p, "xml_text");
    }
    return MAP_XML_MORE;
}

int map_xml_finish(MapXml *p)
{
    if (p->error) return 0;
    if (p->lexical != TEXT || p->root != 2 || p->depth) return reject(p, "xml_incomplete"), 0;
    if (!p->total) return reject(p, "no_placements"), 0;
    return 1;
}
