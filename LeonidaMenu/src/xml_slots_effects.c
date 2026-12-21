#include "xml_slots_effects.h"
extern void *malloc(unsigned long);
#include "xml_slots_menu.h"
#include "community_garage.h"
#include "community_outfit.h"
#include "fs_client.h"
#include "fx.h"
#include "rpc_box.h"

/* Script-owned preset cache. Only the small display state, the input mailbox
 * and the outgoing spawner request are shared across threads. */
enum { NOT_LOADED, EMPTY, STOCK, PARTS, CUSTOM, OUTFIT, FILE_ERROR };
static uint8_t garage_state[10], outfit_state[20];
typedef struct {
    uint64_t model;
    unsigned n;
    uint32_t tokens[COMMUNITY_GARAGE_PART_MAX];
} SavedCar;
static SavedCar garage[10], queued, spawning;
static uint32_t pending;
static uint32_t read_slot;
static unsigned used, total, asked, refusals;
static bool waiting;
static char *file_xml;
static char *file_xml_buf(void) { if (!file_xml) file_xml = (char *)malloc(COMMUNITY_GARAGE_XML_MAX); return file_xml; }
static char file_path[64];

int xml_slots_stage_xml(int32_t page, int32_t slot, const char* xml, size_t len)
{
    if (!xml || slot < 1) return 0;
    if (page == XML_SLOTS_GARAGE_PAGE && slot <= 10) {
        CommunityGarage car;
        if (!community_garage_parse(xml, len, &car)) return 0;
        SavedCar* dst = &garage[slot - 1];
        dst->model = car.model;
        dst->n = 0;
        bool unsupported = car.neon != 0;
        for (size_t i = 0; i < car.part_count; ++i) {
            uint32_t token = car.parts[i];
            if ((token & COMMUNITY_GARAGE_HANDLING_MASK) == COMMUNITY_GARAGE_HANDLING_PREFIX) {
                unsupported = true;
                continue;
            }
            dst->tokens[dst->n++] = token;
        }
        __atomic_store_n(&garage_state[slot - 1], unsupported ? CUSTOM : dst->n ? PARTS : STOCK, __ATOMIC_RELEASE);
        return 1;
    }
    if (page == XML_SLOTS_OUTFIT_PAGE && slot <= 20) {
        CommunityOutfit preset;
        if (!community_outfit_parse(xml, len, &preset)) return 0;
        /* The parsed outfit is deliberately not enqueued as a game request. */
        __atomic_store_n(&outfit_state[slot - 1], OUTFIT, __ATOMIC_RELEASE);
        return 1;
    }
    return 0;
}

static uint8_t garage_status(int32_t slot)
{
    return __atomic_load_n(&garage_state[slot - 1], __ATOMIC_ACQUIRE);
}

const char* xml_slots_slot_status(int32_t page, int32_t slot)
{
    if (slot < 1) return "Unavailable";
    uint8_t status;
    if (page == XML_SLOTS_GARAGE_PAGE && slot <= 10) status = garage_status(slot);
    else if (page == XML_SLOTS_OUTFIT_PAGE && slot <= 20)
        status = __atomic_load_n(&outfit_state[slot - 1], __ATOMIC_ACQUIRE);
    else return "Unavailable";
    switch (status) {
    case EMPTY: return "Cleared for this session";
    case STOCK: return "Stock XML loaded";
    case PARTS: return "Vehicle XML loaded";
    case CUSTOM: return "Custom XML loaded; look restoration unavailable";
    case OUTFIT: return "Outfit XML checked; apply unavailable";
    case FILE_ERROR: return "Recovered XML missing or invalid";
    default: return "Not loaded";
    }
}

