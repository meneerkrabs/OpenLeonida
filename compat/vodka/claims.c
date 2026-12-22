/* One plugin may represent several independent owners. Claims are
 * advisory only; only the two actual host shortcuts consume presses. */
#include "host.h"
#include "internal.h"
#include "storage.h"
#include <stdio.h>
#include <string.h>

enum { LIMIT = 64 };
typedef struct {
    int id;
    unsigned char keys[3];
    char owner[101], label[101];
} Claim;
static Claim claims[LIMIT];
static unsigned count;
static int shortcuts[VH_KEY_COUNT];
static const char *const labels[] = {"the console", "reload plugins"};

void vw_claims_reset(void)
{
    count = 0;
    memset(claims, 0, sizeof claims);
}

static bool usable(int key)
{
    return !key || (key >= 8 && key < 255 && !(key >= 0xc3 && key <= 0xda));
}

void vw_shortcuts_start(void)
{
    shortcuts[0] = 192;
    shortcuts[1] = 45;
    char text[16], extra;
    unsigned a, b;
    if (vw_storage_root() >= 0 && vw_ini_get("vw-keys.ini", "shortcuts", text, sizeof text) &&
        sscanf(text, "%3u,%3u%c", &a, &b, &extra) == 2 && a < 255 && b < 255 &&
        usable((int)a) && usable((int)b) && (!a || a != b)) {
        shortcuts[0] = (int)a;
        shortcuts[1] = (int)b;
    }
}

int getHookKey(int which)
{
    return vw_participant() && which >= 0 && which < VH_KEY_COUNT ? shortcuts[which] : -1;
}

BOOL setHookKey(int which, int vk)
{
    if (!vw_in_script() || which < 0 || which >= VH_KEY_COUNT || !usable(vk) ||
        (vk && shortcuts[1 - which] == vk)) return FALSE;
    shortcuts[which] = vk;
    if (vw_storage_root() >= 0) {
        char text[16];
        snprintf(text, sizeof text, "%d,%d", shortcuts[0], shortcuts[1]);
        if (!vw_ini_set("vw-keys.ini", "shortcuts", text)) logLine("shortcuts: session only");
    }
    return TRUE;
}

static Claim *find(int id)
{
    if (vw_participant()) for (unsigned i = 0; i < count; ++i)
        if (claims[i].id == id) return &claims[i];
    return NULL;
}

int inputClaim(HMODULE module, const char *owner, const int *keys, int n, const char *label)
{
    if (!vw_owns(module) || count == LIMIT || !keys || n < 1 || n > 3) return 0;
    if (!owner || !*owner) owner = "a plugin";
    if (!label || !*label) label = "(no label)";
    if (!vw_text(owner, 100, true) || !vw_text(label, 100, true)) return 0;
    bool used[255] = {false};
    for (int i = 0; i < n; ++i) {
        if (keys[i] < 0 || keys[i] > 254) return 0;
        used[keys[i]] = true;
    }
    Claim c = {0};
    unsigned k = 0;
    for (unsigned i = 1; i < 255; ++i) if (used[i]) c.keys[k++] = (unsigned char)i;
    if (!k || !(c.id = vw_next_id())) return 0;
    strcpy(c.owner, owner);
    strcpy(c.label, label);
    unsigned i = count++;
    while (i && memcmp(claims[i-1].keys, c.keys, sizeof c.keys) > 0) {
        claims[i] = claims[i-1];
        --i;
    }
    claims[i] = c;
    char with[256];
    if (inputConflicts(c.id, with, sizeof with) > 0) logLine(with);
    return c.id;
}

void inputRelease(int id)
{
    Claim *c = find(id);
    if (c) {
        --count;
        memmove(c, c + 1, (size_t)(&claims[count] - c) * sizeof *c);
    }
}

/* Bounded printable fields, one line per claim, plus both host keys. */
typedef struct { char text[(LIMIT + 2) * 256 + 8]; size_t used; } Report;

static void append(Report *r, const char *text)
{
    size_t n = strlen(text);
    if (n >= sizeof r->text - r->used) return;
    memcpy(r->text + r->used, text, n + 1);
    r->used += n;
}

int inputConflicts(int id, char *out, int cap)
{
    Claim *c = find(id);
    Report r = {0};
    int matches = 0;
    if (c) for (unsigned i = 0; i < count + VH_KEY_COUNT; ++i) {
        const char *owner, *label;
        if (i < count) {
            Claim *other = &claims[i];
            if (other == c || memcmp(c->keys, other->keys, sizeof c->keys)) continue;
            owner = other->owner;
            label = other->label;
        } else {
            if (c->keys[1] || c->keys[0] != shortcuts[i - count]) continue;
            owner = "ViceHook";
            label = labels[i - count];
        }
        if (matches++) append(&r, "; ");
        append(&r, owner);
        append(&r, ": ");
        append(&r, label);
    }
    vw_copy_text(out, cap, r.text);
    return c ? matches : -1;
}

int inputClaimsText(char *out, int cap)
{
    if (!vw_participant()) return 0;
    Report r = {0};
    char line[256];
    for (unsigned i = 0; i < count; ++i) {
        Claim *c = &claims[i];
        for (unsigned j = 0; j < 3 && c->keys[j]; ++j) {
            snprintf(line, sizeof line, "%sVK%u", j ? "+" : "", (unsigned)c->keys[j]);
            append(&r, line);
        }
        snprintf(line, sizeof line, ": %s (%s)\n", c->label, c->owner);
        append(&r, line);
    }
    append(&r, "--\n");
    for (unsigned i = 0; i < VH_KEY_COUNT; ++i) if (shortcuts[i]) {
        snprintf(line, sizeof line, "VK%d: %s (ViceHook)\n", shortcuts[i], labels[i]);
        append(&r, line);
    }
    append(&r, "--\n");
    vw_copy_text(out, cap, r.text);
    return (int)r.used;
}
