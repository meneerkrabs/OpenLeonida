/* Freestanding MDSL v1. Read fields as bytes, not packed struct casts. */
#include "menudsl.h"

enum { HEADER = 16, PAGE = 6, ROW = 10, WORD = 4, TEXT_LIMIT = 120 };

static uint16_t u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t u32(const uint8_t *p)
{
    return u16(p) | ((uint32_t)u16(p + 2) << 16);
}

static int valid_pool(const uint8_t *s, unsigned bytes)
{
    unsigned length = 0;
    for (unsigned i = 0; i < bytes; ++i) {
        if (!s[i]) {
            if (!length) return 0;
            length = 0;
        } else if (s[i] < 32 || s[i] > 126 || ++length > TEXT_LIMIT) {
            return 0;
        }
    }
    return length == 0;
}

static const char *text(const md_menu *m, unsigned offset)
{
    if (offset >= m->string_bytes || (offset && m->strings[offset - 1])) return NULL;
    return (const char *)(m->strings + offset);
}

static int valid_action(const md_row *r, unsigned pages)
{
    unsigned n = r->argc;
    uint32_t a = r->args[0], b = r->args[1];
    switch (r->op) {
    case MD_NEEDS_NEW_ACTION: case MD_DISABLED: case MD_VIEW_ONLY:
    case MD_TOGGLE: case MD_SLIDER: case MD_CHOICE:
    case MD_OWNER_ACTION: case MD_OWNER_LINK: case MD_OWNER_BROWSER: case MD_OWNER_STATUS:
        return !n;
    case MD_SUBMENU:     return n == 1 && a < pages;
    case MD_TELEPORT:    return n == 1 && a <= 5;
    case MD_SPAWN:       return n == 1 && a <= 75;
    case MD_SET_STAT:    return n == 1 && a == 0;
    case MD_GIVE_WEAPON: return n == 1 && a <= 1;
    case MD_RUN_SCRIPT:  return n == 1 && a <= 4 && r->when == MD_SCRIPTS_ENABLED;
    case MD_WEATHER:     return n == 1 && a <= 13;
    case MD_NOTIFY:      return n == 1 && a >= 1 && a <= 10;
    case MD_INTERIOR:    return n == 2 && a <= 1 && (b == 255 || b <= (a ? 7u : 11u));
    case MD_NATIVE_CALL:
        if (r->hash == UINT64_C(0xECE1B51627A201A3)) return !n;
        return r->hash == UINT64_C(0x04D21127C5AD3A60) && n == 4 &&
               a < 24 && b < 60 && r->args[2] < 60 && !r->args[3];
    default: return 0;
    }
}

static int decode(const md_menu *m, const uint8_t *p, md_row *r)
{
    unsigned config = u16(p + 2), first = u16(p + 4), n = p[8];
    r->key = text(m, u16(p));
    r->config = config == 0xffff ? NULL : text(m, config);
    r->op = p[6];
    r->when = p[7];
    if (!r->key || (config != 0xffff && !r->config) || r->when > MD_SCRIPTS_ENABLED ||
        p[9] || first + n > m->word_count) return 0;
    const uint8_t *w = m->words + WORD * first;
    r->hash = 0;
    if (r->op == MD_NATIVE_CALL) {
        if (n < 2) return 0;
        r->hash = u32(w) | ((uint64_t)u32(w + WORD) << 32);
        w += 2 * WORD;
        n -= 2;
    }
    if (n > MD_MAX_ARGS) return 0;
    r->argc = (uint8_t)n;
    for (unsigned i = 0; i < MD_MAX_ARGS; ++i)
        r->args[i] = i < n ? u32(w + i * WORD) : 0;
    return valid_action(r, m->page_count);
}

int md_open(md_menu *out, const uint8_t *blob, size_t size)
{
    if (!out) return 0;
    *out = (md_menu){0};
    if (!blob || size < HEADER || size > MD_MAX_BYTES ||
        blob[0] != 'M' || blob[1] != 'D' || blob[2] != 'S' || blob[3] != 'L' ||
        u16(blob + 4) != 1 || u32(blob + 12) != size) return 0;
    unsigned pages = u16(blob + 6), rows = u16(blob + 8), words = u16(blob + 10);
    if (!pages || pages > 256 || rows < pages || rows > 2048) return 0;
    /* Counts are u16, so even the maximum layout fits in 32 bits. Establish
     * the entire span before forming any pointers into variable sections. */
    size_t start = HEADER + PAGE * pages + ROW * rows + WORD * words;
    if (start >= size) return 0;
    md_menu m;
    m.pages = blob + HEADER;
    m.rows = m.pages + PAGE * pages;
    m.words = m.rows + ROW * rows;
    m.strings = blob + start;
    m.page_count = (uint16_t)pages;
    m.row_count = (uint16_t)rows;
    m.word_count = (uint16_t)words;
    m.string_bytes = (uint16_t)(size - start);
    if (!valid_pool(m.strings, m.string_bytes)) return 0;

    /* Both partitions must be contiguous, ordered and exhaustive. */
    unsigned next = 0;
    for (unsigned i = 0; i < pages; ++i) {
        const uint8_t *p = m.pages + PAGE * i;
        if (!text(&m, u16(p)) || u16(p + 2) != next || !u16(p + 4)) return 0;
        next += u16(p + 4);
        if (next > rows) return 0;
    }
    if (next != rows) return 0;
    next = 0;
    for (unsigned i = 0; i < rows; ++i) {
        const uint8_t *p = m.rows + ROW * i;
        md_row row;
        if (u16(p + 4) != next || !decode(&m, p, &row)) return 0;
        next += p[8];
    }
    if (next != words) return 0;
    *out = m;
    return 1;
}

int md_page_at(const md_menu *m, unsigned page, md_page *out)
{
    if (!m || !m->pages || !out || page >= m->page_count) return 0;
    const uint8_t *p = m->pages + PAGE * page;
    out->name = text(m, u16(p));
    out->count = u16(p + 4);
    return out->name != NULL;
}

int md_row_at(const md_menu *m, unsigned page, unsigned index, md_row *out)
{
    md_page info;
    if (!out || !md_page_at(m, page, &info) || index >= info.count) return 0;
    unsigned row = u16(m->pages + PAGE * page + 2) + index;
    out->page = info.name;
    return row < m->row_count && decode(m, m->rows + ROW * row, out);
}

int md_visible(const md_row *row, md_env env)
{
    if (!row) return 0;
    switch (row->when) {
    case MD_ALWAYS:          return 1;
    case MD_ON_FOOT:         return !env.in_vehicle;
    case MD_IN_VEHICLE:      return env.in_vehicle != 0;
    case MD_SCRIPTS_ENABLED: return env.scripts_enabled != 0;
    default:                 return 0;
    }
}

int md_dispatch(const md_menu *m, unsigned page, unsigned index, md_env env,
                const md_handlers *handlers, void *ctx)
{
    md_row row;
    if (!handlers || !md_row_at(m, page, index, &row) || !md_visible(&row, env) ||
        row.op == MD_NEEDS_NEW_ACTION || row.op == MD_OWNER_STATUS || row.op == MD_DISABLED ||
        row.op == MD_VIEW_ONLY || row.op >= MD_OP_COUNT) return 0;
    md_handler fn = handlers->by_op[row.op];
    return fn && fn(ctx, &row);
}
