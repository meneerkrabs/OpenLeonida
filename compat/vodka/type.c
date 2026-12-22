/* Original three-by-five test face, not a game font. The sample atlas exposes
 * A and a square icon. SDF values are distances to the union of ink boxes. */
#include "raster.h"
#include <stdlib.h>
#include <strings.h>

typedef struct {
    int weight;
    bool italic;
} Face;
typedef struct {
    float em;
    int size, pad, id;
    bool single, sdf;
} Atlas;
typedef struct {
    uint64_t when;
    char line[128];
} Notice;
static struct {
    Atlas atlas[12];
    int n;
    Face faces[64];
    int fonts;
    VhTextStyle style[256];
    int count;
    Notice notices[5];
    int next;
} type;
void vw_type_reset(void)
{
    memset(&type, 0, sizeof type);
}
static bool known(const char *s)
{
    return s && !strcasecmp(s, "fixture");
}
static bool single(const char *s)
{
    return s && *s;
}
static float sdf_size(const char *s)
{
    return single(s) ? 48 : 32;
}
static Atlas *lookup(const char *font, float em, bool sdf)
{
    if (!vw_participant() || (single(font) && !known(font))) return NULL;
    for (int i = 0; i < type.n; i++) {
        Atlas *a = &type.atlas[i];
        if (a->single == single(font) && a->em == em && a->sdf == sdf) return a;
    }
    return NULL;
}
static int ask(const char *font, float em, bool sdf, int *id, int *w, int *h)
{
    if (!vw_participant() || !(em >= 8 && em <= 512) || (single(font) && !known(font))) return -1;
    Atlas *a = lookup(font, em, sdf);
    if (!a) {
        if (type.n == 12) return -1;
        int pad = sdf ? (int)em / 8 : 0;
        type.atlas[type.n++] = (Atlas){em, (int)ceilf(em) + 2 * pad, pad, 0, single(font), sdf};
        return 0;
    }
    if (a->id <= 0) return a->id;
    if (id) *id = a->id;
    if (w) *w = a->size * (1 + (!sdf && !a->single));
    if (h) *h = a->size;
    return 1;
}
static int error(const char *font, float em, bool sdf, char *out, int cap)
{
    if (!(em >= 8 && em <= 512)) return -1;
    Atlas *a = lookup(font, em, sdf);
    const char *reason = single(font) && !known(font) ? "unknown fixture font"
                         : (a && a->id < 0) || (vw_participant() && !a && type.n == 12) ? "atlas capacity"
                                                                                        : "";
    vw_copy_text(out, cap, reason);
    return (int)strlen(reason);
}
static const char *bits(unsigned ch)
{
    static const char *const letters[] = {"25755", "65656", "34443", "65556", "74647", "74644", "34553",
                                          "55755", "72227", "11152", "55655", "44447", "57755", "57555",
                                          "25552", "65644", "25573", "65655", "34216", "72222", "55557",
                                          "55552", "55775", "55255", "55222", "71247"};
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    return ch >= 'A' && ch <= 'Z' ? letters[ch - 'A'] : ch == ' ' ? "00000" : "75557";
}
static float distance_a(float x, float y, float em)
{
    float best = em;
    for (int row = 0; row < 5; row++)
        for (int col = 0; col < 3; col++)
            if ((bits('A')[row] - '0') & (4 >> col)) {
                float dx = fabsf(x - (col + 1.5f) * em / 5) - em / 10;
                float dy = fabsf(y - (row + .5f) * em / 5) - em / 10;
                best = fminf(best, hypotf(fmaxf(dx, 0), fmaxf(dy, 0)) + fminf(fmaxf(dx, dy), 0));
            }
    return best;
}
void vw_type_tick(uint64_t now)
{
    (void)now;
    for (int i = 0; i < type.n; i++) {
        Atlas *a = &type.atlas[i];
        if (a->id) continue;
        int h = a->size, w = h * (1 + (!a->single && !a->sdf));
        uint32_t *p = calloc((size_t)w * h, sizeof *p);
        if (!p) {
            a->id = -1;
            continue;
        }
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float d = x < h ? distance_a(x + .5f - a->pad, y + .5f - a->pad, a->em) : -1;
                float coverage = a->pad ? fminf(1, fmaxf(0, .5f - d / (2 * a->pad))) : (float)(d <= 0);
                p[y * w + x] = (uint32_t)(coverage * 255) * 0x01010101u;
            }
        a->id = createTextureFromPixels(p, w, h);
        free(p);
    }
}
int gameAtlas(int *id, int *w, int *h, float *em)
{
    int state = ask(NULL, 32, false, id, w, h);
    if (state == 1 && em) *em = 32;
    return state;
}
int gameAtlasError(char *out, int cap)
{
    return error(NULL, 32, false, out, cap);
}
int gameAtlasAt(const char *font, float em, int *id, int *w, int *h)
{
    return ask(font, em, false, id, w, h);
}
int gameAtlasAtError(const char *font, float em, char *out, int cap)
{
    return error(font, em, false, out, cap);
}
int gameAtlasSdf(const char *font, int *id, int *w, int *h, float *em, float *spread)
{
    float size = sdf_size(font);
    int state = ask(font, size, true, id, w, h);
    if (state == 1) {
        if (em) *em = size;
        if (spread) *spread = size / 8;
    }
    return state;
}
int gameAtlasSdfError(const char *font, char *out, int cap)
{
    return error(font, sdf_size(font), true, out, cap);
}
static bool place(Atlas *a, bool icon, VhAtlasPlace *out)
{
    if (!a || a->id <= 0 || !out) return false;
    *out = (VhAtlasPlace){icon ? a->size : 0, 0, a->size, a->size, a->pad, a->pad + a->em, a->em};
    return true;
}
BOOL gameAtlasAtGlyph(const char *atlas, float em, const char *font, uint32_t code, VhAtlasPlace *out)
{
    return known(font) && code == 'A' && place(lookup(atlas, em, false), false, out);
}
BOOL gameAtlasSdfGlyph(const char *atlas, const char *font, uint32_t code, VhAtlasPlace *out)
{
    return known(font) && code == 'A' && place(lookup(atlas, sdf_size(atlas), true), false, out);
}
BOOL gameAtlasGlyph(const char *font, uint32_t code, VhAtlasPlace *out)
{
    return gameAtlasAtGlyph(NULL, 32, font, code, out);
}
BOOL gameAtlasAtIcon(float em, const char *name, VhAtlasPlace *out)
{
    return name && !strcmp(name, "square") && place(lookup(NULL, em, false), true, out);
}
BOOL gameAtlasIcon(const char *name, VhAtlasPlace *out)
{
    return gameAtlasAtIcon(32, name, out);
}
BOOL gameAtlasIconName(int i, char *name, int cap)
{
    VhAtlasPlace g;
    if (i || !gameAtlasIcon("square", &g)) return FALSE;
    vw_copy_text(name, cap, "square");
    return TRUE;
}
BOOL gameAtlasFont(int i, char *name, int cap, float *asc, float *desc)
{
    VhAtlasPlace g;
    if (i || !gameAtlasGlyph("Fixture", 'A', &g)) return FALSE;
    vw_copy_text(name, cap, "Fixture");
    if (asc) *asc = 32;
    if (desc) *desc = 0;
    return TRUE;
}
int createFont(const char *family, int weight, BOOL italic)
{
    if (!vw_participant() || !known(family) || weight < 0 || weight > 999) return -1;
    if (!weight) weight = 400;
    for (int i = 0; i < type.fonts; i++)
        if (type.faces[i].weight == weight && type.faces[i].italic == !!italic) return i + 64;
    if (type.fonts == 64) return -1;
    type.faces[type.fonts] = (Face){weight, !!italic};
    return 64 + type.fonts++;
}
static Face face(int id)
{
    return id >= 64 && id < 64 + type.fonts ? type.faces[id - 64] : (Face){400, false};
}
static float advance(float size, int font)
{
    return size * (face(font).weight >= 600 ? .9f : .8f);
}
float getTextWidthFont(const char *s, float size, int font)
{
    if (!vw_participant() || !vw_text(s, 256, false) || !(size > 0) || !coord(size)) return 0;
    int count = 0;
    for (; *s; s++)
        if ((*s & 0xc0) != 0x80) count++;
    return count * advance(size, font);
}
float getTextWidth(const char *s, float size)
{
    return getTextWidthFont(s, size, 0);
}
void drawTextFont(const char *s, float x, float y, float size, uint32_t color, int align, int font)
{
    float width = getTextWidthFont(s, size, font);
    if (!width || !coord(x) || !coord(y)) return;
    x -= align == 1 ? width / 2 : align == 2 ? width : 0;
    Face f = face(font);
    for (; *s; s++) {
        if ((*s & 0xc0) == 0x80) continue;
        const char *rows = bits((unsigned char)*s);
        for (int r = 0; r < 5; r++)
            for (int j = 0; j < 3; j++)
                if ((rows[r] - '0') & (4 >> j))
                    drawRect(x + (j + (f.italic ? (4 - r) * .15f : 0)) * size / 5, y + r * size / 5,
                             size * (f.weight >= 600 ? .25f : .2f), size / 5, color);
        x += advance(size, font);
    }
}
void drawText(const char *s, float x, float y, float size, uint32_t color, int align)
{
    drawTextFont(s, x, y, size, color, align, 0);
}
int textStyleCreate(const VhTextStyle *s)
{
    if (!vw_participant() || !s || s->size < 8) return -1;
    VhTextStyle copy = {0};
    size_t n = s->size < sizeof copy ? s->size : sizeof copy;
    memcpy(&copy, s, n - n % 4);
    copy.size = sizeof copy;
    for (int i = 0; i < type.count; i++)
        if (!memcmp(&copy, &type.style[i], sizeof copy)) return i;
    if (type.count == 256) return -1;
    type.style[type.count] = copy;
    return type.count++;
}
static void styled(const char *font, const char *s, float x, float y, float w, float h, int id)
{
    if (!vw_participant() || id < 0 || id >= type.count || !coord(w) || !coord(h) || !coord(x) || !coord(y))
        return;
    VhTextStyle st = type.style[id];
    float size = st.textSize;
    float width = getTextWidthFont(s, size, st.font);
    if (!width) return;
    if (st.fit == VH_TEXT_SHRINK && w > 0 && width > w) size *= w / width;
    float offset = (w > 0 ? w : 0) - getTextWidthFont(s, size, st.font);
    if (w > 0 && h > 0) clipBegin(x, y, w, h);
    x += st.align == 1 ? offset / 2 : st.align == 2 ? offset : 0;
    if (!font)
        drawTextFont(s, x, y, size, st.rgba, 0, st.font);
    else {
        int tex;
        float spread;
        VhAtlasPlace g;
        if (gameAtlasSdf(font, &tex, NULL, NULL, NULL, &spread) == 1)
            for (; *s; s++) {
                if ((*s & 0xc0) == 0x80) continue;
                if (gameAtlasSdfGlyph(font, font, (unsigned char)*s, &g))
                    drawImagePartSdf(tex, g.x, g.y, g.w, g.h, x, y, size, size, st.rgba, spread);
                x += size;
            }
    }
    if (w > 0 && h > 0) clipEnd();
}
void drawTextStyled(const char *s, float x, float y, float w, float h, int id)
{
    styled(NULL, s, x, y, w, h, id);
}
void drawGameText(const char *font, const char *s, float x, float y, float w, float h, int id)
{
    if (known(font)) styled(font, s, x, y, w, h, id);
}
void showNotification(const char *s)
{
    if (!vw_participant() || !vw_text(s, 127, true) || !*s) return;
    Notice *n = &type.notices[type.next];
    n->when = vw_now();
    strcpy(n->line, s);
    type.next = (type.next + 1) % 5;
}
void vw_type_commit(void)
{
    layerEnd();
    for (int i = 0; i < 5; i++) {
        Notice *n = &type.notices[(type.next + 4 - i) % 5];
        if (!*n->line || vw_now() - n->when >= 3000) continue;
        float y = .87f - i * .15f;
        drawRect(.5f, y, .5f, .13f, 0x202020ee);
        drawText(n->line, .52f, y, .1f, 0xffffffff, 0);
    }
}
