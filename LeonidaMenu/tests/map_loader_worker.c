/* Host only. Read-only fixture reader, delayed file service and fake creator I/O. */
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "fs_client.h"
#include "map_loader.h"
#include "mcp_map.h"
#include "spooner_effects.h"
#include "spooner_spawn.h"

extern void fx_host_reset(void);
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern int fx_host_count, fx_host_rules;
extern FxEntity fx_host_player;
extern struct { uint64_t handler; int slots; uint64_t args[12]; } fx_host_calls[256];

#define ID 0x480021u
#define OBJ (0x40000u + 0x21u * 0x50u)
#define MODEL UINT64_C(0x6c0da6b3a572b265)
static SpoonerSpawnResult *game_pending;
static unsigned creates, adoptions, deny_create, deny_adopt;
static int roster;
static unsigned char raw[SPOONER_SPAWN_REQUEST_BYTES];

uint64_t fx_read64(uintptr_t a)
{
    switch (a) {
    case SPOONER_SPAWN_MANAGER_GLOBAL: return 0x20000;
    case 0x20018: return UINT64_C(0x700000003);
    case SPOONER_SPAWN_POOL_TABLE + 4 * 8: return 0x30000;
    case 0x30000: return 0x40000;
    case 0x30020: return 0x50000;
    case 0xe0dbcb0: return 0; /* vanilla request's default direction */
    case OBJ + 0x20: return 0x70000;
    default: assert(!"unexpected read or extra flags dereference"); return 0;
    }
}

uint32_t fx_read32(uintptr_t a)
{
    switch (a) {
    case 0x30008: return 0x50;
    case 0x3000c: return 0x100;
    case 0x30028: return 0x3f;
    case 0x50000 + 4 * 0x21: return (1u << 17) | 0x3f;
    default: assert(!"unexpected dword read"); return 0;
    }
}

uint64_t fx_call(uintptr_t f, const uint64_t *a, int n)
{
    if (f == SPOONER_SPAWN_FN_OWNER_ID) {
        assert(n == 1); *(uint32_t *)(uintptr_t)a[0] = 0x1234;
    } else if (f == SPOONER_SPAWN_FN_CREATE) {
        assert(n == 5 && a[0] == 0x20000 && !(a[1] & 31) && a[2] == 0);
        assert(!game_pending);
        ++creates;
        memcpy(raw, (void *)(uintptr_t)a[1], sizeof raw);
        if (deny_create == creates) return UINT32_MAX;
        game_pending = (void *)(uintptr_t)a[4];
        assert(game_pending->ticket == UINT32_MAX && !game_pending->built);
        return 17;
    } else {
        assert(f == 0xc962f0 && n == 3 && a[0] == OBJ && a[2] == 0);
        *(FxEntity *)(uintptr_t)a[1] = (FxEntity){{0xaaaa, 0xbbbb}};
    }
    return 0;
}

int spooner_effects_adopt(FxEntity e, int kind)
{
    assert(e.slot[0] == 0xaaaa && e.slot[1] == 0xbbbb && kind == SPOONER_KIND_OBJECT);
    if (deny_adopt || roster >= SPOONER_ROSTER_MAX) return 0;
    ++adoptions; ++roster;
    return 1;
}
int32_t g_spoonerFreeze;
int spooner_effects_adopt_manual(FxEntity e, int frozen)
{
    assert(frozen == (g_spoonerFreeze != 0));
    return spooner_effects_adopt(e, SPOONER_KIND_OBJECT);
}

int spooner_effects_count(int kind) { assert(kind == SPOONER_KIND_ANY); return roster; }

static OlFsDone done;
static void *cookie;
static unsigned fs_at, fs_max, fs_posts, fs_size, fs_step;
static int fs_blocked;
static const unsigned char *fs_data;

bool ol_fs_busy(void) { return done != NULL || fs_blocked; }
bool ol_fs_read(const char *path, unsigned at, unsigned max, OlFsDone cb, void *u)
{
    assert(!ol_fs_busy());
    assert(strcmp(path, MAP_DIRECTORY "test.xml") == 0);
    ++fs_posts; fs_at = at; fs_max = max; done = cb; cookie = u;
    return true;
}
void ol_fs_tick(void)
{
    if (!done) return;
    assert(fs_at <= fs_size);
    unsigned n = fs_size - fs_at;
    if (n > fs_max) n = fs_max;
    if (n > fs_step) n = fs_step;
    OlFsResult r = {.ok = true, .total = fs_size, .len = n, .data = fs_data + fs_at};
    OlFsDone cb = done; done = NULL; cb(&r, cookie);
}

