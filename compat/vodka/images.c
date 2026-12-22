#include "raster.h"
#include "storage.h"
#include <stdlib.h>
#include <png.h>

typedef struct {
    int w, h;
    uint32_t *data;
} Pixels;
typedef struct {
    int id;
    char path[64];
    Pixels image, next;
} Texture;
static Texture textures[64];
static bool valid(int w, int h)
{
    return w > 0 && w <= 1024 && h > 0 && h <= 1024;
}
static Texture *lookup(int id)
{
    if (vw_participant())
        for (unsigned i = 0; i < 64; i++)
            if (textures[i].id == id) return &textures[i];
    return NULL;
}
void vw_images_reset(void)
{
    for (int i = 0; i < 64; i++) {
        free(textures[i].image.data);
        free(textures[i].next.data);
    }
    memset(textures, 0, sizeof textures);
}
void vw_images_tick(uint64_t now)
{
    (void)now;
    for (int i = 0; i < 64; i++) {
        Texture *t = &textures[i];
        if (t->next.data) {
            free(t->image.data);
            t->image = t->next;
            t->next = (Pixels){0};
        }
    }
}
static bool decode(Texture *t)
{
    if (t->image.data) return true;
    uint8_t *file = malloc(VW_FILE_LIMIT);
    size_t bytes;
    png_image img = {.version = PNG_IMAGE_VERSION};
    if (file && vw_file_read(t->path, file, VW_FILE_LIMIT, &bytes) &&
        png_image_begin_read_from_memory(&img, file, bytes) && img.width <= 1024 && img.height <= 1024) {
        img.format = PNG_FORMAT_BGRA;
        uint32_t *pixels = malloc(PNG_IMAGE_SIZE(img));
        if (pixels && png_image_finish_read(&img, NULL, pixels, 0, NULL)) {
            for (unsigned i = 0; i < img.width * img.height; i++) {
                uint32_t c = pixels[i], a = c >> 24;
                pixels[i] = a << 24;
                for (int s = 0; s < 24; s += 8) pixels[i] |= (((c >> s) & 255) * a / 255) << s;
            }
            t->image = (Pixels){(int)img.width, (int)img.height, pixels};
        } else
            free(pixels);
    }
    png_image_free(&img);
    free(file);
    return t->image.data != NULL;
}
static Texture *loaded(int id)
{
    Texture *t = id > 0 ? lookup(id) : NULL;
    return t && decode(t) ? t : NULL;
}
int createTexture(const char *path)
{
    if (!vw_participant() || !vw_text(path, 63, true) || strlen(path) <= 4 ||
        strcmp(path + strlen(path) - 4, ".png"))
        return -1;
    for (int i = 0; i < 64; i++)
        if (!strcmp(path, textures[i].path)) return textures[i].id;
    Texture *t = lookup(0);
    if (!t || !(t->id = vw_next_id())) return -1;
    strcpy(t->path, path);
    if (!decode(t)) {
        *t = (Texture){0};
        return -1;
    }
    return t->id;
}
static bool copy(Pixels *dst, const uint32_t *data, int w, int h)
{
    if (!data || !valid(w, h)) return false;
    size_t bytes = w * h * sizeof *data;
    uint32_t *p = malloc(bytes);
    if (!p) return false;
    memcpy(p, data, bytes);
    free(dst->data);
    *dst = (Pixels){w, h, p};
    return true;
}
int createTextureFromPixels(const uint32_t *data, int w, int h)
{
    Texture *t = lookup(0);
    int id = t ? vw_next_id() : 0;
    if (!id || !copy(&t->image, data, w, h)) return -1;
    return t->id = id;
}
BOOL setTexturePixels(int id, const uint32_t *data, int w, int h)
{
    Texture *t = id > 0 ? lookup(id) : NULL;
    return t && !*t->path && copy(&t->next, data, w, h);
}
void releaseTexture(int id)
{
    Texture *t = lookup(id);
    if (t && *t->path) {
        free(t->image.data);
        t->image.data = NULL;
    }
}
void preloadTextures(const int *ids, int n)
{
    if (ids)
        for (int i = 0; i < n && i < 64; i++) loaded(ids[i]);
}
BOOL getImageInfo(int id, int *w, int *h, int *frames, int *ms)
{
    Texture *t = loaded(id);
    if (!t) return FALSE;
    if (w) *w = t->image.w;
    if (h) *h = t->image.h;
    if (frames) *frames = 1;
    if (ms) *ms = 0;
    return TRUE;
}
static void blit(int id, float sx, float sy, float sw, float sh, float x, float y, float w, float h,
                 float opacity, uint32_t tint, bool add, float spread)
{
    Texture *t = loaded(id);
    if (!t || !box(sx, sy, sw, sh) || !coord(h) || !(opacity > 0 && opacity <= 1)) return;
    if (h <= 0) h = w * sh / sw;
    if (!box(x, y, w, h)) return;
    Pixels p = t->image;
    for (int i = 0; i < AREA; i++) {
        float u = (center(i % SIDE) - x) / w, v = (center(i / SIDE) - y) / h;
        if (u < 0 || u >= 1 || v < 0 || v >= 1) continue;
        float a = sx + u * sw, b = sy + v * sh;
        if (a < 0 || b < 0 || a >= p.w || b >= p.h) continue;
        uint32_t c = p.data[(int)b * p.w + (int)a];
        unsigned alpha = c >> 24;
        if (spread > 0) {
            float coverage = fminf(1, fmaxf(0, .5f + (alpha / 255.f - .5f) * 2 * spread));
            vw_paint(i, (tint & 0xffffff00u) | (uint32_t)((tint & 255) * coverage));
        } else if (add) {
            uint32_t glow = 0;
            for (int s = 8; s < 32; s += 8) {
                unsigned k = ((c >> (s - 8)) & 255) * ((tint >> s) & 255) * (tint & 255) / (255 * 128);
                glow |= (k > 255 ? 255u : k) << s;
            }
            vw_add(i, glow);
        } else if (alpha) {
            uint32_t rgba = (uint32_t)(alpha * opacity);
            for (int s = 0; s < 24; s += 8) {
                unsigned k = ((c >> s) & 255) * 255 / alpha;
                rgba |= (k > 255 ? 255u : k) << (s + 8);
            }
            vw_paint(i, rgba);
        }
    }
}
void drawImagePart(int id, float sx, float sy, float sw, float sh, float x, float y, float w, float h,
                   float opacity)
{
    blit(id, sx, sy, sw, sh, x, y, w, h, opacity, 0, false, 0);
}
void drawImagePartSdf(int id, float sx, float sy, float sw, float sh, float x, float y, float w, float h,
                      uint32_t c, float spread)
{
    if (h > 0 && coord(spread) && spread > 0) blit(id, sx, sy, sw, sh, x, y, w, h, 1, c, false, spread);
}
void drawImage(int id, float x, float y, float w, float h, float opacity)
{
    Texture *t = loaded(id);
    if (t) drawImagePart(id, 0, 0, t->image.w, t->image.h, x, y, w, h, opacity);
}
void drawImageFrame(int id, int frame, float x, float y, float w, float h, float opacity)
{
    if (frame >= 0) drawImage(id, x, y, w, h, opacity);
}
void drawImageAdd(int id, float x, float y, float w, float h, uint32_t tint)
{
    Texture *t = loaded(id);
    if (t && h > 0) blit(id, 0, 0, t->image.w, t->image.h, x, y, w, h, 1, tint, true, 0);
}
bool vw_rgba(int id, unsigned char *out, size_t bytes)
{
    Texture *t = loaded(id);
    if (!t || !out || bytes != (size_t)t->image.w * t->image.h * 4) return false;
    for (size_t i = 0; i < bytes / 4; i++) {
        uint32_t c = t->image.data[i];
        out[4 * i] = c >> 16;
        out[4 * i + 1] = c >> 8;
        out[4 * i + 2] = c;
        out[4 * i + 3] = c >> 24;
    }
    return true;
}
