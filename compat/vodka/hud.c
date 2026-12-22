/* Deterministic HUD model. Message lifetimes advance before callbacks on
 * accepted frames, not on reads, wall-clock changes or duplicate frames. */
#include "host.h"
#include "internal.h"
#include <limits.h>
#include <string.h>

enum { MESSAGES = 64, LABELS = 256 };
typedef struct { uint32_t key; char text[512]; } Label;
typedef struct {
    int id, status;
    bool pressed, next;
    uint64_t start;
    double duration;
    VwHudItem item;
} Message;
static struct {
    Message list[MESSAGES];
    Label stock[LABELS], labels[LABELS];
    uint64_t now, start;
    unsigned duration;
    int subtitles;
    char story[256], objective[256];
} hud;

void vw_hud_reset(void)
{
    memset(&hud, 0, sizeof hud);
}

void vw_hud_tick(uint64_t now)
{
    hud.now = now;
    if (hud.duration && now - hud.start >= hud.duration) hud.objective[0] = 0;
    for (unsigned i = 0; i < MESSAGES; ++i) {
        Message *m = &hud.list[i];
        if (m->duration && now - m->start >= m->duration) m->id = 0;
        m->pressed = m->next;
        m->next = false;
    }
}

static bool line(const char *text, size_t max)
{
    return vw_text(text, max, true) && *text;
}

bool vw_stock_objective(const char *text)
{
    if (!vw_idle_driver() || (text && !line(text, 255))) return false;
    if (text) hud.objective[0] = 0;
    strcpy(hud.story, text ? text : "");
    return true;
}

BOOL hudObjective(const char *text, int ms)
{
    if (!vw_in_script() || hud.story[0] || !line(text, 255) || ms < 0 || ms > 60000) return FALSE;
    strcpy(hud.objective, text);
    hud.start = hud.now;
    hud.duration = (unsigned)ms;
    return TRUE;
}

BOOL hudObjectiveClear(void)
{
    if (!vw_in_script() || !hud.objective[0]) return FALSE;
    hud.objective[0] = 0;
    return TRUE;
}

int hudObjectiveGet(char *out, int cap)
{
    if (!vw_in_script()) return -1;
    const char *text = hud.story[0] ? hud.story : hud.objective;
    vw_copy_text(out, cap, text);
    return (int)strlen(text);
}

static Message *find(int id, int kind)
{
    if (id > 0) for (unsigned i = 0; i < MESSAGES; ++i) {
        Message *m = &hud.list[i];
        if (m->id == id && (!kind || m->item.kind == kind)) return m;
    }
    return NULL;
}

static int create(int kind, const char *title, const char *text, double ms, uint32_t action)
{
    if (!vw_in_script() || !line(text, kind == VW_SUBTITLE ? 511 : 255) ||
        (title && !vw_text(title, 255, true))) return 0;
    for (unsigned i = 0; i < MESSAGES; ++i) {
        Message *m = &hud.list[i];
        if (m->id) continue;
        *m = (Message){.id = vw_next_id(), .status = 1, .start = hud.now, .duration = ms};
        m->item.kind = kind;
        m->item.action = action;
        strcpy(m->item.text, text);
        if (title) strcpy(m->item.title, title);
        return m->id;
    }
    return 0;
}

static void clear(int id, int kind)
{
    Message *m = vw_in_script() ? find(id, kind) : NULL;
    if (m) m->id = 0;
}

bool vw_hud_item(int id, VwHudItem *out)
{
    Message *m = vw_idle_driver() ? find(id, 0) : NULL;
    if (!m || !out) return false;
    *out = m->item;
    return true;
}

int hudHint(const char *title, const char *body, float seconds)
{
    if (!(seconds > 0 && seconds <= 60)) return 0;
    return create(VW_HINT, title, body, seconds * 1000.0, 0);
}

void hudHintClear(int id)
{
    clear(id, VW_HINT);
}

bool vw_hint_status(int id, int status)
{
    Message *m = vw_idle_driver() ? find(id, VW_HINT) : NULL;
    if (!m) return false;
    m->status = status;
    return true;
}

int hudMessageStatus(int id)
{
    Message *m = vw_in_script() ? find(id, VW_HINT) : NULL;
    return m ? m->status : 0;
}

uint32_t hudSubtitle(const char *text, int ms)
{
    if (ms < 1 || ms > 30000) return 0;
    int id = create(VW_SUBTITLE, NULL, text, ms, 0);
    if (id && hud.subtitles < INT_MAX) ++hud.subtitles;
    return (uint32_t)id;
}

BOOL hudSubtitleClear(uint32_t handle)
{
    if (!vw_in_script() || handle > INT_MAX || !find((int)handle, VW_SUBTITLE)) return FALSE;
    clear((int)handle, VW_SUBTITLE);
    return TRUE;
}

int hudSubtitleCount(void)
{
    return vw_in_script() ? hud.subtitles : -1;
}

int hudNotice(int kind, const char *text, float seconds)
{
    if ((kind != VH_NOTICE_TIP && kind != VH_NOTICE_TOAST) || !(seconds > 0 && seconds <= 60))
        return 0;
    return create(kind, NULL, text, seconds * 1000.0, 0);
}

void hudNoticeClear(int kind, int id)
{
    if (kind == VH_NOTICE_TIP || kind == VH_NOTICE_TOAST) clear(id, kind);
}

int hudPromptFor(const char *text, uint32_t action)
{
    return action ? create(VW_PROMPT, NULL, text, 0, action) : 0;
}

int hudPrompt(const char *text)
{
    return hudPromptFor(text, 0x5181713du); /* INPUT_CONTEXT_A */
}

bool vw_prompt_press(uint32_t action)
{
    if (!vw_idle_driver()) return false;
    bool matched = false;
    for (unsigned i = 0; i < MESSAGES; ++i) {
        Message *m = &hud.list[i];
        if (m->id && m->item.kind == VW_PROMPT && m->item.action == action)
            matched = m->next = true;
    }
    return matched;
}

BOOL hudPromptPressed(int id)
{
    Message *m = vw_in_script() ? find(id, VW_PROMPT) : NULL;
    return m && m->pressed;
}

BOOL hudPromptShown(int id)
{
    return vw_in_script() && find(id, VW_PROMPT);
}

void hudPromptDelete(int id)
{
    clear(id, VW_PROMPT);
}

static Label *lookup(Label *list, uint32_t key)
{
    for (unsigned i = 0; i < LABELS; ++i) if (list[i].key == key) return &list[i];
    return NULL;
}

static bool set_label(Label *list, uint32_t key, const char *text)
{
    if (!key || !vw_text(text, 511, false)) return false;
    Label *slot = lookup(list, key);
    if (!slot) slot = lookup(list, 0);
    if (!slot) return false;
    slot->key = key;
    strcpy(slot->text, text);
    return true;
}

bool vw_stock_label(uint32_t key, const char *text)
{
    return vw_idle_driver() && set_label(hud.stock, key, text);
}

BOOL textLabelSet(uint32_t key, const char *text)
{
    return vw_participant() && set_label(hud.labels, key, text);
}

void textLabelClear(uint32_t key)
{
    Label *slot = vw_participant() && key ? lookup(hud.labels, key) : NULL;
    if (slot) *slot = (Label){0};
}

int textLabelGet(uint32_t key, char *out, int cap)
{
    Label *slot = NULL;
    if (vw_participant() && key) {
        slot = lookup(hud.labels, key);
        if (!slot) slot = lookup(hud.stock, key);
    }
    vw_copy_text(out, cap, slot ? slot->text : "");
    return slot ? (int)strlen(slot->text) : 0;
}