int xml_slots_effects_action(int32_t page, uint8_t action, int32_t arg)
{
    if (page != XML_SLOTS_GARAGE_PAGE || action != 51 || (arg != 3 && arg != 4)) return 0;
    int32_t slot = g_xmlGarageSlot;
    if (slot < 1 || slot > 10) return 0;
    if (arg == 3 && garage_status(slot) == CUSTOM) return 0;
    uint32_t expected = 0;
    return __atomic_compare_exchange_n(&pending, &expected, ((uint32_t)arg << 8) | (uint32_t)slot,
                                       false, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

static void copy_car(SavedCar* dst, const SavedCar* src)
{
    dst->model = src->model;
    dst->n = src->n;
    for (unsigned i = 0; i < src->n; ++i) dst->tokens[i] = src->tokens[i];
}

uint64_t xml_slots_take_spawn_model(void)
{
    if (!queued.model) return 0;
    copy_car(&spawning, &queued);
    queued.model = 0;
    return spawning.model;
}

int xml_slots_spawn_has_parts(void) { return spawning.model != 0 && spawning.n != 0; }

int xml_slots_apply_parts(FxEntity car, const XmlSlotPart* current, unsigned count,
                          XmlSlotPartCategory lookup)
{
    /* FUN_00135111 (VMAs): registry resolution 0x37ad2, remove 0x37bdf,
     * add 0x37d72; shapes.json offsets 0x6da0790 and 0x6d93a60, both 3 slots.
     * Each call carries [confirmed new vehicle lane 0, lane 1, part token]. */
    const uint32_t preserved = UINT32_C(0x8c570222);
    if (!spawning.model || !fx_valid(car) || (count && !current) || count >= 1024 || !lookup) return 0;
    if (!spawning.n) return 1;
    XmlSlotPart desired[COMMUNITY_GARAGE_PART_MAX];
    unsigned n = 0;
    for (unsigned i = 0; i < spawning.n; ++i) {
        uint32_t token = spawning.tokens[i];
        uint32_t category = lookup(token);
        if (!category || category == preserved) continue;
        unsigned j = 0;
        while (j < n && desired[j].token != token) ++j;
        if (j == n) desired[n++] = (XmlSlotPart){token, category};
    }
    if (!n) return 0; /* Never strip defaults when the registry resolved nothing. */
    for (unsigned i = 0; i < count; ++i) {
        uint32_t cat = current[i].category;
        if (!current[i].token || !cat || cat == preserved) continue;
        unsigned j = 0;
        while (j < n && desired[j].category != cat) ++j;
        if (j == n) {
            uint64_t args[] = {car.slot[0], car.slot[1], current[i].token};
            fx_native(0x71a0790u, args, 3, 0); /* v0.6 0x37bdf */
        }
    }
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = 0;
        while (j < count && current[j].token != desired[i].token) ++j;
        if (j == count) {
            uint64_t args[] = {car.slot[0], car.slot[1], desired[i].token};
            fx_native(0x7193a60u, args, 3, 0); /* v0.6 0x37d72 */
        }
    }
    return 1; /* pass issued, not confirmation that the game fitted every part */
}

static void spawn_request(uint32_t slot)
{
    FxEntity player;
    uint8_t status = garage_status(slot);
    /* v0.6 vaddr 0x57f4 reads the queued 64-bit model; 0x60cc..0x60e6 calls
     * 0x71dd370(request, result, status). Keep the direct C ABI in the existing
     * engine; this mailbox carries only data until that engine accepts it. */
    if ((status != STOCK && status != PARTS) || queued.model || !fx_player(&player)) {
        fx_sound_fail();
        return;
    }
    copy_car(&queued, &garage[slot - 1]);
}

static void finish_read(bool ok)
{
    uint32_t slot = read_slot;
    read_slot = 0;
    waiting = false;
    if (!ok) {
        __atomic_store_n(&garage_state[slot - 1], FILE_ERROR, __ATOMIC_RELEASE);
        fx_sound_fail();
    } else spawn_request(slot);
}

static void garage_read_done(const OlFsResult* r, void* user)
{
    (void)user;
    waiting = false;
    if (!r->ok || !r->total || !file_xml_buf() || r->total > COMMUNITY_GARAGE_XML_MAX || (used && total != r->total) ||
        used >= r->total || !r->len || r->len > asked || r->len > r->total - used || !r->data) {
        finish_read(false);
        return;
    }
    total = r->total;
    for (unsigned i = 0; i < r->len; ++i) file_xml_buf()[used + i] = (char)r->data[i];
    used += r->len;
    if (used == total) finish_read(xml_slots_stage_xml(XML_SLOTS_GARAGE_PAGE, read_slot, file_xml_buf(), used));
}

static void begin_read(uint32_t slot)
{
    /* Exact output of mcp/legacy_garage.py; slot numbers never depend on listing order. */
    const char* prefix = "/data/leonida/xml/garage/recovered-garage-slot-";
    unsigned n = 0;
    while (prefix[n]) { file_path[n] = prefix[n]; ++n; }
    if (slot == 10) file_path[n++] = '1';
    file_path[n++] = (char)('0' + slot % 10);
    const char suffix[] = ".xml";
    for (unsigned i = 0; i < sizeof suffix; ++i) file_path[n + i] = suffix[i];
    used = total = refusals = 0;
    read_slot = slot;
}

void xml_slots_effects_tick(void)
{
    if (!read_slot) {
        uint32_t command = __atomic_exchange_n(&pending, 0, __ATOMIC_ACQ_REL);
        if (!command) return;
        uint32_t slot = command & 255u;
        if ((command >> 8) == 4) {
            /* v0.6 FUN_00135111 clears its selected 0x3f8-byte record and sets
             * dirty. This port clears only the session cache, not garage.cfg or XML. */
            garage[slot - 1].model = 0;
            garage[slot - 1].n = 0;
            __atomic_store_n(&garage_state[slot - 1], EMPTY, __ATOMIC_RELEASE);
            fx_sound_ok();
            return;
        }
        uint8_t status = garage_status(slot);
        if (status != NOT_LOADED && status != FILE_ERROR) { spawn_request(slot); return; }
        begin_read(slot);
    }
    if (waiting || ol_fs_busy()) return;
    asked = OL_FS_CAP - 256u;
    if (used && asked > total - used) asked = total - used;
    waiting = ol_fs_read(file_path, used, asked, garage_read_done, 0);
    if (waiting) refusals = 0;
    else if (++refusals == 8) finish_read(false);
}
