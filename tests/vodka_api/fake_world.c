#include "vicehook.h"
#include <assert.h>
#include <math.h>
#include <string.h>

Entity actor, car;
int stage;

void population_script(void)
{
    int n, cap;
    Entity one, box;
    char text[5];
    VhScriptSpawns rows[2];
    assert(worldGetAll(VH_WORLD_PEDS, &actor, 1) == 1 && actor.b == 7);
    assert(!spawnObject(0, (Vector3){0}, &box));
    assert(!spawnPed(1, (Vector3){0}, NAN, &one));
    assert(!spawnVehicle(1, (Vector3){.x = NAN}, 1, &car));
    assert(!poolCapacity(VH_WORLD_PICKUPS, &n, &cap));
    assert(worldGetAll(4, NULL, 0) == -1 && worldGetAll(1, NULL, 1) == -1);
    assert(scriptSpawnCount(0, &n, &cap) && !n && cap > 0);
    assert(spawnVehicle(UINT64_C(0x100000001), (Vector3){.x = 2}, 30, &car));
    stage++;
    assert(entityOwnerSet(car, "garage"));
    assert(entityOwnerGet(car, text, sizeof text) == 6 && !strcmp(text, "gara"));
    assert(mapMarkerAddForEntity(car, 0));
    assert(spawnPed(2, (Vector3){0}, 0, &one));
    assert(worldGetAll(0, &one, 1) == 2 && one.b == 7);
    assert(spawnObject(3, (Vector3){0}, &box));
    assert(entityOwnerSet(box, "garage") && entitiesOwnedBy(NULL, &one, 1) == 2);
    assert(entityOwnerSet(box, "boxes") && entitiesOwnedBy("garage", &one, 1) == 1);
    assert(one.a == car.a && one.b == car.b && entityOwnerSet(box, NULL));
    assert(!entityOwnerSet(box, "") && !entityOwnerSet((Entity){0}, "other"));
    assert(scriptSpawnCounts(rows, 2) == 1 && rows[0].objects == 1 && rows[0].peds == 1);
    assert(rows[0].vehicles == 1 && scriptSpawnCount(1, &n, &cap) && n == 1);
    assert(poolCapacity(0, &n, &cap) && n == 2);
    stage++;
    scriptWait(0);
    assert(scriptSpawnCounts(NULL, 0) == 1 && scriptSpawnCount(1, &n, &cap) && !n);
    assert(!entityOwnerGet(car, text, 5) && !*text && !entitiesOwnedBy(NULL, NULL, 0));
    stage++;
}

void inventory_script(void)
{
    Ped p;
    uint32_t keys[4] = {0, 0, 9, 9};
    VhAmmo ammo;
    float spread;
    assert(worldGetAll(0, &p, 1) == 1 && itemInfoHas(1) && !itemInfoHas(40));
    assert(!itemInfoAdd(1, 2) && !itemInfoAdd(40, 0) && itemInfoAdd(40, 1));
    assert(!itemInfoRemove(1) && !giveItem(p, 40, 2));
    assert(!itemPriceAdd(40, 88) && itemPriceAdd(40, 1) && itemPriceHas(40));
    assert(!awardAdd(20, 40, 33) && awardAdd(20, 40, 1) && awardHas(20));
    assert(!awardRemove(1) && itemAwardGrant(20) && !itemAwardGrant(20));
    assert(wardrobeItems(p, NULL, 0) == 1 && wardrobeItems(p, keys, 1) == 1 && keys[0] == 40);
    assert(wardrobeItems(p, NULL, 1) == -1 && itemCount(p, 40) == 1);
    assert(shopItemAdd(1, 40, 5) && !shopItemAdd(1, 40, 5) && shopItemAdd(1, 40, 6));
    assert(shopItems(1, keys, 1) == 2 && keys[0] == 40 && keys[1] == 5 && keys[2] == 9);
    assert(shopItemRemove(1, 40, 0) && !shopItems(1, NULL, 0) && shopItems(8, NULL, 0) == -1);
    assert(awardRemove(20) && itemPriceRemove(40) && itemInfoRemove(40));
    assert(!giveItem(p, 3, 65536) && giveItem(p, 3, 10) && itemCount(p, 3) == 10);
    assert(!giveWeapon(p, 3) && giveWeapon(p, 2) && !giveWeapon(p, 2));
    assert(pedAmmo(p, &ammo, 1) == 1 && ammo.weapon == 2 && !pedAmmoSet(p, 2, 13, 16));
    assert(!pedAmmoSet(p, 2, 9, 8) && !pedAmmoSet(p, 2, 1, 100001));
    assert(pedAmmoSet(p, 2, 11, 30) && pedAmmo(p, &ammo, 1) == 1 && ammo.total == 30 && ammo.rounds == 11);
    assert(wheelItemAdd(2) && wheelItemRemove(2) && wheelItemHas(2));
    assert(itemInfoAdd(4, 2) && wheelItemAdd(4) && wheelItemHas(4));
    assert(wheelItemRemove(4) && !wheelItemHas(4) && pedAmmo(p, NULL, 0) == 1);
    assert(weaponStatGet(2, "accuracy_spread", &spread) && spread == 1);
    assert(!weaponStatSet(2, "other", 1) && !weaponStatSet(2, "accuracy_spread", NAN));
    assert(weaponStatSet(2, "accuracy_spread", 45) && weaponStatGet(2, "accuracy_spread", &spread) &&
           spread == 45);
    assert(weaponStatClear(0, NULL) && !weaponStatClear(2, NULL));
    assert(weaponStatGet(2, "accuracy_spread", &spread) && spread == 1);
}

