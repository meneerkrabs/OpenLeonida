/* Offline, source-level C11 declarations, not a Windows binary ABI.
 * Adapted from 0x000NULL/vicehook c787bd1 sdk/inc/{main,types}.h (MIT).
 * Copyright (c) 2026 Ethan Aldrich. See LICENSE.vicehook and docs/VODKA-API.md.
 * Only the subset marked "Loopback" there is implemented by this fixture.
 */
#ifndef VICEWAVE_VICEHOOK_H
#define VICEWAVE_VICEHOOK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
#define VH_STATIC_ASSERT static_assert
extern "C" {
#else
#define VH_STATIC_ASSERT _Static_assert
#endif

typedef void *HMODULE;
typedef uint32_t DWORD;
typedef uint16_t WORD;
typedef int16_t SHORT;
typedef uint8_t BYTE;
typedef int BOOL;
typedef uint64_t Any;
typedef uint32_t Hash;
#define TRUE 1
#define FALSE 0
#define DLL_PROCESS_ATTACH 1
#define DLL_PROCESS_DETACH 0

#pragma pack(push, 1)
typedef struct Entity { uint64_t a, b; } Entity;
typedef Entity Ped;
typedef Entity Vehicle;
typedef Entity Object;
typedef struct Vector3 { float x, y, z, _w; } Vector3;
#pragma pack(pop)
VH_STATIC_ASSERT(sizeof(Entity) == 16, "two cells");
VH_STATIC_ASSERT(sizeof(Vector3) == 16, "two cells");


/* Scripts */
void scriptRegister(HMODULE module, void (*main)(void));
void scriptUnregister(HMODULE module);
void scriptRegisterAdditionalThread(HMODULE module, void (*main)(void));
void scriptWait(DWORD ms);
#define WAIT(ms) scriptWait(ms)

/* Natives */
void nativeInit(uint64_t id);
void nativePush64(uint64_t cell);
uint64_t* nativeCall(void);
BOOL nativeExists(uint64_t id);

/* Keyboard and pad */
typedef void (*KeyboardHandler)(DWORD key, WORD repeats, BYTE scanCode, BOOL isExtended,
                                BOOL isWithAlt, BOOL wasDownBefore, BOOL isUpNow);
void keyboardHandlerRegister(KeyboardHandler handler);
void keyboardHandlerUnregister(KeyboardHandler handler);
#define VH_BLOCK_KEYBOARD 1
#define VH_BLOCK_PAD_NAV 2
#define VH_BLOCK_MOUSE 4
#define VH_BLOCK_MOUSE_POINTER 8
void blockGameInput(uint32_t what);
void blockGameKey(int vk);
int keyToText(DWORD vk, char* out, int cap);
typedef struct VhPad {
    WORD buttons;
    BYTE leftTrigger, rightTrigger;
    SHORT thumbLX, thumbLY, thumbRX, thumbRY;
} VhPad;
VH_STATIC_ASSERT(sizeof(VhPad) == 12, "VhPad keeps its size for good");
BOOL getPadState(VhPad* out);
#define VH_PAD_XBOX 1
#define VH_PAD_PLAYSTATION 2
#define VH_PAD_OTHER 3
int getPadKind(void);
typedef struct VhMouse {
    uint32_t size;
    float x, y;
    BOOL inside;
    uint32_t buttons;
    int32_t wheel;
} VhMouse;
VH_STATIC_ASSERT(sizeof(VhMouse) == 24, "VhMouse keeps its size for good");
BOOL getMouseState(VhMouse* out);

/* Overlay drawing */
void drawRect(float x, float y, float w, float h, uint32_t rgba);
void drawText(const char* utf8, float x, float y, float size, uint32_t rgba, int align);
float getTextWidth(const char* utf8, float size);
int createTexture(const char* utf8Path);
void drawImage(int texture, float x, float y, float w, float h, float opacity);
int createTextureFromPixels(const uint32_t* bgra, int width, int height);
BOOL setTexturePixels(int texture, const uint32_t* bgra, int width, int height);
void showNotification(const char* utf8);
void drawTextFont(const char* utf8, float x, float y, float size, uint32_t rgba, int align, int font);
void drawPoly(const float* xy, int n, uint32_t rgba);
void drawLine(float x1, float y1, float x2, float y2, float width, uint32_t rgba);
void beginMask(const uint8_t* alpha, int w, int h);
void endMask(void);
void drawImageAdd(int texture, float x, float y, float w, float h, uint32_t tint);
void preloadTextures(const int* ids, int n);
void releaseTexture(int texture);
int createFont(const char* utf8PathOrFamily, int weight, BOOL italic);
float getTextWidthFont(const char* utf8, float size, int font);
BOOL getImageInfo(int texture, int* width, int* height, int* frames, int* durationMs);
void drawImageFrame(int texture, int frame, float x, float y, float w, float h, float opacity);
void drawImagePart(int texture, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float opacity);
typedef struct VhAtlasPlace { int x, y, w, h; float originX, originY, advance; } VhAtlasPlace;
int gameAtlas(int* texture, int* width, int* height, float* em);
int gameAtlasError(char* out, int cap);
BOOL gameAtlasFont(int index, char* name, int cap, float* ascent, float* descent);
BOOL gameAtlasGlyph(const char* font, uint32_t code, VhAtlasPlace* out);
BOOL gameAtlasIcon(const char* name, VhAtlasPlace* out);
BOOL gameAtlasIconName(int index, char* name, int cap);
int gameAtlasAt(const char* font, float em, int* texture, int* width, int* height);
int gameAtlasAtError(const char* font, float em, char* out, int cap);
BOOL gameAtlasAtGlyph(const char* atlasFont, float em, const char* font, uint32_t code, VhAtlasPlace* out);
BOOL gameAtlasAtIcon(float em, const char* name, VhAtlasPlace* out);
int gameAtlasSdf(const char* font, int* texture, int* width, int* height, float* em, float* spread);
int gameAtlasSdfError(const char* font, char* out, int cap);
BOOL gameAtlasSdfGlyph(const char* atlasFont, const char* font, uint32_t code, VhAtlasPlace* out);
void drawImagePartSdf(int texture, float sx, float sy, float sw, float sh, float x, float y, float w, float h, uint32_t rgba, float spread);
#define VH_TEXT_ONE_LINE 0
#define VH_TEXT_WRAP 1
#define VH_TEXT_SHRINK 2
typedef struct VhTextStyle {
    uint32_t size;
    int font;
    float textSize;
    uint32_t rgba, rgbaBottom;
    float outline;
    uint32_t outlineRgba;
    float shadowX, shadowY, shadowBlur;
    uint32_t shadowRgba;
    float tracking;
    int noKerning, align, fit;
    float lineSpacing;
} VhTextStyle;
VH_STATIC_ASSERT(sizeof(VhTextStyle) == 64, "VhTextStyle grows only at its end");
int textStyleCreate(const VhTextStyle* style);
void drawTextStyled(const char* utf8, float x, float y, float w, float h, int style);
void drawGameText(const char* font, const char* utf8, float x, float y, float w, float h, int style);
int layerBegin(int layer);
void layerEnd(void);
void layerDraw(int layer, float dx, float dy);
void layerFree(int layer);
void drawBlur(float x, float y, float w, float h, float strength, uint32_t tint);
void drawGradient(float x, float y, float w, float h, uint32_t from, uint32_t to, int across, float radius,
                         float line);
void clipBegin(float x, float y, float w, float h);
void clipEnd(void);
int catalogGet(const char* kind, char* out, int cap);
int catalogGetError(char* out, int cap);
#define VH_PART_RIM_SIZE 0x3D37E0DFu
#define VH_PART_WHEEL_SIZE 0x50A76E0Eu
#define VH_PART_WHEEL_WIDTH 0x96BEECA0u
int vehicleModFits(Vehicle vehicle, uint32_t part);
BOOL vehiclePartValue(uint32_t part, uint32_t field, float* out);
int thumbGet(const char* kind, const char* key, int size);
int thumbGetError(char* out, int cap);
#define VH_HANDLING_MASS 0x4BC594CBu
#define VH_HANDLING_TOP_SPEED 0xB52D7A76u
#define VH_HANDLING_SPEED_CAP 0x03F0E258u
#define VH_HANDLING_TURN_CAP 0xA53EB712u
#define VH_HANDLING_UPSHIFT 0x138D6563u
#define VH_HANDLING_GEAR_COUNT 0xF74439D3u
#define VH_HANDLING_GEAR_RATIO(n) (0x1A356EF1u + (uint32_t)(n))
#define VH_HANDLING_GRIP 0x6FAD1258u
#define VH_HANDLING_BRAKE_FORCE 0x16AA4AD2u
#define VH_HANDLING_TRACTION_BIAS 0x5AE5DD39u
#define VH_HANDLING_LOW_SPEED_TRACTION_LOSS 0x320358FFu
#define VH_HANDLING_STEERING_LOCK 0x4E509B0Du
#define VH_HANDLING_HANDBRAKE_FORCE 0x69876089u
#define VH_HANDLING_WHEEL_MASS 0x80EFA1C7u
BOOL vehicleHandlingSet(Vehicle vehicle, uint32_t field, float value);
BOOL vehicleHandlingGet(Vehicle vehicle, uint32_t field, float* out);
void vehicleHandlingReset(Vehicle vehicle);
BOOL vehicleSirenTraffic(Vehicle vehicle, BOOL on);
BOOL pedBoneRotationSet(Ped ped, int boneTag, float x, float y, float z);
void pedBoneRotationClear(Ped ped, int boneTag);
BOOL pedBoneTransformSet(Ped ped, int boneTag, float tx, float ty, float tz, float sx, float sy, float sz);
void pedBoneTransformClear(Ped ped, int boneTag);
int cameraViewMode(void);
BOOL cameraViewModeSet(int mode);
BOOL weaponStatGet(uint32_t weapon, const char* stat, float* value);
BOOL weaponStatSet(uint32_t weapon, const char* stat, float value);
BOOL weaponStatClear(uint32_t weapon, const char* stat);
typedef struct VhAmmo {
    uint32_t weapon;
    int32_t magazineSize;
    int32_t rounds;
    int32_t total;
} VhAmmo;
int pedAmmo(Ped ped, VhAmmo* out, int cap);
BOOL pedAmmoSet(Ped ped, uint32_t weapon, int rounds, int total);
#define VH_PEDAL_GAS 0
#define VH_PEDAL_BRAKE 1
BOOL vehiclePedal(Ped vehicle, int pedal, float value, int ms);
BOOL itemInfoAdd(uint32_t newKey, uint32_t cloneKey);
BOOL itemInfoRemove(uint32_t key);
BOOL itemInfoHas(uint32_t key);
BOOL awardAdd(uint32_t newKey, uint32_t item, uint32_t like);
BOOL awardRemove(uint32_t key);
BOOL awardHas(uint32_t key);
BOOL itemPriceAdd(uint32_t item, uint32_t like);
BOOL itemPriceRemove(uint32_t item);
BOOL itemPriceHas(uint32_t item);
typedef struct VhWheel {
    float radius;
    float rotationSpeed;
    float load;
    float driveShare;
    uint32_t driven;
} VhWheel;
int vehicleWheels(Ped vehicle, VhWheel* out, int cap);

/* Spawning */
BOOL spawnObject(uint64_t modelKey, Vector3 pos, Object* out);
BOOL spawnVehicle(uint64_t modelKey, Vector3 pos, float heading, Vehicle* out);
BOOL spawnPed(uint64_t modelKey, Vector3 pos, float heading, Ped* out);
#define VH_MARKER_WAYPOINT 0x85C4987Bu
#define VH_MARKER_FRIENDLY 0xFAAB68A9u
#define VH_MARKER_OBJECTIVE 0x1857A152u
#define VH_MARKER_SAFEHOUSE 0xFA79D23Fu
#define VH_MARKER_COLOUR_RED 0x4A03AC42u
#define VH_MARKER_COLOUR_GREEN 0x0493C56Cu
#define VH_MARKER_COLOUR_LIGHT_BLUE 0xBAA4FFB4u
#define VH_MARKER_COLOUR_YELLOW 0x020EAFA0u
#define VH_MARKER_COLOUR_GOLD 0x1AD05544u
#define VH_MARKER_COLOUR_ORANGE 0x5496DDC0u
#define VH_MARKER_COLOUR_PURPLE 0x3B249995u
#define VH_MARKER_COLOUR_PINK 0x550E9B04u
#define VH_MARKER_COLOUR_WHITE 0x3E772F40u
#define VH_MARKER_COLOUR_GREY 0x4BDC0561u
int mapMarkerAdd(Vector3 pos, uint32_t style);
int mapMarkerAddForEntity(Entity entity, uint32_t style);
BOOL mapMarkerMove(int id, Vector3 pos);
BOOL mapMarkerRemove(int id);
BOOL mapMarkerName(int id, uint32_t label);
typedef struct VhMarkerInfo {
    uint32_t style, sprite, category;
    float scale;
} VhMarkerInfo;
BOOL mapMarkerSprite(int id, uint32_t sprite);
BOOL mapMarkerColour(int id, uint32_t colour);
BOOL mapMarkerScale(int id, float scale);
BOOL mapMarkerInfo(int id, VhMarkerInfo* out);
int pictureDictionaryLoad(const char* dictionary);
uint32_t mapSpriteAdd(const char* dictionary, const char* texture);
BOOL mapSpriteSwap(uint32_t sprite, const char* dictionary, const char* texture);
void mapSpriteRestore(uint32_t sprite);
BOOL uiPictureSwap(uint64_t key, const char* dictionary, const char* texture);
void uiPictureRestore(uint64_t key);
BOOL giveWeapon(Ped ped, uint32_t weaponKey);
BOOL giveItem(Ped ped, uint32_t itemKey, int count);
int itemCount(Ped ped, uint32_t itemKey);
int wardrobeItems(Ped ped, uint32_t* out, int cap);
uint32_t itemAwardGrant(uint32_t award);
BOOL shopItemAdd(uint32_t shop, uint32_t item, uint32_t category);
BOOL shopItemRemove(uint32_t shop, uint32_t item, uint32_t category);
int shopItems(uint32_t shop, uint32_t* out, int cap);
BOOL wheelItemAdd(uint32_t key);
BOOL wheelItemRemove(uint32_t key);
BOOL wheelItemHas(uint32_t key);
#define VH_STREAM_CLIP_DICTIONARY 67
typedef struct VhStreamFile {
    char name[256];
    uint32_t hash, type;
    uint64_t key;
    uint32_t index, flags;
} VhStreamFile;
int streamFiles(uint32_t type, VhStreamFile* out, int cap);
#define VH_WORLD_PEDS 0
#define VH_WORLD_VEHICLES 1
#define VH_WORLD_OBJECTS 2
#define VH_WORLD_PICKUPS 3
int worldGetAll(int kind, Entity* out, int cap);
BOOL poolCapacity(int kind, int* used, int* max);
typedef struct VhScriptSpawns {
    uint32_t thread;
    uint32_t script;
    int vehicles, peds, objects;
} VhScriptSpawns;
BOOL scriptSpawnCount(int kind, int* count, int* limit);
int scriptSpawnCounts(VhScriptSpawns* out, int cap);
uint32_t radioStationAdd(const char* id, const char* name, const wchar_t* folder);
BOOL radioStationRemove(uint32_t station);
BOOL radioStationIcon(uint32_t station, uint64_t icon);
BOOL radioStationTune(uint32_t station);
uint32_t radioStationNow(void);
BOOL vehiclePlateGet(Vehicle v, char* out, int cap);
BOOL vehiclePlateSet(Vehicle v, const char* text);
typedef struct VhUpdate {
    char name[64];
    char current[24];
    char latest[24];
    int newer;
    int answered;
    char file[128];
    char sha256[65];
    char url[200];
} VhUpdate;
int updatesState(void);
void updatesAnswer(BOOL yes);
BOOL updatesCheck(void);
int updatesStatus(int* requests);
int updatesList(VhUpdate* out, int cap);
BOOL spawnPedOutfit(uint64_t modelKey, Vector3 pos, float heading, uint32_t outfit, Ped* out);

/* The game's own HUD */
BOOL hudObjective(const char* text, int ms);
BOOL hudObjectiveClear(void);
int hudObjectiveGet(char* out, int cap);
int hudHint(const char* title, const char* body, float seconds);
void hudHintClear(int id);
int hudMessageStatus(int id);
uint32_t hudSubtitle(const char* text, int ms);
BOOL hudSubtitleClear(uint32_t handle);
int hudSubtitleCount(void);
#define VH_NOTICE_TIP 4
#define VH_NOTICE_TOAST 11
int hudNotice(int kind, const char* text, float seconds);
void hudNoticeClear(int kind, int id);
int hudPrompt(const char* text);
int hudPromptFor(const char* text, uint32_t controlAction);
BOOL hudPromptPressed(int handle);
BOOL hudPromptShown(int handle);
void hudPromptDelete(int handle);
BOOL textLabelSet(uint32_t label, const char* text);
void textLabelClear(uint32_t label);
int textLabelGet(uint32_t label, char* out, int cap);
typedef void (*VhPauseRowFn)(int id, void* ctx);
typedef struct VhPauseRowInfo {
    int ready, inList, focused, opened, pageOpen;
} VhPauseRowInfo;
int pauseRowAdd(const char* label, const char* text, VhPauseRowFn fn, void* ctx);
BOOL pauseRowRemove(int id);
BOOL pauseRowInfo(int id, VhPauseRowInfo* out);
BOOL pauseRowPass(int id, BOOL pass);
int alertOpen(const char* heading, const char* body, const char* buttons);
BOOL alertUpdate(int id, const char* heading, const char* body, const char* buttons);
int alertPoll(int id);
int alertState(int id);
BOOL alertClose(int id);
int settingsSectionAdd(const char* label);
BOOL settingsSectionRemove(int id);
typedef void (*VhSettingsRowFn)(int id, void* ctx);
int settingsRowAdd(int section, const char* label, VhSettingsRowFn fn, void* ctx);
BOOL settingsRowRemove(int id);
int textureSwapAdd(const char* store, uint64_t offset, uint32_t storedSize, uint32_t size, const void* bytes);
BOOL textureSwapRemove(int id);
int textureReplace(const char* store, uint64_t key, const char* png);
int textureSwapReads(int id);
BOOL gameImageSet(void* base, uint64_t size);

/* Outfits, time-cycle and money */
uint32_t outfitSave(Ped ped);
BOOL outfitApply(Ped ped, uint32_t outfit);
void outfitRelease(uint32_t outfit);
int pedsDressed(Ped* out, int cap);
typedef struct VhWornPiece {
    uint32_t item;
    uint32_t category;
} VhWornPiece;
int pedWorn(Ped ped, VhWornPiece* out, int cap);
BOOL pedWornRemove(Ped ped, uint32_t item);
BOOL pedWornRemoveCategories(Ped ped, const uint32_t* categories, int count);
typedef struct VhWornKey {
    uint32_t item;
    uint32_t category;
    uint8_t key[12];
    uint32_t hasKey;
} VhWornKey;
int pedWornKeys(Ped ped, VhWornKey* out, int cap);
BOOL pedWornEquip(Ped ped, const uint8_t* key);
typedef struct VhBodyControl {
    uint32_t id;
    float value;
} VhBodyControl;
int pedBody(Ped ped, VhBodyControl* out, int cap);
BOOL pedBodySet(Ped ped, uint32_t id, float value);
BOOL timecycleSet(uint32_t modifier, float strength);
void timecycleClear(void);
BOOL timecycleVarGet(uint32_t var, float* value);
BOOL timecycleVarSet(uint32_t var, float value);
void timecycleVarClear(uint32_t var);
#define VH_MONEY_WALLET 0
#define VH_MONEY_STASH 1
#define VH_MONEY_CHECKING 2
#define VH_MONEY_SAVINGS 3
int64_t moneyGet(int which);
BOOL moneyAdd(int which, int64_t amount);

/* Vehicle parts */
int getVehicleParts(Vehicle vehicle, uint32_t* out, int cap);
BOOL addVehiclePart(Vehicle vehicle, uint32_t part);
BOOL removeVehiclePart(Vehicle vehicle, uint32_t part);
BOOL paintNearest(int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance);
BOOL vehiclePaintNearest(Vehicle vehicle, int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance);

/* Story */
BOOL addStoryCash(void);
int flowRun(const char* line, char* out, int cap);
typedef struct VhFlow {
    BOOL running, ticking, busy;
    int activeNodes;
} VhFlow;
VH_STATIC_ASSERT(sizeof(VhFlow) == 16, "VhFlow keeps its size for good");
BOOL getFlowState(VhFlow* out);
BOOL setFlowRunning(BOOL run);
int getFlowActiveNodes(uint32_t* out, int cap);

/* Events */
typedef void (*VhEventHandler)(const char* name, const char* json, void* ctx);
int eventSubscribe(HMODULE module, const char* name, VhEventHandler handler, void* ctx);
BOOL eventUnsubscribe(int id);
BOOL eventEmit(const char* name, const char* json);

/* Menu pages */
#define VH_ITEM_ACTION 0
#define VH_ITEM_TOGGLE 1
#define VH_ITEM_CHOICE 2
#define VH_ITEM_SLIDER 3
#define VH_ITEM_LINK 4
#define VH_ITEM_INFO 5
typedef void (*VhMenuCallback)(int page, int item, int value, void* ctx);
typedef struct VhMenuItem {
    uint32_t size;
    int kind;
    const char* label;
    const char* options;
    int value, min, max, step;
    int link;
    VhMenuCallback callback;
    void* ctx;
} VhMenuItem;
int menuPageAdd(HMODULE module, const char* title);
int menuItemAdd(int page, const VhMenuItem* item);
BOOL menuItemSet(int page, int item, int value);
BOOL menuPageOpen(int page);
uint32_t menuRegistryVersion(void);
int menuPageList(int* ids, int cap);
int menuPageInfo(int page, char* title, int cap);
int menuItemInfo(int page, int item, VhMenuItem* out, char* label, int labelCap, char* options, int optionsCap);
BOOL menuItemUse(int page, int item, int value);
int menuTakeOpen(void);

/* Saves */
uint32_t holdGameSaves(DWORD ms);
void dropHeldSaves(uint32_t bits);
int autosaveRunning(void);
typedef void (*NativeWatcher)(uint64_t id, const uint64_t* args, int argc, const uint64_t* ret);
BOOL nativeWatch(uint64_t id, NativeWatcher watcher);

/* Script access */
int scriptList(uint32_t* ids, uint32_t* hashes, int cap);
void* scriptStatics(uint32_t threadId, uint32_t module);
BOOL scriptFunctionCall(uint32_t program, uint32_t offset, const uint64_t* args, int argc, uint64_t* ret, int retc);
BOOL scriptNativeAs(uint32_t threadId, uint64_t native, const uint64_t* args, int argc, uint64_t* ret, int retc);

/* The in-game phone */
BOOL phoneAppAdd(uint32_t id, uint64_t icon);
BOOL phoneAppRemove(uint32_t id);
int phoneAppShown(uint32_t id);
int phoneHomeApps(uint32_t* out, int cap);
#define VH_PHONE_TILE_BADGE 1
int phoneHomeStatus(uint32_t* ids, uint32_t* flags, int cap);
int phoneHomeGeneration(void);
uint32_t phoneFocusedApp(void);
typedef struct VhPhoneThread {
    uint32_t thread;
    int messages;
    uint32_t newest;
    int unread;
} VhPhoneThread;
int phoneThreads(VhPhoneThread* out, int cap);
int phoneMessages(uint32_t thread, uint32_t* out, int cap);
int phoneMessageState(uint32_t message);
typedef struct VhPhoneContact {
    uint32_t contact;
    int simCount;
    uint32_t sims[4];
} VhPhoneContact;
typedef struct VhPhoneSim {
    uint32_t sim;
    uint32_t lead;
    uint32_t newest;
} VhPhoneSim;
int phoneContacts(VhPhoneContact* out, int cap);
int phoneSims(VhPhoneSim* out, int cap);
int phoneSimThreads(uint32_t sim, uint32_t* out, int cap);
BOOL phoneScreenShow(int layer);
BOOL phoneScreenOpen(void);

/* Sound */
int audioPlay(const wchar_t* path, float volume, BOOL loop);
int audioPlayAt(const wchar_t* path, Vector3 pos, float range, float volume, BOOL loop);
int audioError(char* out, int cap);
BOOL audioStop(int id);
BOOL audioVolume(int id, float volume);
int audioPlaying(int id);
BOOL audioState(int id, uint64_t* samplesPlayed, float* volume);
BOOL audioMove(int id, Vector3 pos);

/* The game's frame */
typedef struct VhPresent {
    uint32_t size;
    void* swapChain;
    void* queue;
    void* device;
    void* commandList;
    void* backBuffer;
    uint64_t rtv;
    int width, height;
    uint32_t format;
} VhPresent;
typedef void (*VhPresentFn)(const VhPresent* info, void* ctx);
int presentRegister(VhPresentFn fn, void* ctx);
BOOL presentUnregister(int id);
BOOL presentSeen(void);
int captureScreen(const char* utf8Path, BOOL overlay);
int captureScreenState(int id);

/* Misc */
uint32_t getGameVersion(void);
int getGameBuildName(char* out, int cap);
bool gameStoryKnown(void);
int getHookFeature(const char* name);
uint32_t getHookVersion(void);
void logLine(const char* utf8);
void* getGameBase(void);
BOOL memRead(const void* address, void* out, size_t size);
BOOL memWrite(void* address, const void* in, size_t size);
int hookInstall(HMODULE module, void* target, void* detour, void** original, const void* expected, int expectedSize);
BOOL hookRemove(int id);
void* patternFind(const char* pattern, int* count);
void* getGameImage(size_t* size);
void* gameFn(const char* name);
int gameFieldInfo(const char* name, char* out, int cap);
BOOL gameFieldGet(Entity e, const char* name, double* value);
BOOL gameFieldSet(Entity e, const char* name, double value);
int inputClaim(HMODULE module, const char* owner, const int* keys, int count, const char* label);
void inputRelease(int id);
int inputConflicts(int id, char* out, int cap);
int inputClaimsText(char* out, int cap);
int inputOwnerPush(HMODULE module, const char* name, uint32_t block);
BOOL inputOwnerPop(int id);
BOOL inputOwnerIsTop(int id);
int inputOwnerTop(char* name, int cap);
BOOL entityOwnerSet(Entity entity, const char* owner);
int entityOwnerGet(Entity entity, char* out, int cap);
int entitiesOwnedBy(const char* owner, Entity* out, int cap);
int getNativeCount(void);
int getLayerName(char* out, int cap);
int getLogPath(char* out, int cap);
int getPatterns(char* out, int cap);
void pluginsReload(void);
void unloadHandlerRegister(HMODULE module, void (*handler)(void));
int getPluginCount(void);
float getPluginTime(int index, float* most);
#define VH_PLUGIN_SWITCHED_OFF 0x20564801u
#define VH_PLUGIN_NEEDS 0x20564802u
int getPluginNeeds(int index, char* out, int cap);
int getPluginInfo(int index, char* name, int cap, uint32_t* error);
int getHookBuild(char* out, int cap);
BOOL supportBundle(char* outPath, int cap);
#define VH_KEY_CONSOLE 0
#define VH_KEY_RELOAD 1
#define VH_KEY_COUNT 2
int getHookKey(int which);
BOOL setHookKey(int which, int vk);
void requestPluginReload(void);
void setPerfLog(BOOL on);
BOOL gameInView(void);
#define VH_RPFMOD_UNKNOWN -2
#define VH_RPFMOD_FAILED -1
#define VH_RPFMOD_QUEUED 0
#define VH_RPFMOD_RUNNING 1
#define VH_RPFMOD_DONE 2
int rpfModInstall(const char* utf8Path);
int rpfModUninstall(const char* utf8Name);
int rpfModList(void);
int rpfModJobState(int job);
int rpfModJobOutput(int job, char* out, int cap);
int rpfModInfo(char* out, int cap);

/* Optional export, only for plugins loaded by ViceHook itself. */
void ViceHookOnLoad(void);

#undef VH_STATIC_ASSERT
#ifdef __cplusplus
}
#endif
#endif
