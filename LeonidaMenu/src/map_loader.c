#include "map_loader.h"
#include "fx.h"
#include "fs_client.h"
#include "spooner_effects.h"
#include "spooner_spawn.h"

#define MAP_CHUNK 2048u
#define MAP_PARSE_BUDGET 512u

static MapStatus status;
static MapXml parser;
static char path[sizeof MAP_DIRECTORY + MAP_NAME_MAX];
static unsigned char chunk[MAP_CHUNK];
static unsigned cursor, length, offset, file_size;
static int have_size, pending, owns_creator;

int map_name_valid(const char *name)
{
    if (!name) return 0;
    unsigned n = 0;
    /* The stem is ASCII letters/digits/space/underscore/hyphen, with no leading/trailing space. */
    while (name[n] && n < MAP_NAME_MAX && name[n] != '.') {
        char c = name[n++];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ' ')) return 0;
    }
    return n && n <= MAP_NAME_MAX - 4 && name[0] != ' ' && name[n - 1] != ' ' &&
           name[n] == '.' && name[n + 1] == 'x' && name[n + 2] == 'm' && name[n + 3] == 'l' && !name[n + 4];
}

static int active(void) { return status.state >= MAP_OPENING && status.state <= MAP_CANCELLING; }
static void fail(const char *error) { status.error = error; status.state = MAP_ERROR; }

int map_load_begin(const char *name) { return map_load_begin_dir(MAP_DIRECTORY, name); }

int map_load_begin_dir(const char *directory, const char *name)
{
    if (active() || !directory || !map_name_valid(name)) return 0;
    unsigned n = 0;
    while (directory[n] && n + 1 < sizeof path) { path[n] = directory[n]; ++n; }
    if (directory[n]) return 0;
    if (n && path[n - 1] != '/' && n + 1 < sizeof path) path[n++] = '/';
    do { path[n++] = *name; } while (*name++);
    map_xml_init(&parser);
    status.total = status.placed = status.skipped = status.failed = 0;
    status.error = 0;
    status.state = MAP_OPENING;
    cursor = length = offset = file_size = 0;
    have_size = pending = owns_creator = 0;
    return 1;
}

void map_load_cancel(void)
{
    if (!active() || status.state == MAP_CANCELLING) return;
    if (status.state == MAP_WAIT_CREATOR) ++status.skipped; /* parsed but not submitted */
    status.state = pending || owns_creator ? MAP_CANCELLING : MAP_CANCELLED;
}

static void read_done(const OlFsResult *r, void *user)
{
    (void)user;
    pending = 0;
    if (status.state == MAP_CANCELLING) return;
    if (!r->ok) { fail("file_read"); return; }
    if (r->total > MAP_MAX_FILE) { fail("file_limit"); return; }
    if (have_size && r->total != file_size) { fail("file_changed"); return; }
    if (r->len > MAP_CHUNK || offset > r->total || r->len > r->total - offset ||
        (r->len ? !r->data : offset != r->total)) { fail("file_frame"); return; }
    file_size = r->total;
    have_size = 1;
    for (unsigned i = 0; i < r->len; ++i) chunk[i] = r->data[i];
    cursor = 0;
    length = r->len;
    offset += length;
    status.state = MAP_READING;
}

static void read_chunk(void)
{
    if (ol_fs_busy()) return;
    /* The production client is asynchronous. Set before posting to also tolerate an inline callback. */
    pending = 1;
    if (!ol_fs_read(path, offset, MAP_CHUNK, read_done, 0)) pending = 0;
}

static int creator_finished(void)
{
    if (spooner_spawn_state() != SPOONER_SPAWN_IDLE) return 0;
    uint64_t handle[2];
    spooner_spawn_handle(handle);
    if (handle[0] || handle[1]) {
        /* Loader v0.6 cx_scan .text 0x228d4..0x22912 puts FrozenPos in bit 0.
         * Menu FUN_00129b92 .text 0x2a227..0x2a23d applies it after xyz and rotation
         * via handler 0x6f641e0 (tsv 1079), not the roster's FREEZE_ENTITY_POSITION. */
        uint64_t freeze[3] = {handle[0], handle[1], parser.placement.frozen};
        fx_native(0x6f641e0, freeze, 3, 0);
        if (parser.placement.collision_proof) {
            /* Loader v0.6 cx_scan .text 0x22676..0x226a6 puts IsCollisionProof in bit 1.
             * Menu FUN_00129b92 .text 0x2a242..0x2a25b calls only when set (tsv 6404).
             * FUN_00164a6c (.text 0x64a74..0x64a88) appends 0,1,0. */
            uint64_t collision[5] = {handle[0], handle[1], 0, 1, 0};
            fx_native(0x6f62a10, collision, 5, 0);
        }
        ++status.placed;
    } else { ++status.failed; ++status.skipped; }
    owns_creator = 0;
    return 1;
}

void map_loader_tick(void)
{
    switch (status.state) {
    case MAP_OPENING:
    case MAP_READING:
        if (pending) return;
        if (cursor == length) {
            if (!have_size || offset < file_size) read_chunk();
            else if (map_xml_finish(&parser)) status.state = MAP_DONE;
            else fail(parser.error);
            return;
        }
        for (unsigned n = 0; n < MAP_PARSE_BUDGET && cursor < length; ++n) {
            int r = map_xml_feed(&parser, chunk[cursor++]);
            if (r == MAP_XML_ERROR) { fail(parser.error); return; }
            if (r == MAP_XML_PLACEMENT) {
                status.total = parser.total;
                status.state = MAP_WAIT_CREATOR;
                return;
            }
        }
        return;
    case MAP_WAIT_CREATOR:
        if (spooner_spawn_state() != SPOONER_SPAWN_IDLE) return;
        if (spooner_effects_count(SPOONER_KIND_ANY) >= SPOONER_ROSTER_MAX) {
            /* Do not create an object we already know we cannot track. */
            ++status.skipped;
            status.state = MAP_READING;
            return;
        }
        if (!spooner_spawn_request_at(parser.placement.model, parser.placement.pos, parser.placement.rot)) {
            /* Idle but unavailable (e.g. quarantined after an uncertain game write). */
            ++status.failed; ++status.skipped;
            status.state = MAP_READING;
            return;
        }
        owns_creator = 1;
        status.state = MAP_SPAWNING;
        return;
    case MAP_SPAWNING:
        if (creator_finished()) status.state = MAP_READING;
        return;
    case MAP_CANCELLING:
        if (!pending && (!owns_creator || creator_finished())) status.state = MAP_CANCELLED;
        return;
    default:
        return;
    }
}

const MapStatus *map_load_status(void) { return &status; }

const char *map_state_name(MapState state)
{
    switch (state) {
    case MAP_IDLE: return "idle";
    case MAP_OPENING: return "opening";
    case MAP_READING: return "reading";
    case MAP_WAIT_CREATOR: return "wait_creator";
    case MAP_SPAWNING: return "spawning";
    case MAP_CANCELLING: return "cancelling";
    case MAP_DONE: return "done";
    case MAP_CANCELLED: return "cancelled";
    case MAP_ERROR: return "error";
    }
    return "unknown";
}
