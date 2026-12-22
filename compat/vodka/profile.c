/* Diagnostic identity and release snapshots supplied by the test owner. */
#define _POSIX_C_SOURCE 200809L
#include "world.h"
#include <limits.h>
#include <stdio.h>
#include <time.h>

typedef struct {
    uint64_t when;
    float elapsed;
} Sample;
static struct {
    char game[128], layer[128], plugin[128], build[128], path[1024], needs[256];
    uint32_t timestamp, version;
    bool visible, perf, started;
    uint64_t logged, first, last;
    int answer, state, requests, sources, results;
    VhUpdate source[8], result[8];
    struct timespec begin;
    unsigned next, count;
    Sample frames[256];
} info;

void vw_profile_reset(void)
{
    memset(&info, 0, sizeof info);
    strcpy(info.plugin, "source-mod");
    strcpy(info.layer, "POSIX loopback");
    strcpy(info.build, "Vicewave offline");
    info.answer = -1;
}

bool vw_profile(const VwProfile *p)
{
    if (!vw_idle_driver() || info.started || !p || !vw_text(p->game, 127, true) ||
        !vw_text(p->layer, 127, true) || !vw_text(p->plugin, 127, true) || !*p->plugin ||
        !vw_text(p->build, 127, true) || !vw_text(p->log_path, 1023, true) ||
        (p->needs && !vw_text(p->needs, 255, true)))
        return false;
    strcpy(info.game, p->game);
    strcpy(info.layer, p->layer);
    strcpy(info.plugin, p->plugin);
    strcpy(info.build, p->build);
    strcpy(info.path, p->log_path);
    strcpy(info.needs, p->needs ? p->needs : "");
    info.timestamp = p->timestamp;
    info.version = p->version;
    info.visible = p->foreground || p->unobscured;
    return true;
}
static int text(char *out, int cap, const char *s)
{
    if (!vw_participant()) s = "";
    vw_copy_text(out, cap, s);
    return (int)strlen(s);
}
uint32_t getGameVersion(void)
{
    return vw_participant() ? info.timestamp : 0;
}
uint32_t getHookVersion(void)
{
    return vw_participant() ? info.version : 0;
}
int getGameBuildName(char *out, int cap)
{
    return text(out, cap, info.game);
}
int getHookBuild(char *out, int cap)
{
    return text(out, cap, info.build);
}
int getLayerName(char *out, int cap)
{
    return text(out, cap, info.layer);
}
int getLogPath(char *out, int cap)
{
    return text(out, cap, info.path);
}
BOOL gameInView(void)
{
    return vw_participant() && info.visible;
}
int getHookFeature(const char *name)
{
    enum { ABSENT, AVAILABLE, WORLD, STORY, ARENA, PALETTE, PENDING, NATIVES, FILES };
    static const struct {
        const char *name;
        int gate;
    } features[] = {
#include "vw_features.inc"
    };
    if (name)
        for (size_t i = 0; i < sizeof features / sizeof *features; i++)
            if (!strcmp(features[i].name, name)) {
                if (!vw_participant()) return 0;
                switch (features[i].gate) {
                case WORLD:
                    return vw_units[0][0].id.a || vw_units[0][0].id.b;
                case STORY:
                    return gameStoryKnown();
                case ARENA:
                    return vw_has_arena();
                case PALETTE:
                    return vw_palette_ready();
                case PENDING:
                    return vw_palette_pending();
                case NATIVES:
                    return getNativeCount() > 0;
                case FILES:
                    return vw_storage_root() >= 0;
                default:
                    return features[i].gate == AVAILABLE;
                }
            }
    return -1;
}
int getPluginCount(void)
{
    return vw_participant() ? 1 + !!*info.needs : 0;
}
int getPluginInfo(int i, char *name, int cap, uint32_t *error)
{
    if (i < 0 || i >= getPluginCount()) return -1;
    if (error) *error = i ? VH_PLUGIN_NEEDS : 0;
    return text(name, cap, i ? "rejected-fixture" : info.plugin);
}
int getPluginNeeds(int i, char *out, int cap)
{
    return text(out, cap, i == 1 ? info.needs : "");
}
float getPluginTime(int i, float *most)
{
    if (!vw_participant() || i) return -1;
    float peak = 0, sum = 0;
    unsigned n = 0;
    for (unsigned j = 0; j < info.count; j++) {
        Sample s = info.frames[j];
        uint64_t age = vw_now() - s.when;
        if (age <= 2000 && s.elapsed > peak) peak = s.elapsed;
        if (age <= 1000) {
            sum += s.elapsed;
            ++n;
        }
    }
    if (most) *most = peak;
    return n ? sum / n : 0;
}
void setPerfLog(BOOL on)
{
    if (!vw_participant()) return;
    if (!info.perf) info.logged = vw_now();
    info.perf = on != 0;
}

bool vw_update_source(const VhUpdate *rows, int n)
{
    if (!vw_idle_driver() || n < 0 || n > 8 || (n && !rows) || info.state == 1) return false;
    for (int i = 0; i < n; ++i) {
        const VhUpdate *r = rows + i;
        if (!memchr(r->name, 0, sizeof r->name) || !memchr(r->current, 0, sizeof r->current) ||
            !memchr(r->latest, 0, sizeof r->latest) || !memchr(r->file, 0, sizeof r->file) ||
            !memchr(r->url, 0, sizeof r->url) || !memchr(r->sha256, 0, sizeof r->sha256))
            return false;
    }
    if (n) memcpy(info.source, rows, (size_t)n * sizeof *rows);
    info.sources = n;
    return true;
}
int updatesState(void)
{
    return vw_participant() ? info.answer : -1;
}
void updatesAnswer(BOOL yes)
{
    if (!vw_participant()) return;
    info.answer = !!yes;
    if (!yes) info.state = info.results = 0;
}
BOOL updatesCheck(void)
{
    if (updatesState() != 1 || !info.sources || info.state == 1 ||
        (info.requests && vw_now() - info.last < 60000))
        return FALSE;
    info.last = vw_now();
    info.state = 1;
    if (info.requests <= INT_MAX - info.sources) info.requests += info.sources;
    return TRUE;
}
int updatesStatus(int *requests)
{
    if (!vw_participant()) return 0;
    if (requests) *requests = info.answer == 1 ? info.requests : 0;
    return info.state;
}
int updatesList(VhUpdate *out, int cap)
{
    return vw_participant() ? vw_list(out, cap, info.result, info.results, sizeof *out) : 0;
}
void vw_profile_tick(uint64_t now)
{
    if (!info.started) {
        info.first = now;
        info.started = true;
    }
    if (info.state == 1) {
        info.results = info.sources;
        memcpy(info.result, info.source, sizeof info.result);
        info.state = 2;
    } else if (!info.requests && now - info.first >= 15000)
        updatesCheck();
    clock_gettime(CLOCK_MONOTONIC, &info.begin);
}
void vw_profile_commit(void)
{
    struct timespec end;
    if (clock_gettime(CLOCK_MONOTONIC, &end)) return;
    float ms = (end.tv_sec - info.begin.tv_sec) * 1000.f + (end.tv_nsec - info.begin.tv_nsec) * 1e-6f;
    info.frames[info.next] = (Sample){vw_now(), ms};
    info.next = (info.next + 1) % 256;
    if (info.count < 256) ++info.count;
    if (info.perf && vw_now() - info.logged >= 10000) {
        info.logged = vw_now();
        char msg[80];
        snprintf(msg, sizeof msg, "perf: source-mod %.3f ms", getPluginTime(0, NULL));
        logLine(msg);
    }
}
