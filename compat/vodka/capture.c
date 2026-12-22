/* Filter only the simulated game view. Never consume a mod's raw sample. */
#include "host.h"
#include "internal.h"
#include <limits.h>
#include <math.h>
#include <string.h>

static struct {
    VwGameInput game;
    bool foreground, down[256], block[256];
    uint32_t mask, hidden;
    VhMouse mouse;
    int32_t wheel;
    struct { bool mapped; char text[32]; } layout[256][8];
} capture;

void vw_capture_reset(void)
{
    memset(&capture, 0, sizeof capture);
}

bool vw_set_mouse(const VhMouse *m)
{
    if (!vw_idle_driver()) return false;
    if (m && (m->size != sizeof *m || !isfinite(m->x) || !isfinite(m->y) || m->buttons > 7))
        return false;
    capture.foreground = m != NULL;
    capture.mouse = m ? *m : (VhMouse){.size = sizeof *m, .wheel = capture.wheel};
    return true;
}

BOOL getMouseState(VhMouse *out)
{
    if (!out || out->size != sizeof *out) return FALSE;
    bool ok = vw_participant() && capture.foreground;
    *out = ok ? capture.mouse : (VhMouse){.size = sizeof *out};
    return ok;
}

bool vw_layout(unsigned vk, unsigned modifiers, const char *text)
{
    if (!vw_idle_driver() || vk >= 256 || modifiers >= 8 || !vw_text(text, 31, true)) return false;
    capture.layout[vk][modifiers].mapped = true;
    strcpy(capture.layout[vk][modifiers].text, text);
    return true;
}

int keyToText(DWORD vk, char *out, int cap)
{
    char fallback[2] = {0};
    const char *s = fallback;
    if (vw_participant() && vk < 256 && !(vk >= 0xc3 && vk <= 0xda)) {
        const bool *d = capture.down;
        bool shift = d[16] || d[160] || d[161];
        bool ctrl = d[17] || d[162] || d[163];
        bool alt = d[18] || d[164] || d[165];
        unsigned mods = (shift ? VW_SHIFT : 0) | (ctrl ? VW_CTRL : 0) | (alt ? VW_ALT : 0);
        if (capture.layout[vk][mods].mapped) s = capture.layout[vk][mods].text;
        else if (!ctrl && !alt) {
            if (vk >= 'A' && vk <= 'Z') fallback[0] = (char)(shift ? vk : vk + 32);
            else if (vk >= '0' && vk <= '9') fallback[0] = shift ? ")!@#$%^&*("[vk-'0'] : (char)vk;
            else if (vk == ' ') fallback[0] = ' ';
        }
    }
    vw_copy_text(out, cap, s);
    return (int)strlen(s);
}

void blockGameInput(uint32_t what)
{
    if (vw_participant()) capture.mask |= what;
}

void blockGameKey(int vk)
{
    if (vw_participant() && vk > 0 && vk < 256) capture.block[vk] = true;
}

void vw_capture_key(unsigned key, bool up)
{
    capture.down[key] = !up;
}

void vw_capture_commit(const VhPad *pad, uint32_t mask)
{
    mask |= capture.mask;
    VwGameInput *game = &capture.game;
    game->pad = pad ? *pad : (VhPad){0};
    if (mask & VH_BLOCK_PAD_NAV) game->pad.buttons &= (WORD)~0x300f;
    for (unsigned i = 1; i < 256; ++i) {
        bool nav = i == 0xc3 || i == 0xc4 || (i >= 0xcb && i <= 0xce);
        bool blocked = i >= 0xc3 && i <= 0xda ? nav && (mask & VH_BLOCK_PAD_NAV)
                                              : (mask & VH_BLOCK_KEYBOARD) != 0;
        game->down[i] = capture.down[i] && !capture.block[i] && !blocked;
    }
    VhMouse m = capture.mouse;
    int64_t delta = (int64_t)m.wheel - capture.wheel;
    capture.wheel = m.wheel;
    if (mask & (VH_BLOCK_MOUSE | VH_BLOCK_MOUSE_POINTER)) {
        delta = 0;
        capture.hidden |= m.buttons & ~game->mouse.buttons;
        if (mask & VH_BLOCK_MOUSE_POINTER) { m.x = game->mouse.x; m.y = game->mouse.y; }
    }
    capture.hidden &= m.buttons;
    m.buttons &= ~capture.hidden;
    int64_t total = game->mouse.wheel + delta;
    m.wheel = total > INT32_MAX ? INT32_MAX : total < INT32_MIN ? INT32_MIN : (int32_t)total;
    game->mouse = m;
    memset(capture.block, 0, sizeof capture.block);
    capture.mask = 0;
}

bool vw_game_input(VwGameInput *out)
{
    if (!vw_idle_driver() || !out) return false;
    *out = capture.game;
    return true;
}

void vw_console_toggle(void)
{
    capture.game.console = !capture.game.console;
}
