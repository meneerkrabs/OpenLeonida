/* Finite story fixture, opt-in. No file I/O, interpreter, or game addresses. */
#include "world.h"
#include <stdio.h>
static struct {
    VwStory s;
    bool active, resume, writing;
    uint64_t since;
    uint32_t hold, pending, done;
    uint32_t query;
    NativeWatcher observers[4];
} story;

void vw_story_reset(void)
{
    memset(&story, 0, sizeof story);
}
bool vw_story(const VwStory *s)
{
    if (!vw_idle_driver() || !s || s->count < 0 || s->count > 8 || s->flow.activeNodes < 0 ||
        s->flow.activeNodes > 16 || (s->flow.ticking && !s->flow.running))
        return false;
    for (int i = 0; i < 4; i++)
        if (s->balances[i] < 0) return false;
    for (int i = 0; i < s->count; i++) {
        if (!s->scripts[i].thread || !s->scripts[i].program) return false;
        for (int j = 0; j < i; j++)
            if (s->scripts[i].thread == s->scripts[j].thread) return false;
    }
    vw_story_reset();
    story.s = *s;
    story.active = true;
    return true;
}
bool gameStoryKnown(void)
{
    return vw_participant() && story.active;
}
BOOL getFlowState(VhFlow *out)
{
    if (!out) return FALSE;
    bool ok = vw_fiber() && gameStoryKnown();
    *out = ok ? story.s.flow : (VhFlow){0};
    return ok;
}
BOOL setFlowRunning(BOOL run)
{
    VhFlow f;
    if (!getFlowState(&f) || f.busy) return FALSE;
    if (!!run == !!f.running) return TRUE;
    if (run && !story.resume) return FALSE;
    story.resume = !run && f.ticking;
    story.s.flow.running = story.s.flow.ticking = !!run;
    return TRUE;
}
int getFlowActiveNodes(uint32_t *out, int cap)
{
    VhFlow f;
    return getFlowState(&f) ? vw_list(out, out ? cap : 0, story.s.nodes, f.activeNodes, sizeof *out) : -1;
}
int flowRun(const char *line, char *out, int cap)
{
    VhFlow f;
    char msg[256];
    bool ok = false;
    if (!line || !getFlowState(&f))
        strcpy(msg, "flow unavailable");
    else if (!*line || !strcmp(line, "ctl")) {
        snprintf(msg, sizeof msg, "running=%d ticking=%d busy=%d active=%d", f.running, f.ticking, f.busy,
                 f.activeNodes);
        ok = true;
    } else if (!strcmp(line, "active")) {
        msg[0] = 0;
        for (int i = 0; i < f.activeNodes; i++) {
            size_t n = strlen(msg);
            snprintf(msg + n, sizeof msg - n, "%u\n", story.s.nodes[i]);
        }
        ok = true;
    } else if (!strcmp(line, "start") || !strcmp(line, "stop")) {
        ok = setFlowRunning(!strcmp(line, "start"));
        strcpy(msg, ok ? "ok" : "refused");
    } else
        strcpy(msg, "unsupported command");
    vw_copy_text(out, cap, msg);
    return ok;
}
int scriptList(uint32_t *ids, uint32_t *hashes, int cap)
{
    if (!vw_fiber() || !gameStoryKnown() || cap < 0 || (cap && !ids)) return -1;
    for (int i = 0; i < story.s.count && i < cap; i++) {
        ids[i] = story.s.scripts[i].thread;
        if (hashes) hashes[i] = story.s.scripts[i].program;
    }
    return story.s.count;
}
void *scriptStatics(uint32_t id, uint32_t module)
{
    if (gameStoryKnown())
        for (int i = 0; i < story.s.count; i++)
            if (story.s.scripts[i].thread == id && (!module || module == story.s.scripts[i].program))
                return story.s.scripts[i].cells;
    return NULL;
}
/* In the synthetic programs, offset 1 adds to a cell. Native 1 reads identity.
 * Nothing is dispatched through a caller-supplied pointer or code offset. */
