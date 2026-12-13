#include "stats_menu.h"
#include "fx.h"

/* v0.6 ELF 0xd4ea8, ordered as the two four-slider blocks at 0x14f090. */
static const uint32_t character[] = {0x2fe5af54, 0x257e5bac};
static int32_t* const values[2][4] = {
    {&g_statsLuciaHealth, &g_statsLuciaStamina, &g_statsLuciaMelee, &g_statsLuciaFocus},
    {&g_statsJasonHealth, &g_statsJasonStamina, &g_statsJasonMelee, &g_statsJasonFocus},
};
static int32_t* const profile_value[] = {&g_statsLuciaProfile, &g_statsJasonProfile};
static int32_t last[2][4], profile_last[2];
static int32_t profile_target[] = {-1, -1};
static unsigned profile_wait[2], profile_retries[2];
static unsigned poll;
static int visible, dirty;
static int last_relation = -1, last_points = -1;

static void reflect(int32_t* value, int32_t next)
{
    if (*value != next) { *value = next; dirty = 1; }
}

static int read_i(uintptr_t handler, const uint64_t* args, int count)
{
    uint64_t out[4];
    fx_native(handler, args, count, out);
    return (int32_t)out[0];
}

static void stat_write(unsigned who, unsigned stat, int value)
{
    /* v0.6 0x69876..0x698b3: key, stat index, percent; repeat for index + 30. */
    uint64_t args[] = {character[who], stat, (uint32_t)value};
    fx_native(0x6ee56a0, args, 3, 0);
    args[1] += 30;
    fx_native(0x6ee56a0, args, 3, 0);
    /* v0.6 0x698b8..0x69915: slot 0 points to four u32 on the stack, slot 1 is percent.
     * Stat hashes from 0xd4110; character hashes from 0xd4d48. */
    static const uint32_t stat_key[] = {0x9dcaff51, 0xbce54899, 0x5370ce85, 0x3fcf821a};
    static const uint32_t character_key[] = {0xb3634b85, 0x25350e5c};
    uint32_t key[4] = {0xe118b47e, stat_key[stat], character_key[who], UINT32_MAX};
    uint64_t packet[] = {(uintptr_t)key, (uint32_t)value};
    fx_native(0x70bc4d0, packet, 2, 0);
    key[0] = 0x87f41b44;
    fx_native(0x70bc4d0, packet, 2, 0);
    last[who][stat] = value;
}

int stats_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    if (page != STATS_MENU_PAGE) return 0;
    /* v0.6 0xabc88 -> 0x8b98: money uses ordinary game function calls, not fx natives. */
    if (action == 42 && arg >= 1 && arg <= 4) { fx_sound_fail(); return 0; }
    if (action != 44 || (arg != 1 && arg != 2 && arg != 9 && arg != 10)) return 0;
    /* 0xabe26 -> 0xe7f3; (arg-1)/8 selects the character. */
    unsigned who = (unsigned)(arg - 1) / 8;
    if (arg == 1 || arg == 9) {
        /* v0.6 0xf459..0xf478: four calls with 100 and readout update. */
        for (unsigned stat = 0; stat < 4; ++stat) {
            stat_write(who, stat, 100);
            reflect(values[who][stat], 100);
        }
    } else {
        /* v0.6 0xe846..0xe89d: (key,0) followed by (key, -25.0f bits). */
        uint64_t args[] = {character[who], 0};
        fx_native(0x70b1af0, args, 2, 0);
        args[1] = 0xc1c80000;
        fx_native(0x70add50, args, 2, 0);
        profile_target[who] = -1;
        profile_last[who] = *profile_value[who];
        poll = 0;
    }
    fx_sound_ok();
    return 1;
}

static int profile_read(unsigned who)
{
    uint64_t arg = character[who];
    /* v0.6 0xeba2..0xebcc (poll), 0xe903..0xe92c (retry): one character key. */
    int code = read_i(0x70b1750, &arg, 1);
    /* v0.6 0xebd8 uses 0xd4150; 0xe94e uses the reverse mapping at 0x116bb0. */
    switch (code) {
    case 2: return 0;
    case 4: return 1;
    case 5: return 2;
    case 7: return 3;
    default: return -1;
    }
}

