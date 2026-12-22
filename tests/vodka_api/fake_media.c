#include "vicehook.h"
#include <assert.h>
#include <math.h>
#include <string.h>

void canvas_script(void)
{
    int overlay, snapshot;
    const uint8_t mask[] = {0, 255};
    const float points[] = {0, 0, .25f, 0, 0, .25f};
    assert(!phoneScreenShow(9999));
    overlay = layerBegin(0);
    assert(overlay > 0 && layerBegin(0) == -1);
    drawRect(0, 0, .5f, .5f, 0xff0000ff);
    layerEnd();
    assert(phoneScreenShow(overlay));
    layerDraw(overlay, .5f, .5f);
    clipBegin(0, 0, 1, .5f);
    beginMask(mask, 2, 1);
    drawRect(0, 0, 1, 1, 0x00ff00ff);
    endMask();
    clipEnd();
    drawPoly(points, 3, 0x0000ffff);
    drawLine(.25f, .25f, .5f, .25f, .05f, 0xffffffff);
    drawGradient(0, .5f, .25f, .5f, 0xff0000ff, 0x0000ffff, 0, 0, 0);
    drawBlur(.25f, .5f, .25f, .5f, .1f, 0);
    drawRect(NAN, 0, 1, 1, 0xffffffff);
    assert(!captureScreen("../bad.png", 1));
    snapshot = captureScreen("frame.png", 1);
    assert(snapshot > 0 && !captureScreenState(snapshot));
    scriptWait(0);
    assert(captureScreenState(snapshot) == 1 && captureScreenState(-9) == -1);
    assert(phoneScreenShow(0));
    layerFree(overlay);
    assert(!phoneScreenShow(overlay));
    layerDraw(overlay, 0, 0);
}

void images_script(void)
{
    int w, h, n, ms;
    int file = createTexture("frame.png");
    assert(file >= 0 && file == createTexture("frame.png") && createTexture("../bad.png") == -1);
    releaseTexture(file);
    preloadTextures(&file, 1);
    assert(getImageInfo(file, &w, &h, &n, &ms) && w == 64 && h == 64 && n == 1 && !ms);
    uint32_t px[] = {0xffff0000, 0xff00ff00};
    assert(!setTexturePixels(file, px, 1, 1) && createTextureFromPixels(px, 8193, 1) == -1);
    int tex = createTextureFromPixels(px, 2, 1);
    assert(tex >= 0);
    px[0] = 0xff0000ff;
    assert(setTexturePixels(tex, px, 1, 1));
    drawImage(tex, 0, 0, .5f, .5f, 1);
    drawImageFrame(file, 0, .5f, .5f, .5f, .5f, 1);
    drawImagePart(tex, 1, 0, 1, 1, .5f, 0, .5f, .5f, 1);
    drawImageAdd(tex, 0, .5f, .5f, .5f, 0xffffff80);
    scriptWait(0);
    assert(getImageInfo(tex, &w, NULL, NULL, NULL) && w == 1);
    drawImage(tex, 0, 0, 1, 0, 1);
    drawImagePartSdf(tex, 0, 0, 1, 1, .5f, .5f, .5f, .5f, 0x00ffffff, 4);
}

