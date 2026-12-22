/* Pure data fixtures. A virtual install changes only the next fixture stream
 * inventory. Store swaps service explicit driver reads, never files. */
#include "raster.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    char path[64], name[64];
    VhStreamFile stream;
    bool installed;
} Pack;
enum Op { INSTALL, REMOVE, LIST };
typedef struct {
    int id, state;
    enum Op op;
    char input[64], output[1024];
} Job;
typedef struct {
    int id, reads;
    uint64_t offset;
    uint32_t stored, size;
    char store[96];
    uint8_t *data;
} Swap;
typedef struct {
    int kind, size, id;
} Thumb;
static struct {
    Pack packs[8];
    int count;
    Job jobs[256];
    Swap swaps[16];
    bool requested, ready;
    Thumb thumbs[8];
    int n;
    const char *catalog_error, *thumb_error;
} assets;
static const char *const kinds[] = {"vehicle", "weapon", "ped",   "clothing",
                                    "kit",     "part",   "paint", "shopitem"};
static const char *const keys[] = {"0000000000000001", "00000002", "0000000000000002", "00000001",
                                   "00000001",         "00000006", "0000000a",         "00000003"};
static int number(const char *kind)
{
    if (kind)
        for (int i = 0; i < 8; i++)
            if (!strcmp(kind, kinds[i])) return i;
    return -1;
}
static int message(const char *msg, char *out, int cap)
{
    if (!msg) msg = "";
    vw_copy_text(out, cap, msg);
    return (int)strlen(msg);
}
void vw_assets_reset(void)
{
    for (int i = 0; i < 16; ++i) free(assets.swaps[i].data);
    memset(&assets, 0, sizeof assets);
}
int catalogGet(const char *kind, char *out, int cap)
{
    if (!vw_participant()) return -1;
    int n = number(kind);
    if (n < 0) {
        assets.catalog_error = "unknown kind";
        return -1;
    }
    assets.catalog_error = NULL;
    assets.requested = true;
    if (!assets.ready) return 0;
    char buf[192];
    int len = snprintf(buf, sizeof buf,
                       "[{\"kind\":\"%s\",\"key\":\"%s\",\"id\":\"fixture_%s\",\"label\":\"00000000\","
                       "\"name\":\"Test %s\"%s}]",
                       kind, keys[n], kind, kind, n == 5 || n == 6 ? ",\"slot\":1" : "");
    if (out && cap > len) memcpy(out, buf, (size_t)len + 1);
    return len;
}
int catalogGetError(char *out, int cap)
{
    return message(vw_participant() ? assets.catalog_error : NULL, out, cap);
}
int thumbGet(const char *kind, const char *key, int size)
{
    if (!vw_participant()) return -1;
    int k = number(kind);
    assets.thumb_error = "unknown thumbnail or invalid size";
    if (k < 0 || k > 2 || !key || strcmp(keys[k], key) || size < 16 || size > 1024) return -1;
    assets.thumb_error = NULL;
    for (int i = 0; i < assets.n; i++) {
        Thumb *t = &assets.thumbs[i];
        if (t->kind == k && t->size == size) {
            if (t->id < 0) assets.thumb_error = "texture allocation failed";
            return t->id ? t->id : -2;
        }
    }
    if (assets.n == 8) {
        assets.thumb_error = "thumbnail limit";
        return -1;
    }
    assets.thumbs[assets.n++] = (Thumb){k, size, 0};
    return -2;
}
int thumbGetError(char *out, int cap)
{
    return message(vw_participant() ? assets.thumb_error : NULL, out, cap);
}
static void build(Thumb *t)
{
    int n = t->size;
    uint32_t *p = calloc((size_t)n * n, sizeof *p);
    if (!p) {
        t->id = -1;
        return;
    }
    for (int y = n / 4; y < 3 * n / 4; y++)
        for (int x = n / 4; x < 3 * n / 4; x++) p[n * y + x] = 0xff000000u | (0xffu << (8 * t->kind));
    t->id = createTextureFromPixels(p, n, n);
    free(p);
}
static Swap *swap(int id)
{
    if (vw_participant())
        for (int i = 0; i < 16; i++)
            if (assets.swaps[i].id == id) return &assets.swaps[i];
    return NULL;
}
int textureSwapAdd(const char *store, uint64_t offset, uint32_t stored, uint32_t size, const void *bytes)
{
    Swap *s = swap(0);
    if (!s || !bytes || !size || size > 1024 * 1024 || !stored || offset > UINT64_MAX - stored ||
        (store && (!*store || !vw_text(store, 95, true))))
        return 0;
    int id = vw_next_id();
    if (!id) return 0;
    uint8_t *p = malloc(size);
    if (!p) return 0;
    memcpy(p, bytes, size);
    *s = (Swap){.id = id, .offset = offset, .stored = stored, .size = size, .data = p};
    if (store) strcpy(s->store, store);
    return id;
}
BOOL textureSwapRemove(int id)
{
    Swap *s = id ? swap(id) : NULL;
    if (!s) return FALSE;
    free(s->data);
    *s = (Swap){0};
    return TRUE;
}
int textureSwapReads(int id)
{
    Swap *s = id ? swap(id) : NULL;
    return s ? s->reads : -1;
}
int textureReplace(const char *store, uint64_t key, const char *path)
{
    if (!store || !*store || !key) return 0;
    int tex = createTexture(path), w, h;
    if (!getImageInfo(tex, &w, &h, NULL, NULL) || w > 512 || h > 512) return 0;
    unsigned bytes = (unsigned)(4 * w * h);
    uint8_t *p = malloc(bytes);
    int id = vw_rgba(tex, p, bytes) ? textureSwapAdd(store, key, bytes, bytes, p) : 0;
    free(p);
    return id;
}
bool vw_store_read(const char *store, uint64_t offset, uint32_t stored, void *out, uint32_t size)
{
    if (!vw_idle_driver() || !out || !store) return false;
    Swap *best = NULL;
    for (int i = 0; i < 16; i++) {
        Swap *s = &assets.swaps[i];
        if (!s->id || s->offset != offset || s->stored != stored || s->size != size ||
            (*s->store && strcmp(s->store, store)))
            continue;
        if (!best || best->id < s->id) best = s;
    }
    if (!best) return false;
    memcpy(out, best->data, size);
    if (best->reads < INT_MAX) ++best->reads;
    return true;
}
bool vw_manifest(const char *path, const char *name, const VhStreamFile *stream)
{
    if (!vw_idle_driver() || !stream || !memchr(stream->name, 0, sizeof stream->name) || !stream->type ||
        !vw_text(path, 63, true) || !*path || !vw_text(name, 63, true) || !*name || strpbrk(name, "\"\\") ||
        assets.count == 8)
        return false;
    for (int i = 0; i < assets.count; i++)
        if (!strcmp(assets.packs[i].path, path) || !strcmp(assets.packs[i].name, name)) return false;
    Pack *p = &assets.packs[assets.count++];
    strcpy(p->path, path);
    strcpy(p->name, name);
    p->stream = *stream;
    return true;
}
int streamFiles(uint32_t type, VhStreamFile *out, int cap)
{
    if (!vw_participant() || !assets.count || cap < 0 || (cap && !out)) return -1;
    int n = 0;
    for (int i = 0; i < assets.count; i++) {
        Pack *p = &assets.packs[i];
        if (!p->installed || (type && p->stream.type != type)) continue;
        if (n < cap) out[n] = p->stream;
        ++n;
    }
    return n;
}
static Job *job(int id)
{
    if (vw_participant() && id > 0)
        for (int i = 0; i < 256; i++)
            if (assets.jobs[i].id == id) return &assets.jobs[i];
    return NULL;
}
static int enqueue(enum Op op, const char *arg)
{
    if (!vw_participant() || !vw_text(arg, 63, true)) return 0;
    Job *slot = NULL;
    for (int i = 0; i < 256; i++) {
        Job *j = &assets.jobs[i];
        if (!j->id) {
            slot = j;
            break;
        }
        if ((j->state == VH_RPFMOD_DONE || j->state == VH_RPFMOD_FAILED) && (!slot || j->id < slot->id))
            slot = j;
    }
    if (!slot) return 0;
    *slot = (Job){.id = vw_next_id(), .op = op, .state = VH_RPFMOD_QUEUED};
    strcpy(slot->input, arg);
    return slot->id;
}
int rpfModInstall(const char *path)
{
    return enqueue(INSTALL, path);
}
int rpfModUninstall(const char *name)
{
    return enqueue(REMOVE, name);
}
int rpfModList(void)
{
    return enqueue(LIST, "");
}
int rpfModJobState(int id)
{
    Job *j = job(id);
    return j ? j->state : VH_RPFMOD_UNKNOWN;
}
int rpfModJobOutput(int id, char *out, int cap)
{
    Job *j = job(id);
    return j ? message(j->output, out, cap) : -1;
}
int rpfModInfo(char *out, int cap)
{
    return message(vw_participant() ? "offline fixture\ngame: none\nmods: memory\nloader: none" : NULL, out,
                   cap);
}
static void finish(Job *j)
{
    j->state = VH_RPFMOD_DONE;
    for (int i = 0; i < assets.count; i++) {
        Pack *p = &assets.packs[i];
        if (j->op == LIST) {
            if (!p->installed) continue;
            size_t n = strlen(j->output);
            snprintf(j->output + n, sizeof j->output - n, "{\"name\":\"%s\"}\n", p->name);
        } else if (!strcmp(j->input, j->op == INSTALL ? p->path : p->name) &&
                   (p->installed || j->op == INSTALL)) {
            p->installed = j->op == INSTALL;
            strcpy(j->output, p->installed ? "staged in memory" : "removed from memory");
            return;
        }
    }
    if (j->op != LIST) {
        j->state = VH_RPFMOD_FAILED;
        strcpy(j->output, "unknown fixture manifest");
    }
}
void vw_assets_tick(uint64_t now)
{
    (void)now;
    assets.ready = assets.requested;
    for (int i = 0; i < assets.n; i++)
        if (!assets.thumbs[i].id) build(&assets.thumbs[i]);
    Job *next = NULL;
    for (int i = 0; i < 256; i++) {
        Job *j = &assets.jobs[i];
        if (j->state == VH_RPFMOD_RUNNING) {
            finish(j);
            return;
        }
        if (j->id && j->state == VH_RPFMOD_QUEUED && (!next || j->id < next->id)) next = j;
    }
    if (next) next->state = VH_RPFMOD_RUNNING;
}