static void configure(void)
{
    fx_host_reset();
    fx_host_rules = 2;
    fx_host_rule_handler[0] = SPOONER_SPAWN_NAT_MODEL_VALID;
    fx_host_rule_handler[1] = SPOONER_SPAWN_NAT_MODEL_LOADED;
    fx_host_rule_result[0][0] = fx_host_rule_result[1][0] = 1;
    fs_posts = creates = adoptions = deny_create = deny_adopt = 0;
    roster = 0;
}

static void appear(void)
{
    assert(game_pending && game_pending->ticket == 17);
    game_pending->object_id = ID; game_pending->built = 1; game_pending = NULL;
}

static void frame(int let_appear)
{
    if (game_pending && let_appear) appear();
    ol_fs_tick();
    spooner_spawn_tick();
    map_loader_tick();
}

static const MapStatus *until(MapState want, int let_appear)
{
    const MapStatus *s = map_load_status();
    for (unsigned i = 0; i < 10000 && s->state != want; ++i) frame(let_appear);
    assert(s->state == want);
    return s;
}

#define ROOT "<SpoonerPlacements author='xyz > abc' name = \"test\" version='1'>"
#define END_ROOT "</SpoonerPlacements>"
#define PLACE "<Placement><HashName> name </HashName><InitialHandle>42</InitialHandle>" \
              "<ModelHash> 0x6c0da6b3a572b265 </ModelHash><PositionRotation>" \
              "<Pitch>12.5</Pitch><X> -1.25 </X><Y>2.5e0</Y><Z>003.75</Z>" \
              "<Roll>-25</Roll><Yaw>7<!-- split text -->5</Yaw></PositionRotation>" \
              "<Attachment isAttached='false' /></Placement>"
static const char xml[] = "<?xml version='1.0' encoding='utf-8'?>" ROOT PLACE PLACE PLACE END_ROOT;

static void load(const char *s, unsigned size, unsigned piece)
{
    fs_data = (const unsigned char *)s; fs_size = size; fs_step = piece;
    assert(map_load_begin("test.xml"));
}