void glyphs_script(void)
{
    int id, w, h;
    float em, spread, asc, desc;
    char buf[64];
    VhAtlasPlace g;
    int font = createFont("Fixture", 700, 0);
    assert(font >= 64 && createFont("Fixture", 700, 0) == font && createFont("missing", 0, 0) == -1);
    assert(getTextWidth("A ", .1f) > getTextWidthFont("A", .1f, font));
    VhTextStyle style = {.size = sizeof style, .font = font, .textSize = .2f, .rgba = 0xff0000ff};
    int s = textStyleCreate(&style);
    assert(s >= 0 && textStyleCreate(&style) == s);
    style.size = 7;
    assert(textStyleCreate(&style) == -1);
    assert(!gameAtlas(NULL, NULL, NULL, NULL) && !gameAtlasError(buf, 64));
    assert(gameAtlasAt(NULL, 7, NULL, NULL, NULL) == -1 && gameAtlasAtError(NULL, 7, buf, 64) == -1);
    assert(!gameAtlasAt(NULL, 16, NULL, NULL, NULL) && !gameAtlasAt("fixture", 16, NULL, NULL, NULL));
    assert(gameAtlasSdf("missing", NULL, NULL, NULL, NULL, NULL) == -1 &&
           gameAtlasSdfError("missing", buf, 64) > 0);
    assert(!gameAtlasSdf("fixture", NULL, NULL, NULL, NULL, NULL));
    scriptWait(0);
    assert(gameAtlas(&id, &w, &h, &em) == 1 && h == 32 && em == 32 && w > h);
    assert(gameAtlasFont(0, buf, 64, &asc, &desc) && !strcmp(buf, "Fixture") && asc > desc);
    assert(gameAtlasGlyph(buf, 'A', &g) && g.advance > 0 && !gameAtlasGlyph(buf, 0, &g));
    assert(gameAtlasIconName(0, buf, 64) && gameAtlasIcon(buf, &g));
    assert(gameAtlasAtIcon(16, buf, &g) && g.h == 16 && gameAtlasAtGlyph("fixture", 16, "FIXTURE", 'A', &g));
    assert(gameAtlasSdf("fixture", &id, &w, &h, &em, &spread) == 1 && spread == 6);
    assert(gameAtlasSdfGlyph("fixture", "fixture", 'A', &g) && g.h == 60);
    drawText("A", 0, 0, .2f, 0x0000ffff, 0);
    drawTextFont("I", .25f, 0, .2f, 0x00ff00ff, 0, font);
    drawTextStyled("A", .5f, 0, .25f, .2f, s);
    drawGameText("fixture", "A", .75f, 0, .25f, .2f, s);
    showNotification("A");
}

void sound_script(void)
{
    char buf[64];
    uint64_t n;
    float gain;
    assert(!audioPlay(L"unknown", 1, 0) && audioError(buf, 64) > 0);
    int a = audioPlay(L"mix/a", .5f, 0), b = audioPlayAt(L"mix/b", (Vector3){.x = 1}, 2, 1, 1);
    assert(a > 0 && b > 0 && audioPlaying(a) == 1 && !audioVolume(a, NAN));
    assert(!audioMove(a, (Vector3){0}) && audioState(b, &n, &gain) && !gain);
    scriptWait(0);
    assert(audioState(b, &n, &gain) && n == 1 && gain == .5f);
    assert(audioMove(b, (Vector3){.x = 2}) && audioVolume(a, .25f));
    scriptWait(0);
    assert(!audioPlaying(a) && audioState(b, &n, &gain) && n == 3 && !gain);
    assert(audioStop(b) && audioPlaying(b) == -1 && !audioStop(b));
    assert(!radioStationAdd("Empty", "Empty FM", L"absent"));
    uint32_t station = radioStationAdd("Drive", "Drive FM", L"mix");
    assert(station && !radioStationAdd("DRIVE", "duplicate", L"mix"));
    assert(radioStationIcon(station, 72) && radioStationTune(station));
    scriptWait(0);
    assert(radioStationNow() == station);
    scriptWait(0);
    assert(radioStationRemove(station) && !radioStationNow() && !radioStationTune(station));
}

