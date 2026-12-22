/* Mono, one sample per host millisecond. No files, decoders or OS output. */
#include "world.h"
#include <wchar.h>

typedef struct {
    wchar_t path[96];
    int16_t data[4096];
    int n;
} Clip;
typedef struct {
    int id;
    Clip *clip;
    Vector3 at;
    float range, volume, gain;
    bool loop;
    uint64_t start, played;
} Voice;
typedef struct {
    uint32_t key;
    char name[64];
    uint64_t icon;
    Clip *tracks[16];
    int n;
} Station;
static struct {
    Clip clips[16];
    Voice voices[32];
    Station stations[8], *selected;
    uint64_t tuned, icon;
    Vector3 listener;
    bool on;
    int16_t sample;
} sound;
static _Thread_local const char *reason;
void vw_sound_reset(void)
{
    memset(&sound, 0, sizeof sound);
    reason = NULL;
}
static bool finite3(Vector3 v)
{
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z);
}
static Clip *clip(const wchar_t *path)
{
    if (path)
        for (int i = 0; i < 16; ++i)
            if (!wcscmp(sound.clips[i].path, path)) return &sound.clips[i];
    return NULL;
}
bool vw_pcm(const wchar_t *path, const int16_t *samples, int n)
{
    if (!vw_idle_driver() || !path || !*path || wcslen(path) >= 96 || clip(path) || !samples || n < 1 ||
        n > 4096)
        return false;
    Clip *c = clip(L"");
    if (!c) return false;
    wcscpy(c->path, path);
    memcpy(c->data, samples, (size_t)n * sizeof *samples);
    c->n = n;
    return true;
}
bool vw_listener(Vector3 pos, bool on)
{
    if (!vw_idle_driver() || !finite3(pos)) return false;
    sound.on = on;
    sound.listener = pos;
    return true;
}
bool vw_mix(int16_t *sample, uint64_t *icon)
{
    if (!vw_idle_driver() || !sample || !icon) return false;
    *sample = sound.sample;
    *icon = sound.icon;
    return true;
}
static Voice *voice(int id)
{
    if (vw_participant())
        for (int i = 0; i < 32; ++i)
            if (sound.voices[i].id == id) return &sound.voices[i];
    return NULL;
}
static int play(const wchar_t *path, Vector3 pos, float range, float volume, BOOL loop)
{
    reason = "invalid playback arguments";
    if (!vw_participant() || !path || !*path || !finite3(pos) || !isfinite(range) || range < 0 ||
        !(volume >= 0 && volume <= 1))
        return 0;
    Clip *c = clip(path);
    if (!c) {
        reason = "unknown PCM clip";
        return 0;
    }
    Voice *v = voice(0);
    if (!v) {
        reason = "voice limit";
        return 0;
    }
    *v = (Voice){vw_next_id(), c, pos, range, volume, range ? 0 : volume, !!loop, vw_now(), 0};
    reason = NULL;
    return v->id;
}
int audioPlay(const wchar_t *path, float volume, BOOL loop)
{
    return play(path, (Vector3){0}, 0, volume, loop);
}
int audioPlayAt(const wchar_t *path, Vector3 pos, float range, float volume, BOOL loop)
{
    return play(path, pos, range > 0 ? range : -1, volume, loop);
}
int audioError(char *out, int cap)
{
    const char *s = reason ? reason : "";
    vw_copy_text(out, cap, s);
    return (int)strlen(s);
}
BOOL audioStop(int id)
{
    Voice *v = id ? voice(id) : NULL;
    if (!v) return FALSE;
    *v = (Voice){0};
    return TRUE;
}
BOOL audioVolume(int id, float volume)
{
    Voice *v = id ? voice(id) : NULL;
    if (!v || !(volume >= 0 && volume <= 1)) return FALSE;
    v->volume = volume;
    if (!v->range) v->gain = volume;
    return TRUE;
}
int audioPlaying(int id)
{
    Voice *v = id ? voice(id) : NULL;
    return v ? (v->loop || v->played < (unsigned)v->clip->n) : -1;
}
BOOL audioState(int id, uint64_t *samples, float *volume)
{
    Voice *v = id ? voice(id) : NULL;
    if (!v) return FALSE;
    if (samples) *samples = v->played;
    if (volume) *volume = v->gain;
    return TRUE;
}
BOOL audioMove(int id, Vector3 pos)
{
    Voice *v = id ? voice(id) : NULL;
    if (!v || !v->range || !finite3(pos)) return FALSE;
    v->at = pos;
    return TRUE;
}
static Station *station(uint32_t key)
{
    if (vw_in_script())
        for (int i = 0; i < 8; i++)
            if (sound.stations[i].key == key) return &sound.stations[i];
    return NULL;
}
static uint32_t lower_id(const char *id)
{
    uint32_t h = 0;
    for (; *id; id++) {
        unsigned char c = (unsigned char)*id;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        h += c;
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
uint32_t radioStationAdd(const char *id, const char *name, const wchar_t *folder)
{
    Station *s = station(0);
    if (!s || !vw_text(id, 63, true) || !vw_text(name, 63, true) || !*name || !folder || !*folder) return 0;
    uint32_t key = lower_id(id);
    if (!key || station(key)) return 0;
    size_t n = wcslen(folder);
    for (int i = 0; i < 16; i++) {
        Clip *c = &sound.clips[i];
        if (wcslen(c->path) <= n || wcsncmp(folder, c->path, n) || c->path[n] != L'/' ||
            wcschr(c->path + n + 1, L'/'))
            continue;
        int j = s->n++;
        while (j && wcscmp(s->tracks[j - 1]->path, c->path) > 0) {
            s->tracks[j] = s->tracks[j - 1];
            --j;
        }
        s->tracks[j] = c;
    }
    if (!s->n) return 0;
    strcpy(s->name, name);
    s->key = key;
    return key;
}
BOOL radioStationRemove(uint32_t key)
{
    Station *s = key ? station(key) : NULL;
    if (!s) return FALSE;
    if (sound.selected == s) sound.selected = NULL;
    *s = (Station){0};
    return TRUE;
}
BOOL radioStationIcon(uint32_t key, uint64_t icon)
{
    Station *s = key ? station(key) : NULL;
    if (!s) return FALSE;
    s->icon = icon;
    return TRUE;
}
BOOL radioStationTune(uint32_t key)
{
    if (!vw_in_script() || (key && !station(key))) return FALSE;
    sound.selected = key ? station(key) : NULL;
    sound.tuned = vw_now();
    return TRUE;
}
uint32_t radioStationNow(void)
{
    return vw_in_script() && sound.selected ? sound.selected->key : 0;
}
static int radio(uint64_t now)
{
    Station *s = sound.selected;
    sound.icon = s ? s->icon : 0;
    if (!sound.on || !s) return 0;
    unsigned total = 0;
    for (int i = 0; i < s->n; i++) total += s->tracks[i]->n;
    if (!total) return 0; /* An empty playlist must stay silent. */
    unsigned sample = (unsigned)((now - sound.tuned) % total);
    for (int i = 0; i < s->n; i++) {
        Clip *c = s->tracks[i];
        if (sample < (unsigned)c->n) return c->data[sample];
        sample -= c->n;
    }
    return 0;
}
void vw_sound_tick(uint64_t now)
{
    int mix = radio(now);
    Vector3 p = sound.listener;
    for (int i = 0; i < 32; i++) {
        Voice *v = &sound.voices[i];
        if (!v->id) continue;
        v->played = now - v->start;
        unsigned length = v->clip->n;
        if (!v->loop && v->played >= length) {
            v->played = length;
            continue;
        }
        if (v->range) {
            double d = hypot(hypot((double)v->at.x - p.x, (double)v->at.y - p.y), (double)v->at.z - p.z);
            v->gain = (float)(v->volume * fmax(0, 1 - d / v->range));
        }
        mix += (int)(v->gain * v->clip->data[v->played % length]);
    }
    sound.sample = (int16_t)(mix > INT16_MAX ? INT16_MAX : mix < INT16_MIN ? INT16_MIN : mix);
}