void garage_script(void)
{
    Vehicle other;
    float val;
    uint32_t part, rgb, ids[2];
    VhWheel wheel;
    char plate[9];
    assert(spawnVehicle(1, (Vector3){0}, 0, &car));
    assert(spawnVehicle(2, (Vector3){0}, 0, &other));
    assert(vehicleModFits(car, 6) == 1 && vehicleModFits(other, 6) == 0 && vehicleModFits(other, 99) == -1);
    assert(vehiclePartValue(6, VH_PART_RIM_SIZE, &val) && val == .6f);
    assert(vehicleWheels(car, &wheel, 1) == 4 && wheel.radius > 0);
    assert(!vehicleHandlingSet(car, VH_HANDLING_MASS, 1) && vehicleHandlingSet(car, VH_HANDLING_MASS, 10));
    assert(!vehicleHandlingSet(car, VH_HANDLING_GEAR_COUNT, 2) &&
           !vehicleHandlingSet(car, VH_HANDLING_GEAR_RATIO(6), 1));
    assert(!vehicleHandlingSet(car, VH_HANDLING_GRIP, NAN) &&
           !vehicleHandlingSet(car, VH_HANDLING_TRACTION_BIAS, 1.1f));
    assert(vehicleHandlingGet(car, VH_HANDLING_MASS, &val) && val == 10);
    assert(vehicleHandlingGet(other, VH_HANDLING_MASS, &val) && val == 1500);
    vehicleHandlingReset((Entity){0});
    assert(vehicleHandlingGet(car, VH_HANDLING_MASS, &val) && val == 1500);
    assert(!vehiclePlateSet(car, "*") && vehiclePlateSet(car, "ab 1"));
    assert(!vehiclePlateGet(car, plate, 8) && vehiclePlateGet(car, plate, 9) && !strcmp(plate, "AB 1    "));
    assert(!paintNearest(0, 0, NULL, NULL, NULL) && paintNearest(1, 0, &part, &rgb, &val) && !rgb &&
           val == 0);
    assert(addVehiclePart(car, part) && addVehiclePart(car, 6) && !addVehiclePart(car, 0));
    assert(vehiclePaintNearest(car, 1, 0xfffffe, &part, &rgb, &val) && rgb == 0xffffff && val > 0 && val < 1);
    assert(getVehicleParts(car, ids, 2) == 2 && ids[0] == part && ids[1] == 6);
    assert(removeVehiclePart(car, 6) && !removeVehiclePart(car, 6));
    assert(vehicleSirenTraffic(car, 1) && vehiclePedal(car, VH_PEDAL_GAS, .5f, 100));
    assert(!vehiclePedal(car, 2, 1, 10) && !vehiclePedal(car, 0, 1, 201));
    scriptWait(0);
    assert(!vehiclePlateSet(car, "late"));
}

