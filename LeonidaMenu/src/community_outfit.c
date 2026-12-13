#include "community_outfit.h"

#define OUTFIT "Outfit"
#define ITEM "Item"
#define XML_ATTR_MAX 128u

typedef struct { const char *p, *end; } Span;
typedef struct { char *dst; size_t n; } Writer;

static bool ws(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static bool skip_ws(Span *s)
{
    const char *p = s->p;
    while (s->p != s->end && ws(*s->p)) ++s->p;
    return p != s->p;
}

static bool take(Span *s, const char *literal)
{
    const char *p = s->p;
    while (*literal) {
        if (p == s->end || *p++ != *literal++) return false;
    }
    s->p = p;
    return true;
}

static bool is(Span s, const char *literal)
{
    return take(&s, literal) && s.p == s.end;
}

static bool equal(Span a, Span b)
{
    if (a.end - a.p != b.end - b.p) return false;
    while (a.p != a.end) if (*a.p++ != *b.p++) return false;
    return true;
}

static bool xml_byte(char c) { return (unsigned char)c >= 0x20 || ws(c); }

/* Advances only for a valid UTF-8 scalar value. */
static bool read_utf8(Span *s, uint32_t *value)
{
    const char *p = s->p;
    if (p == s->end) return false;
    unsigned c = (unsigned char)*p++;
    unsigned remaining = 0;
    uint32_t n = c, min = 0;
    if (c >= 0x80) {
        if (c >= 0xc2 && c <= 0xdf) { remaining = 1; n = c & 31u; min = 0x80; }
        else if (c >= 0xe0 && c <= 0xef) { remaining = 2; n = c & 15u; min = 0x800; }
        else if (c >= 0xf0 && c <= 0xf4) { remaining = 3; n = c & 7u; min = 0x10000; }
        else return false;
        while (remaining--) {
            if (p == s->end) return false;
            c = (unsigned char)*p++;
            if (c < 0x80 || c > 0xbf) return false;
            n = (n << 6) | (c & 63u);
        }
        if (n < min || n > 0x10ffff || (n >= 0xd800 && n <= 0xdfff)) return false;
    }
    s->p = p;
    *value = n;
    return true;
}

static bool between(uint32_t n, uint32_t lo, uint32_t hi) { return n >= lo && n <= hi; }

static bool xml_char(uint32_t c)
{
    return c == 9 || c == 10 || c == 13 || between(c, 0x20, 0xd7ff) ||
           between(c, 0xe000, 0xfffd) || between(c, 0x10000, 0x10ffff);
}

static bool name_start(uint32_t c)
{
    return between(c, 'A', 'Z') || between(c, 'a', 'z') || c == '_' || c == ':' ||
           between(c, 0xc0, 0xd6) || between(c, 0xd8, 0xf6) || between(c, 0xf8, 0x2ff) ||
           between(c, 0x370, 0x37d) || between(c, 0x37f, 0x1fff) ||
           between(c, 0x200c, 0x200d) || between(c, 0x2070, 0x218f) ||
           between(c, 0x2c00, 0x2fef) || between(c, 0x3001, 0xd7ff) ||
           between(c, 0xf900, 0xfdcf) || between(c, 0xfdf0, 0xfffd) ||
           between(c, 0x10000, 0xeffff);
}

static bool read_name(Span *s, Span *name)
{
    uint32_t c;
    name->p = s->p;
    if (!read_utf8(s, &c) || !name_start(c)) return false;
    for (;;) {
        Span next = *s;
        if (!read_utf8(&next, &c) ||
            !(name_start(c) || between(c, '0', '9') || c == '-' || c == '.' ||
              c == 0xb7 || between(c, 0x300, 0x36f) || between(c, 0x203f, 0x2040))) break;
        *s = next;
    }
    name->end = s->p;
    return true;
}

static bool attr_value(Span *s, Span *value)
{
    skip_ws(s);
    if (!take(s, "=")) return false;
    skip_ws(s);
    if (s->p == s->end || (*s->p != '"' && *s->p != '\'')) return false;
    char quote = *s->p++;
    value->p = s->p;
    while (s->p != s->end && *s->p != quote) {
        if (*s->p == '<' || !xml_byte(*s->p)) return false;
        ++s->p;
    }
    if (s->p == s->end) return false;
    value->end = s->p++;
    return true;
}

static bool declaration(Span *s)
{
    if (!take(s, "<?xml")) return true;
    Span name, value;
    if (!skip_ws(s) || !read_name(s, &name) || !is(name, "version") ||
        !attr_value(s, &value) || !is(value, "1.0")) return false;
    bool encoding = false, standalone = false;
    for (;;) {
        bool spaced = skip_ws(s);
        if (take(s, "?>")) return true;
        if (!spaced || !read_name(s, &name) || !attr_value(s, &value)) return false;
        if (!standalone && !encoding && is(name, "encoding")) {
            if (!(take(&value, "U") || take(&value, "u")) ||
                !(take(&value, "T") || take(&value, "t")) ||
                !(take(&value, "F") || take(&value, "f")) || !is(value, "-8")) return false;
            encoding = true;
        } else if (!standalone && is(name, "standalone")) {
            if (!is(value, "yes") && !is(value, "no")) return false;
            standalone = true;
        } else return false;
    }
}

/* Called after the opening '<!--'. A bare '--' inside a comment is invalid. */
static bool comment(Span *s)
{
    while (s->p != s->end) {
        if (take(s, "--")) return take(s, ">");
        uint32_t c;
        if (!read_utf8(s, &c) || !xml_char(c)) return false;
    }
    return false;
}

static bool outside_root(Span *s)
{
    for (;;) {
        skip_ws(s);
        if (!take(s, "<!--")) return true;
        if (!comment(s)) return false;
    }
}

static unsigned digit_value(char c)
{
    if (c >= '0' && c <= '9') return (unsigned)(c - '0');
    if (c >= 'A' && c <= 'F') return (unsigned)(c - 'A') + 10u;
    if (c >= 'a' && c <= 'f') return (unsigned)(c - 'a') + 10u;
    return 16u;
}

static bool read_digits(Span *s, unsigned base, uint64_t max, uint64_t *out)
{
    const char *begin = s->p;
    uint64_t n = 0;
    while (s->p != s->end) {
        unsigned d = digit_value(*s->p);
        if (d >= base) break;
        if (d > max || n > (max - d) / base) return false;
        n = n * base + d;
        ++s->p;
    }
    *out = n;
    return s->p != begin;
}

/* Decimal or 0x hex, the whole span; a leading zero is still decimal. */
static bool number(Span s, uint64_t max, uint64_t *out)
{
    unsigned base = (take(&s, "0x") || take(&s, "0X")) ? 16u : 10u;
    return read_digits(&s, base, max, out) && s.p == s.end;
}

static unsigned encode_utf8(char buf[4], uint32_t c)
{
    static const unsigned char prefix[] = {0, 0, 0xc0, 0xe0, 0xf0};
    if (c <= 0x7f) { buf[0] = (char)c; return 1; }
    unsigned n = c <= 0x7ff ? 2 : c <= 0xffff ? 3 : 4;
    for (unsigned i = n - 1; i > 0; --i) {
        buf[i] = (char)(0x80u | (c & 63u));
        c >>= 6;
    }
    buf[0] = (char)(prefix[n] | c);
    return n;
}

/* The leading '&' is already consumed. XML_COMMUNITY.md documents only these
 * three escapes for labels; any other reference is a file the helper cannot
 * read, so it is rejected rather than guessed. */
static bool reference(Span *s, uint32_t *c)
{
    if (take(s, "amp;"))       *c = '&';
    else if (take(s, "lt;"))   *c = '<';
    else if (take(s, "quot;")) *c = '"';
    else return false;
    return true;
}

/* Labels repair invalid UTF-8 one byte at a time ('?' each, as the menu shows)
 * and use XML attribute normalization; everything else must be valid UTF-8. */
static bool value_char(Span *s, bool label, uint32_t *c)
{
    if (take(s, "&")) return reference(s, c);
    if (!read_utf8(s, c)) {
        if (!label) return false;
        ++s->p;
        *c = '?';
    }
    if (!xml_char(*c)) return false;
    if (label && (*c == '\t' || *c == '\n' || *c == '\r')) {
        if (*c == '\r') take(s, "\n");
        *c = ' ';
    }
    return true;
}

/* Validates the whole value; a label is cut to 31 bytes on a character boundary. */
static bool read_value(Span s, char *label)
{
    size_t i = 0;
    bool full = false;
    while (s.p != s.end) {
        uint32_t c;
        if (!value_char(&s, label != NULL, &c)) return false;
        if (label && !full) {
            char bytes[4];
            unsigned n = encode_utf8(bytes, c);
            if (i + n >= COMMUNITY_OUTFIT_LABEL_CAP) full = true;
            else for (unsigned j = 0; j < n; ++j) label[i++] = bytes[j];
        }
    }
    if (label) while (i < COMMUNITY_OUTFIT_LABEL_CAP) label[i++] = 0;
    return true;
}

enum Tag { TAG_OUTFIT, TAG_ITEM, TAG_OTHER };

/* The tag name is already consumed. Only root attributes and direct Item
 * children have Outfit semantics. Validate, but do not retain, extras. */
static bool read_attributes(Span *s, CommunityOutfit *o, enum Tag tag, bool *empty)
{
    Span name, value;
    Span seen[XML_ATTR_MAX];
    size_t count = 0;
    uint64_t hash = 0, variant = 0, n;
    bool root = tag == TAG_OUTFIT;
    for (;;) {
        bool spaced = skip_ws(s);
        if (take(s, "/>")) { *empty = true; break; }
        if (take(s, ">")) { *empty = false; break; }
        if (!spaced || count == XML_ATTR_MAX ||
            !read_name(s, &name) || !attr_value(s, &value)) return false;
        for (size_t i = 0; i < count; ++i) if (equal(name, seen[i])) return false;
        seen[count++] = name;
        if (tag != TAG_OTHER && is(name, root ? "model" : "hash")) {
            if (!number(value, root ? UINT64_MAX : UINT32_MAX, &hash) || !hash) return false;
        } else if (root && is(name, "version")) {
            if (!number(value, 1, &n) || n != 1) return false;
        } else if (tag == TAG_ITEM && is(name, "variant")) {
            if (!number(value, UINT32_MAX, &variant)) return false;
        } else if (root && is(name, "base")) {
            if (!number(value, UINT32_MAX, &n)) return false;
            o->base = (uint32_t)n;
            o->has_base = true;
        } else if (root && is(name, "name")) {
            if (!read_value(value, o->name)) return false;
            o->has_name = true;
        } else if (root && is(name, "author")) {
            if (!read_value(value, o->author)) return false;
            o->has_author = true;
        } else if (!read_value(value, NULL)) return false;
    }
    if (tag == TAG_OTHER) return true;
    if (!hash) return false;
    if (root) {
        o->model = hash;
        return true;
    }
    /* An Item is always a self-closing element. Tag map and size records
     * (0xF0F1....) are kept like any other item, in file order. */
    if (!*empty || o->item_count == COMMUNITY_OUTFIT_ITEM_MAX) return false;
    o->items[o->item_count].hash = (uint32_t)hash;
    o->items[o->item_count].variant = (uint32_t)variant;
    ++o->item_count;
    return true;
}

static bool read_children(Span *s, CommunityOutfit *o, Span root)
{
    Span open[COMMUNITY_OUTFIT_MAX_DEPTH];
    size_t depth = 1;
    open[0] = root;
    while (depth) {
        Span name;
        bool empty;
        if (s->p == s->end) return false;
        if (take(s, "<!--")) {
            if (!comment(s)) return false;
        } else if (take(s, "</")) {
            if (!read_name(s, &name) || !equal(name, open[depth - 1])) return false;
            skip_ws(s);
            if (!take(s, ">")) return false;
            --depth;
        } else if (take(s, "<")) {
            if (depth == COMMUNITY_OUTFIT_MAX_DEPTH || !read_name(s, &name)) return false;
            enum Tag tag = depth == 1 && is(name, ITEM) ? TAG_ITEM : TAG_OTHER;
            if (!read_attributes(s, o, tag, &empty)) return false;
            if (!empty) open[depth++] = name;
        } else {
            uint32_t c;
            if (take(s, "]]>") || !value_char(s, false, &c)) return false;
        }
    }
    return true;
}

bool community_outfit_parse(const char *xml, size_t len, CommunityOutfit *out)
{
    if (!xml || !out || len > COMMUNITY_OUTFIT_XML_MAX) return false;
    Span s = {xml, xml + len};
    CommunityOutfit o;
    o.model = 0;
    o.item_count = 0;
    o.base = 0;
    o.has_base = o.has_name = o.has_author = false;
    for (size_t i = 0; i < COMMUNITY_OUTFIT_ITEM_MAX; ++i) o.items[i].hash = o.items[i].variant = 0;
    for (size_t i = 0; i < COMMUNITY_OUTFIT_LABEL_CAP; ++i) o.name[i] = o.author[i] = 0;
    bool empty;
    Span root;
    take(&s, "\xef\xbb\xbf");
    if (!declaration(&s) || !outside_root(&s) || !take(&s, "<") ||
        !read_name(&s, &root) || !is(root, OUTFIT) ||
        !read_attributes(&s, &o, TAG_OUTFIT, &empty) ||
        (!empty && !read_children(&s, &o, root)) ||
        !outside_root(&s) || s.p != s.end) return false;
    /* Field by field, as the garage codec does: a whole-struct assignment makes
     * clang emit a memcpy call, which the freestanding loader would have to provide. */
    out->model = o.model;
    out->item_count = o.item_count;
    out->base = o.base;
    out->has_base = o.has_base;
    out->has_name = o.has_name;
    out->has_author = o.has_author;
    for (size_t i = 0; i < COMMUNITY_OUTFIT_LABEL_CAP; ++i) {
        out->name[i] = o.name[i];
        out->author[i] = o.author[i];
    }
    for (size_t i = 0; i < COMMUNITY_OUTFIT_ITEM_MAX; ++i) out->items[i] = o.items[i];
    return true;
}

static void put(Writer *w, char c)
{
    if (w->dst) w->dst[w->n] = c;
    ++w->n;
}

static void literal(Writer *w, const char *s)
{
    while (*s) put(w, *s++);
}

static void hex(Writer *w, uint64_t n, unsigned digits)
{
    literal(w, "0x");
    while (digits--) put(w, "0123456789ABCDEF"[(n >> (4u * digits)) & 15u]);
}

/* Writes the attribute with its leading space and opening quote. Only the three
 * documented escapes are emitted, so a character an XML reader would normalize
 * (tab, newline, carriage return) cannot round-trip and makes the label invalid. */
static bool write_label(Writer *w, const char *name, const char *value)
{
    size_t len = 0;
    while (len < COMMUNITY_OUTFIT_LABEL_CAP && value[len]) ++len;
    if (len == COMMUNITY_OUTFIT_LABEL_CAP) return false;
    Span s = {value, value + len};
    literal(w, name);
    while (s.p != s.end) {
        uint32_t c;
        if (!read_utf8(&s, &c)) { ++s.p; c = '?'; }
        if (!xml_char(c) || c == '\t' || c == '\n' || c == '\r') return false;
        switch (c) {
        case '&': literal(w, "&amp;"); break;
        case '<': literal(w, "&lt;"); break;
        case '"': literal(w, "&quot;"); break;
        default: {
            char bytes[4];
            unsigned n = encode_utf8(bytes, c);
            for (unsigned i = 0; i < n; ++i) put(w, bytes[i]);
        }
        }
    }
    put(w, '"');
    return true;
}

static bool write_document(Writer *w, const CommunityOutfit *o)
{
    literal(w, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<!-- Leonida Outfit (XML_COMMUNITY.md). Share it: copy this file into /data/leonida/xml/outfits/ -->\n"
               "<Outfit version=\"1\"");
    if (o->has_name && !write_label(w, " name=\"", o->name)) return false;
    if (o->has_author && !write_label(w, " author=\"", o->author)) return false;
    literal(w, " model=\"");
    hex(w, o->model, 16);
    put(w, '"');
    if (o->has_base) {
        literal(w, " base=\"");
        hex(w, o->base, 8);
        put(w, '"');
    }
    literal(w, ">\n");
    for (size_t i = 0; i < o->item_count; ++i) {
        if (!o->items[i].hash) return false;
        literal(w, "  <Item hash=\"");
        hex(w, o->items[i].hash, 8);
        literal(w, "\" variant=\"");
        hex(w, o->items[i].variant, 8);
        literal(w, "\"/>\n");
    }
    literal(w, "</Outfit>\n");
    return true;
}

size_t community_outfit_write(const CommunityOutfit *preset, char *xml, size_t cap)
{
    if (!preset || !xml || !preset->model || preset->item_count > COMMUNITY_OUTFIT_ITEM_MAX)
        return 0;
    Writer measure = {0, 0};
    if (!write_document(&measure, preset) || cap <= measure.n) return 0;
    Writer w = {xml, 0};
    if (!write_document(&w, preset)) return 0;
    xml[w.n] = 0;
    return w.n;
}
