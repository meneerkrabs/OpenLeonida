/* Small headless reference raster. Presentation metadata has no GPU objects. */
#include "raster.h"
#include "storage.h"
#include <png.h>

typedef struct {
    int id;
    uint32_t pixels[AREA];
} Layer;
typedef struct {
    bool clip;
    uint8_t alpha[AREA];
} Mask;
typedef struct {
    Mask stack[9];
    int depth, overflow;
} Stack;
typedef struct {
    char path[64];
    int id, state;
    bool overlay;
    uint64_t when;
} Shot;
typedef struct {
    int id;
    VhPresentFn fn;
    void *ctx;
} Presenter;
static struct {
    uint32_t bg[AREA], frame[AREA];
    Layer layers[16], *recording, *phone;
    Stack masks[2];
    Shot shots[8];
    unsigned cursor;
    Presenter presenters[16];
    unsigned registered;
    bool queued, seen;
    uint64_t last;
} screen;
static Stack *stack(void)
{
    return &screen.masks[screen.recording != NULL];
}
static uint32_t *target(void)
{
    return screen.recording ? screen.recording->pixels : screen.frame;
}
static unsigned channel(uint32_t c, int s)
{
    return (c >> s) & 255;
}
static unsigned clamp(unsigned x)
{
    return x < 255 ? x : 255;
}
static uint32_t compose(uint32_t dst, uint32_t src, unsigned mask, bool premult)
{
    unsigned a = (src & 255) * mask / 255;
    uint32_t result = a + (dst & 255) * (255 - a) / 255;
    for (int s = 8; s <= 24; s += 8) {
        unsigned val = channel(src, s) * (premult ? mask : a) + channel(dst, s) * (255 - a);
        result |= clamp(val / 255) << s;
    }
    return result;
}
static unsigned alpha(int i)
{
    Stack *s = stack();
    return s->depth ? s->stack[s->depth].alpha[i] : 255;
}
void vw_paint(int i, uint32_t rgba)
{
    uint32_t *p = target() + i;
    *p = compose(*p, rgba, alpha(i), false);
}
void vw_add(int i, uint32_t rgba)
{
    if (stack()->depth) return;
    uint32_t *p = target() + i;
    unsigned a = *p & 255;
    uint32_t c = 0;
    for (int s = 8; s <= 24; s += 8) {
        unsigned k = clamp(channel(*p, s) + channel(rgba, s));
        if (a < k) a = k;
        c |= k << s;
    }
    *p = c | a;
}
void vw_canvas_reset(void)
{
    memset(&screen, 0, sizeof screen);
}
void vw_canvas_tick(uint64_t now)
{
    (void)now;
    memcpy(screen.frame, screen.bg, sizeof screen.bg);
    screen.recording = NULL;
    stack()->depth = stack()->overflow = 0;
}
bool vw_background(const uint32_t *pixels)
{
    if (!vw_idle_driver() || !pixels) return false;
    memcpy(screen.bg, pixels, sizeof screen.bg);
    return true;
}
bool vw_pixel(bool phone, unsigned x, unsigned y, uint32_t *out)
{
    if (!vw_idle_driver() || !out || x >= SIDE || y >= SIDE ||
        (phone && (!screen.phone || !phoneScreenOpen())))
        return false;
    *out = (phone ? screen.phone->pixels : screen.frame)[y * SIDE + x];
    return true;
}
static Mask *push(bool clip)
{
    Stack *s = stack();
    if (s->depth == 8) {
        ++s->overflow;
        return NULL;
    }
    Mask *m = &s->stack[s->depth + 1];
    m->clip = clip;
    for (int i = 0; i < AREA; i++) m->alpha[i] = alpha(i);
    ++s->depth;
    return m;
}
void beginMask(const uint8_t *grid, int w, int h)
{
    if (!vw_participant()) return;
    Mask *m = push(false);
    if (!m || !grid || w < 1 || w > 512 || h < 1 || h > 512) return;
    for (int i = 0; i < AREA; i++)
        m->alpha[i] = m->alpha[i] * grid[(i / SIDE * h / SIDE) * w + (i % SIDE * w / SIDE)] / 255;
}
void clipBegin(float x, float y, float w, float h)
{
    if (!vw_participant()) return;
    Mask *m = push(true);
    if (!m || !box(x, y, w, h)) return;
    for (int i = 0; i < AREA; i++) {
        float a = center(i % SIDE) - x, b = center(i / SIDE) - y;
        if (a < 0 || a >= w || b < 0 || b >= h) m->alpha[i] = 0;
    }
}
static void pop(bool clip)
{
    if (!vw_participant()) return;
    Stack *s = stack();
    if (s->overflow) {
        --s->overflow;
        return;
    }
    for (int i = s->depth; i > 0; i--) {
        if (s->stack[i].clip == clip) {
            s->depth = i - 1;
            return;
        }
        if (!clip) return;
    }
}
void endMask(void)
{
    pop(false);
}
void clipEnd(void)
{
    pop(true);
}
void drawRect(float x, float y, float w, float h, uint32_t color)
{
    if (!box(x, y, w, h) || !(color & 255)) return;
    for (int i = 0; i < AREA; i++) {
        float a = center(i % SIDE) - x, b = center(i / SIDE) - y;
        if (a >= 0 && a < w && b >= 0 && b < h) vw_paint(i, color);
    }
}
void drawGradient(float x, float y, float w, float h, uint32_t from, uint32_t to, int across, float radius,
                  float line)
{
    if (!box(x, y, w, h) || !coord(radius) || !coord(line)) return;
    float r = fminf(fmaxf(radius, 0), fminf(w, h) * .5f);
    for (int i = 0; i < AREA; i++) {
        float a = center(i % SIDE) - x, b = center(i / SIDE) - y;
        float dx = r - fminf(a, w - a), dy = r - fminf(b, h - b);
        float d = hypotf(fmaxf(dx, 0), fmaxf(dy, 0)) + fminf(fmaxf(dx, dy), 0) - r;
        if (d > 0 || (line > 0 && d < -line) || a < 0 || a >= w || b < 0 || b >= h) continue;
        float t = across ? a / w : b / h;
        uint32_t c = 0;
        for (int s = 0; s < 32; s += 8) c |= (uint32_t)(channel(from, s) * (1 - t) + channel(to, s) * t) << s;
        vw_paint(i, c);
    }
}
void drawBlur(float x, float y, float w, float h, float strength, uint32_t tint)
{
    if (!box(x, y, w, h) || !(strength >= 0 && strength <= 1)) return;
    int r = (int)ceilf(strength * 8);
    for (int i = 0; i < AREA; i++) {
        int a = i % SIDE, b = i / SIDE;
        if (center(a) < x || center(a) >= x + w || center(b) < y || center(b) >= y + h) continue;
        uint32_t avg = 0;
        for (int s = 0; s < 32; s += 8) {
            unsigned sum = 0, n = 0;
            for (int j = b - r; j <= b + r; j++)
                for (int k = a - r; k <= a + r; k++)
                    if ((unsigned)j < SIDE && (unsigned)k < SIDE) {
                        sum += channel(screen.bg[j * SIDE + k], s);
                        ++n;
                    }
            avg |= (sum / n) << s;
        }
        uint32_t *p = target() + i;
        *p = compose(*p, avg, alpha(i), true);
        vw_paint(i, tint);
    }
}
void drawPoly(const float *v, int n, uint32_t c)
{
    if (!vw_participant() || n < 3 || n > 64 || !v) return;
    for (int i = 0; i < n * 2; i++)
        if (!coord(v[i])) return;
    for (int i = 0; i < AREA; i++) {
        float x = center(i % SIDE), y = center(i / SIDE);
        bool in = false;
        for (int a = 0, b = 2 * n - 2; a < 2 * n; b = a, a += 2) {
            float ya = v[a + 1], yb = v[b + 1];
            if ((ya > y) != (yb > y) && x < v[a] + (y - ya) / (yb - ya) * (v[b] - v[a])) in = !in;
        }
        if (in) vw_paint(i, c);
    }
}
void drawLine(float a, float b, float x, float y, float width, uint32_t c)
{
    if (!coord(a) || !coord(b) || !coord(x) || !coord(y) || !coord(width)) return;
    float len = hypotf(x - a, y - b);
    if (!len) return;
    float k = fmaxf(width, 1.f / SIDE) * .5f, u = (y - b) / len * k, v = (x - a) / len * k;
    drawPoly((float[]){a - u, b + v, x - u, y + v, x + u, y - v, a + u, b - v}, 4, c);
}
static Layer *layer(int id)
{
    for (int i = 0; i < 16; i++)
        if (screen.layers[i].id == id) return &screen.layers[i];
    return NULL;
}
int layerBegin(int id)
{
    if (!vw_participant() || screen.recording) return -1;
    Layer *l = layer(id);
    if (!l) return -1;
    if (!id && !(id = vw_next_id())) return -1;
    *l = (Layer){.id = id};
    screen.recording = l;
    stack()->depth = stack()->overflow = 0;
    return id;
}
void layerEnd(void)
{
    if (vw_participant()) screen.recording = NULL;
}
void layerDraw(int id, float dx, float dy)
{
    Layer *l = vw_participant() && id ? layer(id) : NULL;
    if (!l || l == screen.recording || !(fabsf(dx) < 1 && fabsf(dy) < 1)) return;
    int x = (int)roundf(dx * SIDE), y = (int)roundf(dy * SIDE);
    for (int i = 0; i < AREA; i++) {
        int a = i % SIDE - x, b = i / SIDE - y;
        if ((unsigned)a < SIDE && (unsigned)b < SIDE) {
            uint32_t *p = target() + i;
            *p = compose(*p, l->pixels[b * SIDE + a], alpha(i), true);
        }
    }
}
void layerFree(int id)
{
    Layer *l = vw_participant() && id ? layer(id) : NULL;
    if (!l) return;
    if (l == screen.recording) layerEnd();
    if (l == screen.phone) screen.phone = NULL;
    l->id = 0;
}
BOOL phoneScreenShow(int id)
{
    if (!vw_participant()) return FALSE;
    phoneScreenOpen();
    Layer *l = id ? layer(id) : NULL;
    if (id && !l) return FALSE;
    screen.phone = l;
    return TRUE;
}
int captureScreen(const char *path, BOOL overlay)
{
    if (vw_storage_root() < 0 || !vw_text(path, 63, true) || strlen(path) <= 4 ||
        strcmp(path + strlen(path) - 4, ".png") || *path == '.' || strstr(path, "..") ||
        strspn(path, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") != strlen(path))
        return 0;
    for (int i = 0; i < 8; i++) {
        Shot *s = &screen.shots[screen.cursor++ % 8];
        if (s->id && !s->state) continue;
        *s = (Shot){.id = vw_next_id(), .overlay = overlay != 0, .when = vw_now()};
        strcpy(s->path, path);
        return s->id;
    }
    return 0;
}
int captureScreenState(int id)
{
    if (vw_participant() && id)
        for (int i = 0; i < 8; i++)
            if (screen.shots[i].id == id) return screen.shots[i].state;
    return -1;
}
bool vw_queue_present(void)
{
    if (!vw_idle_driver() || screen.queued) return false;
    screen.queued = true;
    return true;
}
int presentRegister(VhPresentFn fn, void *ctx)
{
    if (!vw_participant() || !fn || screen.registered == 16) return 0;
    int id = vw_next_id();
    if (id) screen.presenters[screen.registered++] = (Presenter){id, fn, ctx};
    return id;
}
BOOL presentUnregister(int id)
{
    if (!vw_participant() || !id) return FALSE;
    for (unsigned i = 0; i < screen.registered; ++i) {
        Presenter *p = &screen.presenters[i];
        if (p->id != id) continue;
        --screen.registered;
        memmove(p, p + 1, (screen.registered - i) * sizeof *p);
        return TRUE;
    }
    return FALSE;
}
BOOL presentSeen(void)
{
    return vw_participant() && screen.seen && vw_now() - screen.last < 2000;
}
static void present(void)
{
    if (!screen.queued) return;
    screen.queued = false;
    screen.seen = true;
    screen.last = vw_now();
    const VhPresent info = {.size = sizeof info, .width = SIDE, .height = SIDE};
    /* Snapshot identities, not callbacks. A cancellation takes effect now;
     * new registrations cannot consume a cancelled peer's turn. */
    unsigned count = screen.registered;
    int ids[16];
    for (unsigned i = 0; i < count; ++i) ids[i] = screen.presenters[i].id;
    for (unsigned i = 0; i < count; ++i)
        for (unsigned j = 0; j < screen.registered; ++j) {
            Presenter p = screen.presenters[j];
            if (p.id == ids[i]) {
                p.fn(&info, p.ctx);
                break;
            }
        }
}
void vw_canvas_commit(void)
{
    layerEnd();
    present();
    layerEnd();
    for (int j = 0; j < 8; j++) {
        Shot *s = &screen.shots[j];
        if (!s->id || s->state) continue;
        s->state = -1;
        if (vw_now() - s->when >= 10000) continue;
        uint8_t pixels[AREA * 4], png[AREA * 5];
        png_alloc_size_t bytes = sizeof png;
        for (int i = 0; i < AREA; i++) {
            uint32_t c = (s->overlay ? screen.frame : screen.bg)[i];
            unsigned a = c & 255;
            for (int k = 0; k < 3; k++) pixels[4 * i + k] = a ? clamp(channel(c, 24 - 8 * k) * 255 / a) : 0;
            pixels[4 * i + 3] = a;
        }
        png_image img = {
            .version = PNG_IMAGE_VERSION, .width = SIDE, .height = SIDE, .format = PNG_FORMAT_RGBA};
        if (png_image_write_to_memory(&img, png, &bytes, 0, pixels, 0, NULL) &&
            vw_file_write(s->path, png, bytes))
            s->state = 1;
        png_image_free(&img);
    }
}
