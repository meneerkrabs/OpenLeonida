#include "host.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void (*exercise)(void);
static BOOL start(HMODULE mod, DWORD why, void *reserved)
{
    (void)reserved;
    if (why == DLL_PROCESS_ATTACH) scriptRegister(mod, exercise);
    return TRUE;
}

static VwHost host;
static void begin(void (*script)(void))
{
    exercise = script;
    assert(vw_attach(&host, &host, start, NULL));
}

extern void population_script(void);
extern Entity actor, car;
extern int stage;

static void population(void)
{
    begin(population_script);
    assert(worldGetAll(0, NULL, 0) == -1 && !spawnPed(2, (Vector3){0}, 0, &actor));
    assert(vw_world_start((Ped){1, 7}) && !vw_world_start((Ped){2, 7}));
    assert(vw_tick(1) && stage == 0);
    assert(vw_tick(2) && stage == 1);
    assert(vw_tick(3) && vw_tick(4) && stage == 2);
    assert(!vw_retire((Vehicle){car.a, car.b + 1}) && vw_retire(car) && !vw_retire(car));
    assert(vw_tick(5) && stage == 3);
    vw_detach();
    puts("OK: two-cell world handles, cooperative spawns, per-script counts, retirement and tags");
}

extern void inventory_script(void);
static void inventory(void)
{
    begin(inventory_script);
    assert(vw_world_start((Ped){1, 7}) && !itemInfoHas(1));
    assert(vw_tick(0) && vw_tick(1) && vw_tick(2));
    assert(!vw_tick(3));
    vw_detach();
    puts("OK: stock vs cloned definitions, awards, shop pairs, wheel ownership, ammo and stat reset");
}

extern void garage_script(void);
static void garage(void)
{
    begin(garage_script);
    VwControls ctrl;
    assert(vw_world_start((Ped){1, 7}) && vw_tick(0) && vw_tick(1) && vw_tick(2));
    assert(vw_controls(car, &ctrl) && ctrl.siren && ctrl.gas == .5f);
    assert(vw_tick(1001) && vw_controls(car, &ctrl) && !ctrl.gas);
    vw_detach();
    puts("OK: per-car handling, plate deadline, CIE76 paint, slot replacement and pedal expiry");
}

extern void wardrobe_script(void);
static void wardrobe(void)
{
    begin(wardrobe_script);
    VwPose pose;
    uint32_t key;
    float strength;
    assert(vw_world_start((Ped){1, 7}));
    for (int i = 0; i < 5; i++) assert(vw_tick(i));
    assert(vw_pose(actor, 1, &pose) && pose.rotated && pose.rotation.x == 10 && pose.transformed);
    assert(vw_modifier(&key, &strength) && key == 1 && strength == .5f);
    assert(vw_tick(5) && vw_pose(actor, 1, &pose) && !pose.rotated && pose.transformed);
    assert(!vw_modifier(&key, &strength) && vw_tick(6) && vw_tick(7));
    assert(vw_pose(actor, 1, &pose) && !pose.transformed);
    vw_detach();
    puts("OK: saved looks, equip keys, dressed frame, independent bone layers, camera and environment");
}

static int perf_lines;
static void count_perf(const char *msg)
{
    if (!strncmp(msg, "perf:", 5)) ++perf_lines;
}
extern void diagnostics_script(void);
static void diagnostics(void)
{
    begin(diagnostics_script);
    VwProfile p = {42,         0x010000, "SimOne",      "1.0 dev", "test",
                   "sink.log", "probe",  "needs tools", false,     true};
    VhUpdate u = {.name = "sim", .latest = "v2", .newer = 1, .answered = 1};
    assert(vw_profile(&p) && vw_update_source(&u, 1));
    u.latest[1] = '9';
    assert(vw_tick(1) && vw_tick(10001) && perf_lines == 1 && vw_tick(60001));
    char path[64] = "old";
    assert(getPluginTime(0, NULL) > 0);
    assert(!updatesState() && !updatesList(NULL, 0));
    vw_detach();
    assert(!supportBundle(path, sizeof path) && !*path);
    puts("OK: host identity, diagnostics, measured slices, consent, offline update cooldown");
}

