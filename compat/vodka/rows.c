/* Owner-driven selection, no game UI or background UI thread. */
#include "host.h"
#include "internal.h"
#include <limits.h>
#include <string.h>

enum { PAUSE = 4, TABS = 4, SETTINGS = 16 };
typedef struct {
    int id, section;
    void (*fn)(int, void *);
    void *ctx;
    VhPauseRowInfo info;
    bool pass;
    char label[128];
} Row;

typedef struct { int id; char label[64]; } Tab;
static struct {
    Tab tabs[TABS];
    Row pause[PAUSE], settings[SETTINGS];
    char body[PAUSE][512];
    bool built;
    int shown;
} ui;

void vw_rows_reset(void)
{
    memset(&ui, 0, sizeof ui);
}

static Tab *tab(int id)
{
    for (unsigned i = 0; i < TABS; ++i)
        if (ui.tabs[i].id == id) return &ui.tabs[i];
    return NULL;
}

static Row *row(bool pause, int id)
{
    Row *rows = pause ? ui.pause : ui.settings;
    for (unsigned i = 0; i < (pause ? PAUSE : SETTINGS); ++i)
        if (rows[i].id == id) return &rows[i];
    return NULL;
}

int pauseRowAdd(const char *label, const char *text, VhPauseRowFn fn, void *ctx)
{
    if (!vw_participant() || !vw_text(label, 127, true) || !*label ||
        (text && !vw_text(text, 511, true))) return 0;
    Row *r = row(true, 0);
    if (!r) return 0;
    *r = (Row){.id = vw_next_id(), .fn = fn, .ctx = ctx};
    r->info.ready = 1;
    strcpy(r->label, label);
    strcpy(ui.body[r - ui.pause], text ? text : "");
    return r->id;
}

BOOL pauseRowRemove(int id)
{
    Row *r = vw_participant() && id > 0 ? row(true, id) : NULL;
    if (!r) return FALSE;
    *r = (Row){0};
    return TRUE;
}

BOOL pauseRowInfo(int id, VhPauseRowInfo *out)
{
    Row *r = vw_participant() && id > 0 ? row(true, id) : NULL;
    if (!r || !out) return FALSE;
    *out = r->info;
    return TRUE;
}

BOOL pauseRowPass(int id, BOOL pass)
{
    Row *r = vw_participant() && id > 0 ? row(true, id) : NULL;
    if (!r) return FALSE;
    r->pass = pass != 0;
    return TRUE;
}

int settingsSectionAdd(const char *label)
{
    if (!vw_participant() || !vw_text(label, 63, true) || !*label) return 0;
    Tab *t = tab(0);
    if (!t) return 0;
    strcpy(t->label, label);
    t->id = vw_next_id();
    return t->id;
}

BOOL settingsSectionRemove(int id)
{
    Tab *t = vw_participant() && id > 0 ? tab(id) : NULL;
    if (!t) return FALSE;
    *t = (Tab){0};
    for (unsigned i = 0; i < SETTINGS; ++i)
        if (ui.settings[i].section == id) ui.settings[i] = (Row){0};
    return TRUE;
}

int settingsRowAdd(int section, const char *label, VhSettingsRowFn fn, void *ctx)
{
    if (!vw_participant() || section <= 0 || !tab(section) || !vw_text(label, 63, true) || !*label)
        return 0;
    Row *r = row(false, 0);
    if (!r) return 0;
    *r = (Row){.id = vw_next_id(), .section = section, .fn = fn, .ctx = ctx};
    strcpy(r->label, label);
    return r->id;
}

BOOL settingsRowRemove(int id)
{
    Row *r = vw_participant() && id > 0 ? row(false, id) : NULL;
    if (!r) return FALSE;
    *r = (Row){0};
    return TRUE;
}

static void clear_focus(void)
{
    for (unsigned i = 0; i < PAUSE; ++i)
        ui.pause[i].info.focused = ui.pause[i].info.pageOpen = 0;
}

bool vw_open_rows(int section)
{
    if (!vw_idle_driver() || (section && !tab(section))) return false;
    clear_focus();
    ui.shown = section;
    if (!section && !ui.built) {
        ui.built = true;
        for (unsigned i = 0; i < PAUSE; ++i) ui.pause[i].info.inList = ui.pause[i].id != 0;
    }
    for (unsigned i = 0; i < SETTINGS; ++i)
        ui.settings[i].info.inList = section && ui.settings[i].section == section;
    return true;
}

bool vw_rows_pick(int id)
{
    Row *r = id > 0 ? row(!ui.shown, id) : NULL;
    if (!r || !r->info.inList || r->section != ui.shown) return false;
    clear_focus();
    r->info.focused = 1;
    if (r->info.opened < INT_MAX) ++r->info.opened;
    if (r->fn) r->fn(id, r->ctx);
    /* The callback may have changed pass, or even replaced its own row. */
    if (!ui.shown && r->id == id) r->info.pageOpen = !r->pass;
    return true;
}