void assets_script(void)
{
    VhStreamFile f;
    char buf[256];
    uint8_t data[4] = {1, 2, 3, 4};
    assert(streamFiles(0, NULL, 0) == 0 && rpfModInfo(buf, sizeof buf) > 0 && strstr(buf, "offline"));
    int bad = rpfModInstall("absent"), install = rpfModInstall("mod.zip"), list = rpfModList();
    assert(bad > 0 && install > bad && list > install && rpfModJobState(list) == VH_RPFMOD_QUEUED);
    assert(rpfModJobOutput(-1, buf, 4) == -1 && rpfModJobState(0) == VH_RPFMOD_UNKNOWN);
    assert(catalogGet("bad", NULL, 0) == -1 && catalogGetError(buf, sizeof buf) > 0);
    assert(!catalogGet("vehicle", NULL, 0));
    assert(thumbGet("vehicle", "1", 16) == -1 && thumbGetError(buf, sizeof buf) > 0);
    assert(thumbGet("vehicle", "0000000000000001", 16) == -2);
    int swap = textureSwapAdd(NULL, 12, 3, 4, data);
    data[0] = 99;
    int png = textureReplace("test", 1, "frame.png");
    assert(swap > 0 && png > 0 && !textureSwapReads(png));
    scriptWait(0);
    assert(textureSwapReads(swap) == 1 && textureSwapReads(png) == 1 && textureSwapRemove(swap));
    assert(textureSwapReads(swap) == -1 && !textureSwapRemove(swap));
    assert(rpfModJobState(bad) == VH_RPFMOD_RUNNING);
    assert(catalogGet("vehicle", buf, sizeof buf) > 0 && strstr(buf, "0000000000000001"));
    int thumb = thumbGet("vehicle", "0000000000000001", 16), w;
    assert(thumb >= 0 && getImageInfo(thumb, &w, NULL, NULL, NULL) && w == 16);
    for (int i = 0; i < 5; i++) scriptWait(0);
    assert(rpfModJobState(bad) == VH_RPFMOD_FAILED && rpfModJobState(install) == VH_RPFMOD_DONE);
    assert(rpfModJobOutput(list, buf, sizeof buf) > 0 && strstr(buf, "sample"));
    assert(streamFiles(67, &f, 1) == 1 && f.key == 3 && !streamFiles(1, NULL, 0));
    int rm = rpfModUninstall("sample");
    scriptWait(0);
    scriptWait(0);
    assert(rpfModJobState(rm) == VH_RPFMOD_DONE && streamFiles(0, NULL, 0) == 0);
}
/* Re-entered by the same module after a host reload. No driver access. */
int generations;
void reset_script(void)
{
    static int voice, tex, layer, job, swap;
    static uint32_t outfit;
    static Ped player;
    ++generations;
    if (generations == 1) {
        uint32_t px = 0xffffffff;
        assert(worldGetAll(0, &player, 1) == 1 && getHookFeature("spawnVehicle") == 1);
        assert(itemInfoAdd(100, 1) && (outfit = outfitSave(player)));
        voice = audioPlay(L"one", 1, TRUE);
        tex = createTextureFromPixels(&px, 1, 1);
        assert(voice > 0 && tex >= 0 && setTexturePixels(tex, &px, 1, 1));
        layer = layerBegin(0);
        assert(layer > 0);
        drawRect(0, 0, 1, 1, px);
        swap = textureSwapAdd(NULL, 0, 1, 4, &px);
        job = rpfModList();
        assert(swap > 0 && job > 0);
        pluginsReload();
        scriptWait(0);
        assert(0);
    }
    assert(generations == 2 && !getHookFeature("spawnVehicle") && !getHookFeature("moneyAdd"));
    assert(!getHookFeature("memWrite") && !getHookFeature("nativeCall"));
    assert(!itemInfoHas(100) && !outfitApply(player, outfit) && !worldGetAll(0, NULL, 0));
    assert(audioPlaying(voice) == -1 && !getImageInfo(tex, NULL, NULL, NULL, NULL));
    assert(!phoneScreenShow(layer) && layerBegin(layer) == -1);
    assert(textureSwapReads(swap) == -1 && rpfModJobState(job) == VH_RPFMOD_UNKNOWN);
    assert(!getHookFeature("getFlowState") && !gameStoryKnown());
}

static int frame_id, peer_id, seen_frames;
static void never_present(const VhPresent *p, void *ctx)
{
    (void)p;
    (void)ctx;
    assert(0);
}
static void on_frame(const VhPresent *p, void *ctx)
{
    assert(ctx == &seen_frames && p->size == sizeof *p && p->width == 64 && p->height == 64);
    assert(!p->device && !p->commandList && !p->rtv && !p->backBuffer && presentSeen());
    assert(!nativeCall());
    if (!seen_frames) {
        assert(presentUnregister(peer_id));
        peer_id = presentRegister(never_present, NULL);
        assert(peer_id > 0);
    }
    ++seen_frames;
    scriptWait(0); /* no script stack in a frame callback */
}
void presentation_script(void)
{
    assert(!presentSeen() && !presentRegister(NULL, NULL));
    frame_id = presentRegister(on_frame, &seen_frames);
    peer_id = presentRegister(never_present, NULL);
    assert(frame_id > 0 && peer_id > 0 && !presentUnregister(0));
    scriptWait(0);
    assert(seen_frames == 1 && presentSeen() && presentUnregister(peer_id));
    scriptWait(0);
    assert(seen_frames == 2 && presentUnregister(frame_id) && !presentUnregister(frame_id));
    scriptWait(0);
    assert(presentSeen() && seen_frames == 2);
    scriptWait(0);
    assert(!presentSeen() && seen_frames == 2);
}