extern void story_script(void);
static void story(void)
{
    begin(story_script);
    VwStory s = {.flow = {1, 1, 0, 2},
                 .nodes = {19, 24},
                 .balances = {30, INT64_MAX, 0, 2},
                 .checking = true,
                 .scripts = {{5, 3, {0, 2}}, {7, 4, {0}}},
                 .count = 2};
    assert(!gameStoryKnown() && holdGameSaves(1) == UINT32_MAX && autosaveRunning() == -1);
    assert(vw_story(&s) && vw_tick(10) && vw_save_request(7));
    assert(vw_tick(20) && !vw_saved() && vw_tick(70) && vw_saved() == 5);
    assert(vw_tick(71) && !vw_tick(72) && !autosaveRunning());
    vw_detach();
    puts("OK: synthetic story, node restart guard, script cells, account limits and in-memory save bits");
}

extern void canvas_script(void);
static void canvas(void)
{
    begin(canvas_script);
    extern int overlay;
    uint32_t pixel, bg[64 * 64] = {0};
    bg[48 * 64 + 25] = 0xffffffff;
    assert(vw_background(bg));
    assert(vw_set_input(true, 0, NULL, 0) && vw_tick(0));
    assert(vw_set_input(true, 0, NULL, 0));
    assert(vw_pixel(false, 50, 50, &pixel) && pixel == 0xff0000ff);
    assert(vw_pixel(false, 60, 8, &pixel) && pixel == 0x00ff00ff);
    assert(vw_pixel(false, 2, 2, &pixel) && pixel == 0x0000ffff);
    assert(vw_pixel(false, 20, 16, &pixel) && pixel == 0xffffffff);
    assert(vw_pixel(false, 8, 50, &pixel) && (pixel >> 24) > 0 && ((pixel >> 8) & 255) > 0);
    assert(vw_pixel(false, 26, 48, &pixel) && pixel && pixel != 0xffffffff);
    assert(vw_pixel(true, 4, 4, &pixel) && pixel == 0xff0000ff);
    assert(vw_tick(1) && vw_pixel(false, 50, 50, &pixel) && !pixel);
    assert(!vw_pixel(true, 4, 4, &pixel));
    vw_detach();
    puts("OK: CPU raster, nested mask and clip, layer replay, phone lease, PNG capture");
}

extern void images_script(void);
static void images(void)
{
    begin(images_script);
    uint32_t p;
    assert(vw_tick(0));
    assert(vw_pixel(false, 5, 5, &p) && p == 0xff0000ff);
    assert(vw_pixel(false, 44, 6, &p) && p == 0x00ff00ff);
    assert(vw_pixel(false, 6, 40, &p) && p == 0xff0000ff);
    assert(vw_pixel(false, 60, 60, &p) && p == 0xff0000ff);
    assert(vw_tick(1) && vw_pixel(false, 6, 6, &p) && p == 0x0000ffff);
    assert(vw_pixel(false, 52, 52, &p) && p == 0x00ffffff);
    vw_detach();
    puts("OK: PNG readback, pixel copy and deferred replacement, crop, additive and SDF blends");
}

extern void glyphs_script(void);
static void glyphs(void)
{
    begin(glyphs_script);
    assert(vw_tick(0) && vw_tick(1));
    for (int q = 0; q < 4; q++) {
        uint32_t p, seen = 0;
        for (int x = q * 16; x < q * 16 + 16; ++x)
            for (int y = 0; y < 14; y++) {
                assert(vw_pixel(false, x, y, &p));
                seen |= p;
            }
        assert(seen);
    }
    uint32_t p;
    assert(vw_pixel(false, 60, 61, &p) && p);
    assert(!vw_tick(5000) && vw_pixel(false, 60, 61, &p) && !p);
    vw_detach();
    puts("OK: synthetic bitmap fonts, asynchronous atlases, SDF coverage and timed notifications");
}