static void ticks(void)
{
    configure();
    load(xml, sizeof xml - 1, 1); /* every tag is split across file-service callbacks */
    assert(!map_load_begin("test.xml"));
    fs_blocked = 1; frame(0); assert(!fs_posts); fs_blocked = 0;
    unsigned close_at = (unsigned)(strstr(xml, "</Placement>") - xml);
    while (fs_at < close_at) frame(0);
    assert(spooner_spawn_request(MODEL));
    const MapStatus *s = until(MAP_WAIT_CREATOR, 0);
    assert(s->total == 1 && creates == 1 && !s->placed && !s->failed);
    assert(spooner_spawn_state() == SPOONER_SPAWN_WAIT_OBJECT);
    for (int i = 0; i < 3; ++i) frame(0);
    assert(creates == 1 && s->state == MAP_WAIT_CREATOR);
    deny_create = 3; /* creator #1 is unrelated, map entry #2 is rejected */
    until(MAP_DONE, 1);
    assert(creates == 4 && adoptions == 3 && s->total == 3 && s->placed == 2 && s->failed == 1 && s->skipped == 1);
    assert(fs_posts == sizeof xml - 1);

    load(xml, sizeof xml - 1, 1024);
    until(MAP_SPAWNING, 0);
    while (!game_pending) frame(0);
    map_load_cancel(); assert(s->state == MAP_CANCELLING && !map_load_begin("test.xml"));
    until(MAP_CANCELLED, 1);
    assert(creates == 5 && s->total == 1 && s->placed == 1 && s->skipped == 0);

    load(xml, sizeof xml - 1, 1024); frame(0);
    assert(done); map_load_cancel(); assert(s->state == MAP_CANCELLING);
    until(MAP_CANCELLED, 0); assert(!s->total && creates == 5);

    load(xml, MAP_MAX_FILE + 1, 5);
    until(MAP_ERROR, 0); assert(!strcmp(s->error, "file_limit") && !s->total && creates == 5);
    static const char *bad[] = {"<SpoonerPlacements/>", "<Other/>", ROOT "<Placement></X>" END_ROOT,
        ROOT "<Placement/>" END_ROOT, ROOT "<Placement a='1' a='2'/>" END_ROOT,
        ROOT "<ReferenceCoords><X>bad</X></ReferenceCoords>" END_ROOT, ROOT "<!-- unterminated",
        "<!DOCTYPE SpoonerPlacements>" ROOT PLACE END_ROOT};
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
        load(bad[i], (unsigned)strlen(bad[i]), 7);
        until(MAP_ERROR, 0); assert(!s->total && creates == 5);
    }
    load(ROOT PLACE, sizeof(ROOT PLACE) - 1, 23);
    until(MAP_ERROR, 1); assert(!strcmp(s->error, "xml_incomplete") && s->total == 1 && s->placed == 1);

    roster = SPOONER_ROSTER_MAX;
    load(xml, sizeof xml - 1, 2048);
    until(MAP_DONE, 0); assert(s->total == 3 && s->placed == 0 && s->skipped == 3 && s->failed == 0);
    assert(creates == 6);
    MapXml p;
    map_xml_init(&p);
    for (const char *q = ROOT; *q; ++q) assert(map_xml_feed(&p, *q) == MAP_XML_MORE);
    for (unsigned i = 0; i < MAP_MAX_PLACEMENTS; ++i) {
        int result = 0;
        for (const char *q = PLACE; *q; ++q) { result = map_xml_feed(&p, *q); assert(result >= 0); }
        assert(result == MAP_XML_PLACEMENT);
    }
    static const char extra[] = "<Placement>";
    for (unsigned i = 0; i < sizeof extra - 2; ++i) assert(!map_xml_feed(&p, extra[i]));
    assert(map_xml_feed(&p, '>') == MAP_XML_ERROR && !strcmp(p.error, "placement_limit"));
    puts("tick checks OK");
}

static uint32_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static uint32_t at32(unsigned offset) { uint32_t u; memcpy(&u, raw + offset, 4); return u; }

static void abi(void)
{
    configure();
    fx_host_player = (FxEntity){{0,0}}; /* explicit mode must not require a live player */
    float pos[3] = {-1.25f, 2.5f, 3.75f}, rot[3] = {12.5f,-25.0f,75.0f};
    const float bad[3] = {NAN,0,0};
    assert(!spooner_spawn_request_at(MODEL, bad, rot));
    assert(spooner_spawn_request_at(MODEL, pos, rot));
    pos[0] = rot[0] = 999;
    assert(!spooner_spawn_request(MODEL));
    for (int i = 0; i < 3; ++i) frame(0);
    assert(creates == 1 && game_pending && !adoptions && fx_host_count == 3);
    assert(at32(0x10) == 0x3f800000 && at32(0x14) == 0x80000000 && !at32(0x18));
    assert(!at32(0x20) && at32(0x24) == 0x3f800000 && !at32(0x28));
    assert(!at32(0x34) && at32(0x38) == 0x3f800000);
    assert(at32(0x40) == 0xbfa00000 && at32(0x44) == 0x40200000 && at32(0x48) == 0x40700000 && at32(0x4c) == 0xbfa00000);
    assert(at32(0x60) == (uint32_t)MODEL && at32(0x64) == (uint32_t)(MODEL >> 32) && at32(0x7c) == 0x1234);
    frame(1);
    assert(adoptions == 1 && fx_host_count == 6);
    uint64_t xyz[8] = {0xaaaa, 0xbbbb, UINT64_C(0x40200000bfa00000), 0x40700000, 1, 0, 0, 0};
    /* Independent Euler fixtures: float32(DAT_001d3a9c times angle in degrees). */
    uint64_t pyr[6] = {0xaaaa, 0xbbbb, UINT64_C(0xbedf66f33e5f66f3), 0x3fa78d36, 2, 1};
    assert(fx_host_calls[3].handler == SPOONER_SPAWN_NAT_RELEASE_MODEL);
    assert(fx_host_calls[4].handler == 0x6f69ae0 && fx_host_calls[4].slots == 8 && !memcmp(fx_host_calls[4].args, xyz, sizeof xyz));
    assert(fx_host_calls[5].handler == 0x6f61090 && fx_host_calls[5].slots == 6 && !memcmp(fx_host_calls[5].args, pyr, sizeof pyr));
    uint64_t h[2]; spooner_spawn_handle(h); assert(h[0] == 0xaaaa && h[1] == 0xbbbb);
    deny_adopt = 1;
    assert(spooner_spawn_request_at(MODEL, pos, rot));
    for (int i = 0; i < 4; ++i) frame(1);
    spooner_spawn_handle(h); assert(!h[0] && !h[1] && fx_host_count == 10);
    puts("creator ABI checks OK");
}