void wardrobe_script(void)
{
    Ped other;
    VhWornPiece piece;
    VhWornKey key;
    VhBodyControl body;
    uint32_t cats[] = {2, 3};
    assert(worldGetAll(0, &actor, 1) == 1 && !pedsDressed(NULL, 0));
    assert(pedWorn(actor, &piece, 1) == 2 && piece.item == 1);
    assert(pedWornKeys(actor, &key, 1) == 2 && key.hasKey);
    uint32_t saved = outfitSave(actor);
    assert(saved && pedWornRemove(actor, 1) && !pedWornRemove(actor, 1));
    assert(!pedWornRemoveCategories(actor, cats, 65) && pedWornRemoveCategories(actor, cats, 2));
    assert(!pedWorn(actor, NULL, 0) && pedWornEquip(actor, key.key));
    key.key[11] = 0;
    assert(!pedWornEquip(actor, key.key));
    assert(spawnPedOutfit(4, (Vector3){0}, 0, saved, &other) && pedWorn(other, NULL, 0) == 2);
    assert(outfitApply(actor, saved) && pedWorn(actor, NULL, 0) == 2);
    outfitRelease(saved);
    assert(!outfitApply(actor, saved));
    assert(pedBody(actor, &body, 1) == 2 && !pedBodySet(actor, body.id, 11));
    assert(pedBodySet(actor, body.id, -2) && pedBody(actor, &body, 1) == 2 && body.value == -2);
    assert(!pedBoneRotationSet(actor, 0, 1, 1, 1) && pedBoneRotationSet(actor, 1, 10, 20, 30));
    assert(!pedBoneTransformSet(actor, 1, 0, 2, 0, 1, 1, 1) &&
           pedBoneTransformSet(actor, 1, 0, 1, 0, 2, 2, 2));
    assert(cameraViewMode() == 0 && !cameraViewModeSet(1) && cameraViewModeSet(2) && cameraViewMode() == 2);
    float val;
    assert(!timecycleSet(0, 1) && timecycleSet(1, .5f) && timecycleVarSet(1, 2));
    assert(!timecycleVarSet(2, NAN) && timecycleVarGet(1, &val) && val == 2);
    scriptWait(0);
    pedBoneRotationClear(actor, 0);
    timecycleVarClear(0);
    timecycleClear();
    assert(timecycleVarGet(1, &val) && val == 1 && cameraViewModeSet(-1) && cameraViewMode() == 0);
    assert(spawnPed(1, (Vector3){0}, 0, &other));
    scriptWait(0);
    assert(pedsDressed(NULL, 0) == 1);
    pedBoneTransformClear(actor, 1);
}

void diagnostics_script(void)
{
    char buf[64];
    uint32_t error = 1;
    float most;
    int requests;
    VhUpdate row;
    assert(getGameVersion() == 42 && getHookVersion() == 0x010000);
    assert(!supportBundle(NULL, 0) && !supportBundle(buf, 4) && !buf[0]);
    assert(supportBundle(buf, sizeof buf) && !strcmp(buf, "ViceHook-support-1.zip"));
    assert(getGameBuildName(buf, 4) == 6 && !strcmp(buf, "Sim"));
    assert(getHookBuild(buf, 64) == 7 && !strcmp(buf, "1.0 dev"));
    assert(getLayerName(buf, 64) == 4 && !strcmp(buf, "test"));
    assert(getLogPath(buf, 64) == 8 && !strcmp(buf, "sink.log"));
    assert(getHookFeature("scriptWait") == 1 && getHookFeature("patternFind") == 0 &&
           getHookFeature("other") == -1);
    assert(!gameStoryKnown() && gameInView() && getPluginCount() == 2);
    assert(getPluginInfo(0, buf, 64, &error) == 5 && !error && !strcmp(buf, "probe"));
    assert(!getPluginNeeds(0, buf, 64) && getPluginInfo(1, buf, 64, &error) > 0 && error == VH_PLUGIN_NEEDS);
    assert(getPluginNeeds(1, buf, 64) > 0 && !strcmp(buf, "needs tools"));
    assert(getPluginTime(1, NULL) == -1 && getPluginInfo(2, NULL, 0, NULL) == -1);
    setPerfLog(TRUE);
    assert(updatesState() == -1 && !updatesCheck());
    updatesAnswer(FALSE);
    assert(!updatesCheck() && !updatesStatus(&requests) && !requests);
    updatesAnswer(TRUE);
    assert(updatesCheck() && !updatesCheck() && updatesStatus(NULL) == 1);
    scriptWait(0);
    assert(getPluginTime(0, &most) >= 0 && most == 0); /* old sample aged out */
    assert(updatesStatus(&requests) == 2 && requests == 1 && updatesList(&row, 1) == 1);
    assert(row.newer && !strcmp(row.latest, "v2") && !updatesCheck());
    scriptWait(0);
    assert(updatesCheck());
    updatesAnswer(FALSE);
    setPerfLog(FALSE);
}