extern void sound_script(void);
static void sound(void)
{
    begin(sound_script);
    int16_t a[] = {10, 20, 30}, b[] = {100, 200}, sample;
    uint64_t icon;
    assert(vw_pcm(L"mix/b", b, 2) && vw_pcm(L"mix/a", a, 3) && vw_listener((Vector3){0}, true));
    a[1] = 0;
    assert(vw_tick(0) && vw_tick(1) && vw_mix(&sample, &icon) && sample == 110);
    assert(vw_tick(3) && vw_tick(4) && vw_mix(&sample, &icon) && sample == 20 && icon == 72);
    assert(vw_listener((Vector3){0}, false) && vw_tick(5) && vw_mix(&sample, &icon) && !sample);
    vw_detach();
    puts("OK: PCM copy, sample clock, loop, spatial attenuation, station selection and radio off");
}

extern void assets_script(void);
static void assets(void)
{
    begin(assets_script);
    VhStreamFile f = {.name = "asset", .type = 67, .key = 3};
    assert(vw_manifest("mod.zip", "sample", &f));
    uint8_t bytes[64 * 64 * 4];
    assert(vw_tick(0) && !vw_store_read("test", 12, 4, bytes, 4));
    assert(vw_store_read("test", 12, 3, bytes, 4) && bytes[0] == 1);
    assert(vw_store_read("test", 1, sizeof bytes, bytes, sizeof bytes) && bytes[(50 * 64 + 50) * 4] == 255);
    for (int i = 1; i <= 8; i++) assert(vw_tick(i));
    vw_detach();
    puts("OK: catalog and thumbnail readiness, copied swaps, FIFO virtual mod jobs and streams");
}

extern void fields_script(void);
static void fields(void)
{
    begin(fields_script);
    assert(vw_world_start((Ped){1, 7}) && vw_tick(0) && vw_tick(1));
    assert(vw_retire(car) && vw_tick(2));
    vw_detach();
    puts("OK: typed world vs vehicle fields, invalid values and stale entities");
}

extern void reset_script(void);
extern int generations;
static void stale(void)
{
    int16_t one = 1;
    begin(reset_script);
    assert(vw_pcm(L"one", &one, 1) && vw_world_start((Ped){91, 2}));
    assert(vw_tick(1) && generations == 1);
    assert(vw_tick(2) && generations == 2);
    vw_detach();
    assert(getPluginCount() == 0 && layerBegin(0) == -1 && !itemInfoHas(1));
    puts("OK: reload drops pending work and owned handles; capabilities require providers");
}

extern void presentation_script(void);
static void presentation(void)
{
    begin(presentation_script);
    assert(vw_queue_present() && !vw_queue_present() && vw_tick(0));
    assert(vw_queue_present() && vw_tick(1) && vw_tick(2));
    assert(vw_tick(2000) && vw_tick(2001));
    vw_detach();
    puts("OK: headless frame callback order, cancellation and two-second expiry");
}

extern void observer_script(void);
static void observer(void)
{
    begin(observer_script);
    VwStory s = {.scripts = {{7, 4, {0}}}, .count = 1};
    assert(!vw_story_identity(7) && vw_story(&s) && vw_tick(1));
    assert(!vw_story_identity(0) && vw_story_identity(7) && !vw_story_identity(7));
    assert(vw_tick(2) && vw_tick(3) && vw_tick(4));
    vw_detach();
    puts("OK: deduplicated observer of a fictional story operation, not plugin calls");
}

extern void color_fixture(void *, size_t);
static void no_script(void)
{
}
static void palette(void)
{
    char table[] = "VWF1BLUE0GOLD1BLUE2";
    VwHost local = {.arena = table, .bytes = sizeof table - 1};
    assert(vw_attach(&local, &local, NULL, no_script));
    table[0] = 'X';
    assert(!gameImageSet(table, local.bytes));
    table[0] = 'V';
    color_fixture(table, local.bytes);
    vw_detach();
    assert(!gameFn("fixture.blue") && !gameImageSet(table, local.bytes));
    assert(vw_attach(&local, &local, NULL, no_script));
    assert(getGameBase() == table && !gameImageSet(table, local.bytes));
    vw_detach();
    puts("OK: one-time color table, marker counts, named data and diagnostics, no executable");
}

void batch_tests(const char *dir)
{
    host.storage_dir = dir;
    population();
    inventory();
    garage();
    wardrobe();
    host.log = count_perf;
    diagnostics();
    story();
    canvas();
    images();
    glyphs();
    sound();
    assets();
    stale();
    presentation();
    observer();
    palette();
    fields();
}