BOOL scriptFunctionCall(uint32_t program, uint32_t offset, const uint64_t *args, int argc, uint64_t *ret,
                        int retc)
{
    if (!vw_fiber() || !gameStoryKnown() || offset != 1 || argc != 2 || !args || args[0] >= 16 || retc < 0 ||
        retc > 16 || (retc && !ret))
        return FALSE;
    for (int i = 0; i < story.s.count; i++)
        if (program == story.s.scripts[i].program) {
            uint64_t *cell = &story.s.scripts[i].cells[args[0]];
            *cell += args[1];
            uint64_t result[16] = {*cell};
            if (retc) memcpy(ret, result, (size_t)retc * sizeof *ret);
            return TRUE;
        }
    return FALSE;
}
static bool identity(uint32_t id, uint64_t result[4])
{
    for (int i = 0; i < story.s.count; ++i)
        if (id == story.s.scripts[i].thread) {
            result[0] = id;
            result[1] = story.s.scripts[i].program;
            return true;
        }
    return false;
}
BOOL nativeWatch(uint64_t id, NativeWatcher watcher)
{
    /* The only observable operation is the fictional identity query. */
    if (!vw_fiber() || !gameStoryKnown() || id != 1 || !watcher) return FALSE;
    for (int i = 0; i < 4; ++i) {
        if (!story.observers[i]) story.observers[i] = watcher;
        if (story.observers[i] == watcher) return TRUE;
    }
    return FALSE;
}
bool vw_story_identity(uint32_t thread)
{
    uint64_t result[4];
    if (!vw_idle_driver() || !gameStoryKnown() || story.query || !identity(thread, result)) return false;
    story.query = thread;
    return true;
}
BOOL scriptNativeAs(uint32_t id, uint64_t native, const uint64_t *args, int argc, uint64_t *ret, int retc)
{
    (void)args;
    if (!vw_fiber() || !gameStoryKnown() || native != 1 || argc || retc < 0 || retc > 4 || (retc && !ret))
        return FALSE;
    uint64_t result[4] = {0};
    if (!identity(id, result)) return FALSE;
    if (retc) memcpy(ret, result, (size_t)retc * sizeof *ret);
    return TRUE;
}
int64_t moneyGet(int which)
{
    if (!gameStoryKnown() || (unsigned)which > 3 || (which == VH_MONEY_CHECKING && !story.s.checking))
        return -1;
    return story.s.balances[which];
}
BOOL moneyAdd(int which, int64_t amount)
{
    int64_t n = moneyGet(which);
    if (n < 0 || which == VH_MONEY_SAVINGS || !amount || amount > 999999999 || amount < -999999999 ||
        (amount < 0 && (which != VH_MONEY_WALLET || n < -amount)) || amount > INT64_MAX - n ||
        (which == VH_MONEY_CHECKING && (!vw_fiber() || amount > 16777216)))
        return FALSE;
    story.s.balances[which] = n + amount;
    return TRUE;
}
BOOL addStoryCash(void)
{
    return vw_fiber() && moneyAdd(VH_MONEY_WALLET, 250000);
}
uint32_t holdGameSaves(DWORD ms)
{
    if (!vw_in_script() || !gameStoryKnown()) return UINT32_MAX;
    story.since = vw_now();
    story.hold = ms;
    return story.pending;
}
void dropHeldSaves(uint32_t bits)
{
    if (gameStoryKnown()) story.pending &= ~bits;
}
int autosaveRunning(void)
{
    return gameStoryKnown() ? (int)story.writing : -1;
}
bool vw_save_request(uint32_t bits)
{
    if (!vw_idle_driver() || !gameStoryKnown() || !bits || bits > 7) return false;
    story.pending |= bits;
    return true;
}
uint32_t vw_saved(void)
{
    return vw_idle_driver() ? story.done : 0;
}
void vw_story_commit(void)
{
    uint64_t result[4] = {0};
    if (story.query && identity(story.query, result)) {
        story.query = 0;
        for (int i = 0; i < 4 && story.observers[i]; ++i) story.observers[i](1, NULL, 0, result);
    }
    story.writing = false;
    if (vw_now() - story.since >= story.hold) {
        story.writing = (story.pending & 4) != 0;
        story.done |= story.pending;
        story.pending = 0;
    }
}
