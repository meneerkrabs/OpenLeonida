#include "wanted_menu.h"
#include "fx.h"

enum {
    GET_LEVEL = 0x6fb9b40, SET_LEVEL = 0x6fb9f60,
    GET_MAX = 0x6fbbb20, SET_MAX = 0x6fbbea0,
    GET_THRESHOLD = 0x6fbe9a0, SET_POINTS_CAP = 0x6fbbf00,
    GET_POINTS = 0x6fb9c60, IS_SEARCH = 0x6fbb1d0, IS_CHASE = 0x6fc2550,
    SET_DIFFICULTY = 0x6fbee40, RESET_DIFFICULTY = 0x6fbf2c0,
    IGNORE_PED = 0x6fba9d0,
};

static int saved_max = -1;
static int applied_cap = -1;
static int frozen = -1;
static FxEntity freeze_ped, difficulty_ped;
static int difficulty;
static FxEntity ignore_ped;
static int ignoring;
static unsigned ignore_wait;
static unsigned status_wait;
static int visible, dirty;
static char wanted_text[48] = "-";
static const char* police_text = "-";

static int same(FxEntity a, FxEntity b)
{
    return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static int read_i(uintptr_t handler, const uint64_t* args, int count)
{
    uint64_t out[4];
    fx_native(handler, args, count, out);
    return (int32_t)out[0];
}

static int get_level(FxEntity ped)
{
    /* v0.6 0x690c7..0x690db: copies the full entity, 2 slots. */
    return read_i(GET_LEVEL, ped.slot, 2);
}

static int get_max(void)
{
    /* v0.6 0xe38f..0xe39b: no arguments. */
    return read_i(GET_MAX, 0, 0);
}

static int set_cap(int level)
{
    /* v0.6 0xdd65..0xdd71 (0) and 0xdeab..0xdebe (saved max): one int slot.
     * For nonzero overrides v0.6 0xe70f..0xe771 uses threshold(level+1)-1,
     * or threshold(6) at six stars. Helpers 0x69215/0x6923a use one slot each. */
    uint64_t arg = (uint32_t)level;
    if (!level) {
        fx_native(SET_MAX, &arg, 1, 0);
        return 1;
    }
    arg = level < 6 ? (uint32_t)(level + 1) : 6u;
    int threshold = read_i(GET_THRESHOLD, &arg, 1);
    if (threshold <= 0) return 0;
    arg = (uint32_t)(threshold - (level < 6));
    fx_native(SET_POINTS_CAP, &arg, 1, 0);
    return 1;
}

static void write_level(FxEntity ped, int level)
{
    /* v0.6 0x690ee..0x6910c: ped0, ped1, sign-extended level (not PLAYER_ID). */
    const uint64_t args[] = {ped.slot[0], ped.slot[1], (uint32_t)level};
    fx_native(SET_LEVEL, args, 3, 0);
}

static void raise_if_needed(FxEntity ped, int level)
{
    /* v0.6 0x68f24..0x68f6e: raise a too-low ceiling before setting stars. */
    if (level && level > get_max()) (void)set_cap(level);
    write_level(ped, level);
}

int wanted_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    FxEntity ped;
    if (page != WANTED_MENU_PAGE || action != 46 || (arg != 1 && arg != 2)) return 0;
    if (!fx_player(&ped)) { fx_sound_fail(); return 0; }
    /* 0xabac5 posts 0x14ee30; 0xdc36..0xdc44 reads the current choice on the script tick.
     * 0x690a9..0x690ab is the base clear in arg 2's much larger 0x68f73 helper. */
    int level = arg == 2 ? 0 : g_wantedStars;
    if (level < 0 || level > 6 || (arg == 1 && g_wantedNever)) {
        fx_sound_fail();
        return 0;
    }
    raise_if_needed(ped, level);
    if (g_wantedFreeze) { frozen = level; freeze_ped = ped; }
    fx_sound_ok();
    return 1;
}

static void tick_ignore(FxEntity ped, int have_ped)
{
    int enabled = g_wantedIgnore != 0;
    if (ignoring && (!enabled || (have_ped && !same(ped, ignore_ped)))) {
        /* v0.6 0xe023..0xe04d and 0xe063..0xe095: old ped + 0. */
        const uint64_t args[] = {ignore_ped.slot[0], ignore_ped.slot[1], 0};
        fx_native(IGNORE_PED, args, 3, 0);
        ignoring = 0;
    }
    if (!enabled || !have_ped) return;
    if (ignoring && ignore_wait) { --ignore_wait; return; }
    /* v0.6 0xdfc6..0xe0c9 routes this toggle to ped + 1 and refreshes once per
     * 30 ticks; 0xc4fa..0xc535 names the same handler its cops-shaken pulse.
     * TSV labels the address SET_PLAYER_INVINCIBLE; the v0.6 call is intentional. */
    const uint64_t args[] = {ped.slot[0], ped.slot[1], 1};
    fx_native(IGNORE_PED, args, 3, 0);
    ignore_ped = ped;
    ignoring = 1;
    ignore_wait = 29;
}