void story_script(void)
{
    char buf[64];
    VhFlow f;
    uint32_t node, id, hash;
    assert(gameStoryKnown() && getFlowState(&f) && f.ticking && f.activeNodes == 2);
    assert(getFlowActiveNodes(&node, 1) == 2 && node == 19);
    assert(setFlowRunning(FALSE) && getFlowState(&f) && !f.ticking && setFlowRunning(TRUE));
    assert(flowRun("active", buf, 64) && strstr(buf, "19") && !flowRun("bogus", buf, 64));
    assert(scriptList(&id, &hash, 1) == 2 && id == 5 && hash == 3);
    uint64_t *cells = scriptStatics(5, 0), args[] = {1, 8}, ret[16];
    assert(cells && !scriptStatics(5, 4) && cells[1] == 2);
    assert(scriptFunctionCall(3, 1, args, 2, ret, 1) && cells[1] == 10 && ret[0] == 10);
    assert(!scriptFunctionCall(3, 1, args, 2, ret, 17));
    assert(scriptNativeAs(7, 1, NULL, 0, ret, 2) && ret[0] == 7 && ret[1] == 4);
    assert(!scriptNativeAs(6, 1, NULL, 0, ret, 2) && !scriptNativeAs(7, 1, NULL, 0, ret, 5));
    assert(moneyGet(0) == 30 && !moneyAdd(0, -31) && moneyAdd(0, -30) && moneyGet(0) == 0);
    assert(!moneyAdd(1, INT64_MIN) && !moneyAdd(3, 1) && !moneyAdd(1, 1));
    assert(!moneyAdd(2, 16777217) && moneyAdd(2, 16777216) && moneyGet(2) == 16777216);
    assert(addStoryCash() && moneyGet(0) == 250000);
    assert(!holdGameSaves(100) && !autosaveRunning());
    scriptWait(0);
    assert(holdGameSaves(50) == 7);
    dropHeldSaves(2);
    scriptWait(0);
    assert(!autosaveRunning());
    scriptWait(0);
    assert(autosaveRunning() == 1 && !holdGameSaves(0));
}

void fields_script(void)
{
    char buf[64];
    double value;
    assert(gameFieldInfo("weather.snow_level", buf, sizeof buf) == 1 && strstr(buf, "world"));
    assert(gameFieldInfo("unmapped", NULL, 0) == -1 && !gameFieldSet((Entity){0}, "weather.snow_level", NAN));
    assert(gameFieldSet((Entity){0}, "weather.snow_level", .6));
    assert(gameFieldGet((Entity){0}, "weather.snow_level", &value) && value == .6);
    assert(spawnVehicle(1, (Vector3){0}, 0, &car));
    assert(!gameFieldSet(actor, "vehicle.top_speed_modifier", 1));
    assert(gameFieldSet(car, "vehicle.top_speed_modifier", 1.5));
    assert(gameFieldGet(car, "vehicle.top_speed_modifier", &value) && value == 1.5);
    scriptWait(0);
    assert(!gameFieldGet(car, "vehicle.top_speed_modifier", &value));
}

static int observations;
static void observe_id(uint64_t id, const uint64_t *args, int argc, const uint64_t *ret)
{
    assert(id == 1 && !args && !argc && ret[0] == 7 && ret[1] == 4);
    assert(!nativeWatch(1, observe_id) && !nativeCall());
    ++observations;
}
void observer_script(void)
{
    uint64_t cells[2];
    assert(!nativeWatch(0, observe_id) && !nativeWatch(1, NULL));
    assert(nativeWatch(1, observe_id) && nativeWatch(1, observe_id));
    assert(scriptNativeAs(7, 1, NULL, 0, cells, 2) && !observations);
    scriptWait(0);
    assert(observations == 0);
    scriptWait(0);
    assert(observations == 1);
    scriptWait(0);
    assert(observations == 1);
}

/* Only the driver's tagged color records are a fixture image. */
void color_fixture(void *data, size_t size)
{
    int count = 7;
    char text[96];
    char *bytes = data;
    assert(!gameImageSet(bytes + 1, size) && !gameImageSet(data, size - 1));
    assert(!gameFn("fixture.blue") && !patternFind("42 4C 55 45", &count) && !count);
    assert(gameImageSet(data, size) && !gameImageSet(data, size));
    assert(getHookFeature("patternFind") == 1 && getGameImage(NULL) == data);
    assert(patternFind("42 4C 55 45 ?", &count) == bytes + 4 && count == 2);
    assert(patternFind("42 4C 55 45 ??", NULL) == bytes + 4);
    assert(!patternFind("42 4C 55 ?", &count) && !count);
    assert(gameFn("fixture.blue") == bytes + 4 && gameFn("fixture.gold") == bytes + 9);
    assert(!gameFn("unknown") && !gameFn(NULL));
    int len = getPatterns(text, sizeof text);
    assert(len == (int)strlen(text) && strstr(text, "2 of 2"));
    assert(getPatterns(text, 4) == len && !strcmp(text, "2 o"));
    assert(memWrite(bytes + 9, "NONE", 4));
    assert(!gameFn("fixture.gold") && !patternFind("47 4F 4C 44", &count) && !count);
    assert(getPatterns(text, sizeof text) > len && strstr(text, "not found: fixture.gold"));
}