static void rpc(const char *name, const char *args)
{
    char buf[256] = "{\"id\":7";
    char *p = buf + strlen(buf);
    assert(ol_mcp_map((Slice){name, name + strlen(name)}, (Slice){args, args + strlen(args)}, &p, buf + sizeof buf - 1));
    *p = 0;
    puts(buf);
}

static void mcp(void)
{
    rpc("\"map_load\"", "{}");
    rpc("\"map_load\"", "{\"name\":\"../test.xml\"}");
    rpc("\"map_load\"", "{\"name\":\"sub/test.xml\"}");
    rpc("\"map_load\"", "{\"name\":\"sub\\\\test.xml\"}");
    rpc("\"map_load\"", "{\"name\":\"test.xml\",\"name\":\"other.xml\"}");
    rpc("\"map_status\"", "{\"extra\":true}");
    rpc("\"map_load\"", " { \"name\" : \"test.xml\" } ");
    rpc("\"map_load\"", "{\"name\":\"test.xml\"}");
    rpc("\"map_status\"", "{}");
}

static void parse(const char *path)
{
    FILE *f = fopen(path, "rb"); assert(f);
    int c;
    MapXml p;
    map_xml_init(&p);
    while ((c = fgetc(f)) != EOF) {
        int had_reference = p.have_reference;
        int r = map_xml_feed(&p, (unsigned char)c);
        if (r < 0) fprintf(stderr, "%s at byte %u\n", p.error, p.bytes);
        assert(r >= 0);
        if (p.have_reference && !had_reference)
            printf("ref %08" PRIx32 " %08" PRIx32 " %08" PRIx32 "\n", bits(p.reference[0]), bits(p.reference[1]), bits(p.reference[2]));
        if (r == MAP_XML_PLACEMENT) {
            MapPlacement *v = &p.placement;
            printf("%016" PRIx64 " %" PRIu32 " %s", v->model, v->initial_handle, v->hash_name);
            for (int i = 0; i < 3; ++i) printf(" %08" PRIx32, bits(v->pos[i]));
            for (int i = 0; i < 3; ++i) printf(" %08" PRIx32, bits(v->rot[i]));
            putchar('\n');
        }
    }
    assert(!ferror(f) && map_xml_finish(&p)); fclose(f);
}

int main(int argc, char **argv)
{
    assert(argc >= 2);
    if (!strcmp(argv[1], "parse")) { assert(argc == 3); parse(argv[2]); }
    else if (!strcmp(argv[1], "load")) {
        static char input[MAP_MAX_FILE]; /* The fake resident loader holds the fixture, not the menu. */
        assert(argc == 3);
        FILE *f = fopen(argv[2], "rb"); assert(f);
        unsigned n = (unsigned)fread(input, 1, sizeof input, f);
        assert(!ferror(f) && feof(f)); fclose(f);
        configure();
        load(input, n, 137);
        const MapStatus *s = until(MAP_DONE, 1);
        assert(s->placed == creates && s->placed == adoptions);
        printf("total=%u placed=%u skipped=%u failed=%u\n", s->total, s->placed, s->skipped, s->failed);
    }
    else if (!strcmp(argv[1], "ticks")) ticks();
    else if (!strcmp(argv[1], "abi")) abi();
    else if (!strcmp(argv[1], "mcp")) mcp();
    else assert(!"unknown case");
    return 0;
}