static void tick_difficulty(FxEntity ped, int have_ped)
{
    int selection = g_wantedDifficulty;
    if (selection < 0 || selection > 5) selection = 0;
    int changed_ped = have_ped && difficulty && !same(ped, difficulty_ped);
    if (difficulty && (!selection || changed_ped)) {
        /* v0.6 0xe193..0xe1b8: reset the entity the override was applied to, 2 slots. */
        fx_native(RESET_DIFFICULTY, difficulty_ped.slot, 2, 0);
        difficulty = 0;
    }
    if (have_ped && selection && selection != difficulty) {
        /* v0.6 0xe13b..0xe15e: index of 0xfb8d0, packed binary32 in slot 2. */
        static const uint32_t scales[] = {0, 0x3c23d70a, 0x3e800000, 0x3f000000, 0x3f400000, 0x3f800000};
        const uint64_t args[] = {ped.slot[0], ped.slot[1], scales[selection]};
        fx_native(SET_DIFFICULTY, args, 3, 0);
        difficulty_ped = ped;
        difficulty = selection;
    }
}

static char* text(char* to, const char* from)
{
    while (*from) *to++ = *from++;
    return to;
}

static char* number(char* to, unsigned n)
{
    char digits[10];
    unsigned i = 0;
    do { digits[i++] = (char)('0' + n % 10); n /= 10; } while (n);
    while (i) *to++ = digits[--i];
    return to;
}

static void update_status(FxEntity ped, int have_ped)
{
    char buf[48];
    const char* police = "-";
    if (!have_ped) { buf[0] = '-'; buf[1] = 0; }
    else {
        /* v0.6 0xe38a..0xe412 and 0xe489: current stars, cap, points and police states.
         * 0xe38a..0xe3c1 also merges alternate pursuit stars from an incident struct;
         * this port displays the local ped's native star count only. */
        int level = get_level(ped);
        int max = get_max();
        int points = read_i(GET_POINTS, ped.slot, 2);
        if (level < 0 || level > 6 || max < 0 || max > 6) { buf[0] = '-'; buf[1] = 0; }
        else {
            char* p = text(number(buf, (unsigned)level), " of ");
            p = text(number(p, (unsigned)max), " stars");
            p = number(text(p, " / "), points > 0 ? (unsigned)points : 0);
            if (level < 6) {
                uint64_t next_arg = (unsigned)level + 1;
                int next = read_i(GET_THRESHOLD, &next_arg, 1);
                if (next > 0) p = text(number(text(p, " (next "), (unsigned)next), ")");
            }
            *p = 0;
        }
        uint64_t args[] = {ped.slot[0], ped.slot[1], 0, 1};
        police = "Clean";
        if (read_i(IS_SEARCH, args, 4) & 1) {
            args[3] = 0;
            police = (read_i(IS_CHASE, args, 4) & 1) ? "Chasing you" : "Searching";
        }
    }
    int i = 0;
    while (buf[i] && wanted_text[i] == buf[i]) ++i;
    if (wanted_text[i] != buf[i]) {
        do { wanted_text[i] = buf[i]; } while (buf[i++]);
        dirty = 1;
    }
    const char* a = police;
    const char* b = police_text;
    while (*a && *a == *b) { ++a; ++b; }
    if (*a != *b) { police_text = police; dirty = 1; }
}

void wanted_menu_set_visible(int value)
{
    if (value && !visible) status_wait = 0;
    visible = value;
}
int wanted_menu_take_dirty(void) { int value = dirty; dirty = 0; return value; }
const char* wanted_effects_status(int32_t row) { return row == 1 ? wanted_text : police_text; }

void wanted_effects_tick(void)
{
    int selection = g_wantedMax;
    int never = g_wantedNever != 0;
    int freeze = !never && g_wantedFreeze;
    int cap = never ? 0 : (selection >= 1 && selection <= 7 ? selection - 1 : -1);
    FxEntity ped = {{0, 0}};
    int have_ped = 0;
    /* v0.6 0xf82..0xf92 calls 0x5c598, which copies both PLAYER_PED_ID slots
     * at 0x5c5b5..0x5c5e1 into the entity used by the wanted consumer. */
    int refresh = visible && !status_wait;
    if (never || freeze || difficulty || g_wantedDifficulty || g_wantedIgnore || refresh)
        have_ped = fx_player(&ped);
    if (cap >= 0) {
        if (saved_max < 0) {
            int current = get_max();
            if (current >= 0 && current <= 6) saved_max = current;
        }
        if (saved_max >= 0 && (applied_cap != cap || (never && get_max() != 0)) && set_cap(cap))
            applied_cap = cap;
    } else if (saved_max >= 0) {
        /* Same max-level restore as v0.6's 0xc747..0xc765; fx has no raw points-cap getter. */
        uint64_t old = (uint32_t)saved_max;
        if (applied_cap >= 0) fx_native(SET_MAX, &old, 1, 0);
        saved_max = applied_cap = -1;
    }
    /* v0.6 0xdd7e..0xdd91 zeroes the local stars in Never; 0xdd33 captures
     * stars for Freeze and 0xde67..0xde7c reapplies when the level drifts. */
    if (!freeze) frozen = -1;
    if (have_ped && (never || freeze)) {
        int level = get_level(ped);
        if (level >= 0 && level <= 6) {
            if (never && level) write_level(ped, 0);
            if (freeze) {
                if (frozen < 0 || !same(ped, freeze_ped)) { frozen = level; freeze_ped = ped; }
                else if (level != frozen) write_level(ped, frozen);
            }
        }
    }
    tick_ignore(ped, have_ped);
    tick_difficulty(ped, have_ped);
    if (refresh) update_status(ped, have_ped);
    if (visible) status_wait = (status_wait + 1) % 15;
}