static void profile_tick(unsigned who, int refresh)
{
    int selection = *profile_value[who];
    if (selection >= 0 && selection < 4 && selection != profile_last[who]) {
        /* v0.6 0xeb24..0xeb53 stages the changed selection for the retry loop. */
        profile_last[who] = profile_target[who] = selection;
        profile_retries[who] = profile_wait[who] = 0;
    }
    if (profile_target[who] < 0) {
        if (refresh) {
            int current = profile_read(who);
            if (current >= 0) {
                profile_last[who] = current;
                reflect(profile_value[who], current);
            }
        }
        return;
    }
    if (profile_wait[who]) { --profile_wait[who]; return; }
    int wanted = profile_target[who];
    int current = profile_read(who);
    if (current < 0 || current == wanted) { profile_target[who] = -1; return; }
    uint64_t args[4] = {character[who], 0, 0, 0};
    if (profile_retries[who] >= 6) {
        /* v0.6 0xe98b..0xe9d6: silent fallback table at 0xd4220. */
        static const uint32_t silent[] = {0xc2aa0000, 0xc2600000, 0xc1d00000, 0};
        args[1] = silent[wanted];
        fx_native(0x70add50, args, 2, 0);
        profile_target[who] = -1;
        return;
    }
    /* v0.6 0xe9e9..0xea38: read transition state by key, clear state 3 with (key,0). */
    if (read_i(0x70b1a90, args, 1) == 3) fx_native(0x70b1af0, args, 2, 0);
    /* v0.6 0xe8c9, 0xe9fe, 0xea44, 0xea74..0xeaa5: four slots, two zeroes.
     * Forward event table at 0x116b80; downward transition uses 0xa03e7082. */
    static const uint64_t forward[] = {0x5bf31c91, 0, 0x6d9937b9, 0x5bf31c91};
    args[1] = current < wanted ? forward[wanted] : 0xa03e7082;
    fx_native(0x70afe00, args, 4, 0);
    ++profile_retries[who];
    profile_wait[who] = 89; /* next attempt 90 script ticks later, v0.6 0xeabb */
}

static void relationship_read(void)
{
    uint64_t out[4];
    /* v0.6 0xe339..0xe354 invokes this with no logical args and reads float lane 0.
     * shapes.json counts one slot from the negative-count identification branch;
     * eboot 0x70ae7bf..0x70ae805 reads no input. Explicit dummy zero meets shape. */
    const uint64_t unused = 0;
    fx_native(0x70ae7b0, &unused, 1, out);
    union { uint32_t u; float f; } points = {.u = (uint32_t)out[0]};
    if (!(points.f >= 0.0f && points.f <= 100.0f)) return;
    int p = (int)(points.f + 0.5f);
    int relation = p < 21 ? 0 : p < 61 ? 1 : p < 86 ? 2 : 3; /* 0xe364..0xe376, 0xe7ac..0xe7b3 */
    /* If edited, keep the request visible instead of implying it changed the game. */
    if (g_statsRelation == last_relation) { reflect(&g_statsRelation, relation); last_relation = relation; }
    if (g_statsPoints == last_points) { reflect(&g_statsPoints, p); last_points = p; }
}

void stats_menu_set_visible(int value)
{
    if (value && !visible) poll = 0;
    visible = value;
}
int stats_menu_take_dirty(void) { int value = dirty; dirty = 0; return value; }

void stats_effects_tick(void)
{
    int refresh = visible && !poll;
    if (visible) poll = (poll + 1) % 30;
    if (refresh) relationship_read();
    for (unsigned who = 0; who < 2; ++who) {
        profile_tick(who, refresh);
        for (unsigned stat = 0; stat < 4; ++stat) {
            int next = *values[who][stat];
            if (next != last[who][stat] && next >= 0 && next <= 100) stat_write(who, stat, next);
            else if (refresh) {
                /* v0.6 0xec76..0xeca8: (character key, index), result integer lane 0. */
                const uint64_t args[] = {character[who], stat};
                int current = read_i(0x6ee5550, args, 2);
                if (current >= 0 && current <= 100) {
                    last[who][stat] = current;
                    reflect(values[who][stat], current);
                }
            }
        }
    }
}
