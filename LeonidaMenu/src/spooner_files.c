/* Object Spooner > Saved maps (XML) / Saved vehicles (XML): the two folder pages of Leonida v0.6 (p186, p187).
 * Contract and threads: spooner_files.h.
 *
 * Two v0.6 binaries are the source of this file, and every constant below says which instruction it comes from.
 *  - the menu (leonida06-menu.elf): the rows, the row count, the action guard and the request token
 *    (action dispatcher FUN_001ab7a9 .text 0xabe40..0xac24e, row builder FUN_0019f705, row counter FUN_001a4969,
 *    tick FUN_00129b92). Game addresses there are image offsets: add 0x400000 for this port (tools/v06_port.py --verify).
 *  - the loader (LeonidaLoader_v0.6.elf, not stripped): its resident helper owns the folders, the file names, the
 *    XML text and the limits (cx_op, cx_scan, cx_new, sx_text, sx_ent, table CX_K). Those addresses carry no bias
 *    and are pinned by the host test from the loader image itself.
 *
 * What this port does differently, and why:
 *  - v0.6's helper reads and validates every file of the folder in its own process; here the menu reads the first
 *    bytes of every file through the file service (one per tick) to get the root attributes. Files that cannot be
 *    read are left out (v0.6 "bad ones"), files are not validated beyond the root tag.
 *  - v0.6 deletes with the helper (op 0x10 -> cx_remove -> remove()). fs_client.h has read, write and list only, so
 *    "Delete" reports the missing request instead of deleting.
 *  - v0.6 saves attachments of a car build from its own slot tables (32 objects, 32 vehicles, 8 trailers with local
 *    offsets). This port has no such tables, so a build is written with the car alone and "Spawn" only reads the
 *    car's model hash back (spooner_files_build_model()).
 *  - v0.6 keeps the model name of every Spooner slot; this roster does not, so HashName is the model hash in hex
 *    unless a name hook is installed (spooner_files_set_name_hook); v0.6 writes the name when it is not empty
 *    (loader .text 0x2558e).
 *  - Not wired into the menu yet: items.c (count and rows), pad.c (action and enter) and the script tick carry
 *    no call to this module. The calls are listed in spooner_files.h. */
#include "spooner_files.h"
#include "fx.h"
#include "fs_client.h"
#include "rpc_box.h" /* OL_FS_CAP: the listing of a folder arrives in one frame */
#include "osk.h"
#include "offsets.h"
#include "tables.h"
#include "map_loader.h"
#include "spooner_effects.h"
#include "spooner_menu.h"
#include <stddef.h>
#include <stdint.h>

/* ============================== v0.6 menu: pages, rows, actions ========================================= */
#define SPF_V06_PAGE_MAPS 186     /* kSpoonerRoot row 5 (row struct 0xc67f0): subpage, page byte 0xba, label hash 0xe698271c */
#define SPF_V06_PAGE_VEHICLES 187 /* kSpoonerRoot row 6 (row struct 0xc6830): subpage, page byte 0xbb, label hash 0xa23926b0 */
#define SPF_KIND_MAPS 4     /* v0.6 .text 0x2a8ba (cmpl $0xba, %eax) and 0x2a8de (pushq $4): page 186 is file kind 4 */
#define SPF_KIND_VEHICLES 5 /* v0.6 .text 0x2a8ca (cmpl $0xbb, %eax) and 0x2a91e (pushq $5): page 187 is file kind 5 */
#define SPF_ROW_ACTION 0x43 /* v0.6 .text 0x9fc05: movb $0x43, 2(%r14); the header tables 0xd1670 and 0xd1730 use the same action */
#define SPF_ARG_SAVE_MAPS 65       /* v0.6 .rodata 0xd1670 row 0: action 0x43 arg 0x41, "Save all spawned as a map" */
#define SPF_ARG_RELOAD_MAPS 64     /* v0.6 .rodata 0xd1670 row 2: action 0x43 arg 0x40, "Reload folder" */
#define SPF_ARG_SAVE_VEHICLES 81   /* v0.6 .rodata 0xd1730 row 0: action 0x43 arg 0x51, "Save my car + attachments" */
#define SPF_ARG_RELOAD_VEHICLES 80 /* v0.6 .rodata 0xd1730 row 2: action 0x43 arg 0x50, "Reload folder" */
#define SPF_ARG_CROSS_IS_ONE 1     /* v0.6 .text 0xac170 loads the choice value of DAT_001852d0; .text 0xac1b2: cmpl $1, %eax; sete */
#define SPF_FILE_ARG 0x100         /* v0.6 .text 0x9fbfd: leal 0x100(%r12), %eax: a file row carries index + 0x100 */
#define SPF_FILE_ROWS_CAP 201      /* v0.6 .text 0x2acd1: cmpl $0xc9, %eax; 0x2acd6: cmovbl %eax, %ecx; 0x2acd9: store to DAT_0025d6cc */
#define SPF_HEADER_ROWS 3          /* v0.6 .rodata 0xd1338 (kind 4) and 0xd1348 (kind 5): the header row count in the kind entries of table 0xd1300 */
#define SPF_TIMEOUT_FRAMES 300     /* v0.6 .text 0x2af64..0x2af6f: 0x12d <= frame - start gives up with sound 6 */
#define SPF_TOKEN_SPAWN 0x0e       /* v0.6 .text 0xac20b: leal 0xe(%rax,%rdx): Spawn is 0xe */
#define SPF_TOKEN_DELETE 0x10      /* v0.6 .text 0xac207: leal (%rdx,%r9,2) with r9d = (cross == 1) & 1 (.text 0xac203): Delete is 0xe + 2 */
#define SPF_OSK_REOPEN_MAX 150     /* v0.6 .text 0x1d0c7..0x1d0d5: a keyboard closed without text reopens while count <= 0x95 */
#define SPF_HEAD_BYTES 768         /* this port: root tag, comment line and both attributes fit well within this */

/* Natives (runtime address = v0.6 dispatcher immediate + 0x400000). */
#define SPF_NAT_VEHICLE_PED_IS_IN 0x6eeeb50u /* v0.6 0x2a6d7: 3 slots {ped, 0}; the car test of a build save (.text 0x2a6d7) and the build itself (.text 0x2b2a1) */
#define SPF_NAT_ENTITY_ROTATION 0x6f60530u /* v0.6 0x6704f: 3 slots {entity, 2}; radians Pitch, Roll, Yaw, turned into degrees by FUN_00167040 */
#define SPF_NAT_ENTITY_COORDS 0x6f5d2e0u /* v0.6 0xa8942: 3 slots {entity, 1} into entry + 0x08 of FUN_001a884f */

/* Object fields of FUN_0015cdff (.text 0x5ce0d and 0x5ce11): entity + 0x20 -> info, info + 0x60 -> u64 model. */
#define SPF_INFO 0x20u
#define SPF_RAW_MODEL 0x60u

/* Floats of the saved entry: v0.6 FUN_00167040 (.text 0x6705c loads 0xd3834; .text 0x670a7 stores the degree). */
#define SPF_RAD_TO_DEG 57.29578f       /* v0.6 .rodata 0xd3834 = 0x42652ee1, the float of 180 / pi */
#define SPF_ANGLE_HIGH 180.0f          /* v0.6 .rodata 0xd3944: above it, add -360 (0xd3734) */
#define SPF_ANGLE_LOW (-180.0f)        /* v0.6 .rodata 0xd3730: below it, add 360 (0xd38d8) */
#define SPF_SCALE_DEFAULT 100u         /* v0.6 .text 0xa890c: movw $0x64, 0x38(%r15); the loader prints raw / 100.0 (.rodata 0x4e43c0) */
#define SPF_TYPE_OBJECT 3              /* v0.6 .text 0x2b9c2..0x2b9d4: FUN_001a884f(1, slot, handle, 3 lanes, name, 0); .text 0xa8908 stores the lane count as the type */
#define SPF_TYPE_VEHICLE 2             /* v0.6 .text 0x2b320: pushq $2 before the call of FUN_001a884f at .text 0x2b32f (the car of a build) */
#define SPF_FLAG_FROZEN 0x01           /* entry + 0x3f bit 0 -> <FrozenPos> (loader .text 0x25611) */
#define SPF_FLAG_INVISIBLE 0x04        /* entry + 0x3f bit 2: set means <IsVisible>false</IsVisible> (loader .text 0x2563c) */
#define SPF_FLAG_INVINCIBLE 0x08       /* entry + 0x3f bit 3 -> <IsInvincible> (loader .text 0x2566a) */
#define SPF_FLAG_NO_COLLISION 0x02     /* entry + 0x3f bit 1 -> <IsCollisionProof> (loader .text 0x25694) */
#define SPF_UNATTACHED 0xff            /* entry + 0x42 = -1 -> <Attachment isAttached="false"/> (loader .text 0x2590f) */
#define SPF_HASH_NAME_MAX 23           /* v0.6 .text 0xa891f: cmpq $0x17; loader .text 0x2559b prints %.23s */
#define SPF_NAME_MAX 31                /* v0.6 .text 0x1d2b9: cmpq $0x1f: keyboard text cut to 31 characters */
#define SPF_VEH_ROWS 327               /* v0.6 FUN_001a863c (.text 0xa863c): 0x147 rows at 0xf1e30 = kVeh of this port */

/* ============================== v0.6 loader: folders, file names, XML =================================== */
#define SPF_XML_BASE "/data/leonida/xml"                     /* loader cx_op 0x1e3b4..0x1e3e1: mkdir of this, then the kind folder */
#define SPF_DIR_MAPS "/data/leonida/xml/spooner/maps"        /* CX_K[4].dir "spooner/maps" (table 0x462640, RELA addend 0x4ac6f0) */
#define SPF_DIR_VEHICLES "/data/leonida/xml/spooner/vehicles" /* CX_K[5].dir "spooner/vehicles" (RELA addend 0x49eb0f) */
#define SPF_WORD_MAPS "map"              /* loader sx_text 0x24f28: the comment says "Leonida Spooner map" */
#define SPF_WORD_VEHICLES "vehicle build" /* loader sx_text 0x24f2f */
#define SPF_ROOT_MAPS "SpoonerPlacements" /* CX_K[4].root */
#define SPF_ROOT_VEHICLES "Vehicle"       /* CX_K[5].root */
#define SPF_AUTHOR_DEFAULT "unknown"      /* loader cx_new 0x24523..0x2452d: an empty author is written as "unknown" */
#define SPF_NAME_TRIES 98                 /* loader cx_new 0x248b0..0x248d3: " (2)" .. " (99)", then "nothing written" */
#define SPF_HEAD_FORMAT \
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" \
    "<!-- Leonida Spooner %s (XML_COMMUNITY.md, \"Spooner maps and vehicles\"). Share it: copy this file into %s/%s/ -->\n" \
    "<%s version=\"1\" name=\""
#define SPF_REFERENCE_FORMAT "  <ReferenceCoords><X>%.4f</X><Y>%.4f</Y><Z>%.4f</Z></ReferenceCoords>\n"
#define SPF_PLACEMENT_OPEN "  <Placement>\n"
#define SPF_PLACEMENT_CLOSE "  </Placement>\n"
#define SPF_ATTACHMENTS_OPEN "  <SpoonerAttachments>\n"
#define SPF_ATTACHMENTS_CLOSE "  </SpoonerAttachments>\n"
#define SPF_XML_CAP 32768u
#define SPF_FILE_CAP 160u

/* ============================== text helpers (freestanding) ============================================ */
static unsigned text_len(const char* s) { unsigned n = 0; while (s[n]) ++n; return n; }
static char* put_text(char* o, const char* s, char* end) { while (*s && o + 1 < end) *o++ = *s++; return o; }
static char* put_bytes(char* o, const char* s, unsigned n, char* end)
{
    for (unsigned i = 0; i < n && s[i] && o + 1 < end; ++i) *o++ = s[i];
    return o;
}
/* decimal, zero padded to at least width digits */
static char* put_uint(char* o, unsigned long long v, unsigned width, char* end)
{
    char d[24];
    unsigned n = 0;
    do { d[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n < width && n < sizeof d) d[n++] = '0';
    while (n && o + 1 < end) *o++ = d[--n];
    return o;
}
static char* put_hex(char* o, unsigned long long v, unsigned digits, char* end)
{
    for (unsigned i = digits; i && o + 1 < end; ) {
        --i;
        unsigned nib = (unsigned)(v >> (i * 4u)) & 0xfu;
        *o++ = (char)(nib < 10u ? '0' + nib : 'A' + nib - 10u);
    }
    return o;
}
/* fixed decimals of v, printed like printf("%.<decimals>f"): the product |v| * 10^decimals is exact in a double
 * (a float has 24 significant bits, 10^4 = 2^4 * 625), so the tie case 0.03125 can occur and goes to even. */
static char* put_fixed(char* o, float v, unsigned decimals, char* end)
{
    double scale = 1.0;
    unsigned long long div = 1;
    for (unsigned i = 0; i < decimals; ++i) { scale *= 10.0; div *= 10u; }
    if (__builtin_signbit(v) && o + 1 < end) *o++ = '-';
    double product = (double)(v < 0 ? -v : v) * scale;
    unsigned long long whole = (unsigned long long)product;
    double fraction = product - (double)whole;
    if (fraction > 0.5 || (fraction == 0.5 && (whole & 1u))) ++whole;
    o = put_uint(o, whole / div, 1, end);
    if (decimals) {
        if (o + 1 < end) *o++ = '.';
        o = put_uint(o, whole % div, decimals, end);
    }
    return o;
}
static void copy_cut(const char* src, char* dst, unsigned cap)
{
    unsigned i = 0;
    for (; src[i] && i + 1 < cap; ++i) dst[i] = src[i];
    dst[i] = 0;
}
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }
static int same_ci(const char* a, const char* b)
{
    unsigned i = 0;
    for (; a[i] && b[i]; ++i) if (lower((unsigned char)a[i]) != lower((unsigned char)b[i])) return 0;
    return !a[i] && !b[i];
}
static int less_ci(const char* a, const char* b)
{
    for (unsigned i = 0; a[i] || b[i]; ++i) {
        int x = lower((unsigned char)a[i]), y = lower((unsigned char)b[i]);
        if (x != y) return x < y;
    }
    return 0;
}
/* loader tx_name (0x1fb20): at most 31 characters, a control character or space stays a space, DEL becomes a
 * space, an invalid UTF-8 lead becomes '?', and the cut never splits a multi-byte character. */
static void file_slug(const char* src, char* dst, unsigned cap)
{
    unsigned n = 0;
    for (unsigned i = 0; src[i] && n + 1 < cap && n < SPF_NAME_MAX;) {
        unsigned char c = (unsigned char)src[i];
        unsigned len = c < 0x80u ? 1u : (c & 0xe0u) == 0xc0u ? 2u : (c & 0xf0u) == 0xe0u ? 3u : (c & 0xf8u) == 0xf0u ? 4u : 0u;
        if (len > 1) {
            unsigned k = 1;
            for (; k < len && (src[i + k] & 0xc0u) == 0x80u; ++k) {}
            if (k != len) { dst[n++] = '?'; ++i; continue; }
            if (n + len >= cap || n + len > SPF_NAME_MAX) break;
            for (k = 0; k < len; ++k) dst[n++] = src[i + k];
            i += len;
            continue;
        }
        dst[n++] = (char)(c < 0x21u || c == 0x7fu ? ' ' : c);
        ++i;
    }
    dst[n] = 0;
}
/* loader sx_text (0x24f7d..0x25083): text of an attribute; & < > " escaped, anything below 0x21 printed as a space. */
static char* put_attr(char* o, const char* s, char* end)
{
    for (; *s && o + 1 < end; ++s) {
        unsigned char c = (unsigned char)*s;
        const char* rep = c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '"' ? "&quot;" : 0;
        if (rep) o = put_text(o, rep, end);
        else *o++ = (char)(c < 0x21u ? ' ' : c);
    }
    return o;
}

/* ============================== state ================================================================== */
extern int32_t g_frame;
extern int32_t g_page;
extern int32_t g_rev;

int32_t g_spoonerCross; /* the "Cross on a map" / "Cross on a build" choice: 0 Spawn, 1 Delete (v0.6 slot 0x1852d0) */

enum { LIST_IDLE, LIST_LISTING, LIST_HEAD };
enum { SV_NONE, SV_NAME, SV_AUTHOR_OPEN, SV_AUTHOR, SV_WRITE, SV_WRITING };
static int s_list, s_save;
static int s_req_kind;   /* kind whose folder is being listed */
static int s_save_kind;  /* kind of the running save */
static unsigned s_bank;  /* bank being filled (0 or 1) */
static int32_t s_list_frame, s_save_frame;
static unsigned s_reopens, s_author_wait, s_refusals;
/* Two banks: the script thread fills one while the pad hook may still read rows of the other. */
static SpoonerFile s_files[2][SPF_FILES_MAX];
static unsigned s_nfiles, s_heads, s_bad;
static unsigned s_total;  /* every .xml file of the listing, also the ones beyond SPF_FILES_MAX */
/* atomic word: kind in bits 0..7, count in 8..23, limit in 24..31, bank in 32..35 */
static uint64_t s_listed;
static uint32_t s_token; /* request mailbox, one slot, taken with one compare-exchange (v0.6 DAT_0025d6c8) */
static int s_fs_pending; /* one of our requests is in flight */
static int s_map_loading, s_build_busy;
static uint64_t s_build_model;
static char s_names[OL_FS_CAP];
static unsigned s_names_len, s_names_pos;
static char s_head[SPF_HEAD_BYTES], s_path[SPF_FILE_CAP], s_last_author[SPF_NAME_MAX + 1];
static char s_save_name[SPF_NAME_MAX + 1], s_save_author[SPF_NAME_MAX + 1];
static char s_saved_msg[SPF_FILE_MAX + 8];
static char s_xml[SPF_XML_CAP];
static unsigned s_xml_len, s_left_out;
static char s_status[96];
static char s_more[12];
static const char* (*s_name_hook)(uint64_t model);

static void set_status(const char* s)
{
    copy_cut(s, s_status, sizeof s_status);
    if (g_page == OL_SPOONER_FILES_MAPS || g_page == OL_SPOONER_FILES_VEHICLES) ++g_rev;
}
static int kind_of(int page)
{
    return page == OL_SPOONER_FILES_MAPS ? SPF_KIND_MAPS : page == OL_SPOONER_FILES_VEHICLES ? SPF_KIND_VEHICLES : 0;
}
static const char* dir_of(int kind) { return kind == SPF_KIND_MAPS ? SPF_DIR_MAPS : SPF_DIR_VEHICLES; }
static void publish(int kind, unsigned count, unsigned limit, unsigned bank)
{
    if (count > SPF_FILE_ROWS_CAP) count = SPF_FILE_ROWS_CAP;
    __atomic_store_n(&s_listed, (uint64_t)(unsigned)kind | (uint64_t)count << 8 | (uint64_t)limit << 24 | (uint64_t)bank << 32,
                     __ATOMIC_RELEASE);
    if (g_page == OL_SPOONER_FILES_MAPS || g_page == OL_SPOONER_FILES_VEHICLES) ++g_rev;
}
static uint64_t listed(void) { return __atomic_load_n(&s_listed, __ATOMIC_ACQUIRE); }
static int listed_kind(uint64_t l) { return (int)(l & 0xffu); }
static SpoonerFile* bank(unsigned b) { return s_files[b & 1u]; }

/* ============================== rows (pad hook, row builder) ========================================== */
static const char* const kCross[3] = {"Spawn", "Delete", 0}; /* v0.6 .rodata 0xd1480: two names of both choice rows */
static const MenuItem kHeadMaps[SPF_HEADER_ROWS] = {
    {.type = 0, .action = SPF_ROW_ACTION, .arg = SPF_ARG_SAVE_MAPS, .label = "Save all spawned as a map"},
    {.type = 4, .label = "Cross on a map", .value = &g_spoonerCross, .min = 0, .max = 1, .names = kCross},
    {.type = 0, .action = SPF_ROW_ACTION, .arg = SPF_ARG_RELOAD_MAPS, .label = "Reload folder", .text = ""},
};
static const MenuItem kHeadVehicles[SPF_HEADER_ROWS] = {
    {.type = 0, .action = SPF_ROW_ACTION, .arg = SPF_ARG_SAVE_VEHICLES, .label = "Save my car + attachments"},
    {.type = 4, .label = "Cross on a build", .value = &g_spoonerCross, .min = 0, .max = 1, .names = kCross},
    {.type = 0, .action = SPF_ROW_ACTION, .arg = SPF_ARG_RELOAD_VEHICLES, .label = "Reload folder", .text = ""},
};

int spooner_files_page(int page) { return kind_of(page) != 0; }
const char* spooner_files_title(int page)
{
    /* v0.6 shows the title of the subpage row that led here: kSpoonerRoot rows 5 and 6; another page is not ours */
    if (!spooner_files_page(page)) return "";
    return page == OL_SPOONER_FILES_VEHICLES ? "Saved vehicles (XML)" : "Saved maps (XML)";
}
int spooner_files_enter(int page)
{
    if (!kind_of(page)) return 0;
    g_spoonerCross = 0;                                   /* v0.6 .text 0x4af3d..0x4af3f: xorl %eax, %eax; movl %eax, DAT_001852d0 */
    __atomic_store_n(&s_listed, 0u, __ATOMIC_RELEASE);   /* v0.6 .text 0x4af45: list kind 0, so the tick lists again */
    return 1;
}
int spooner_files_count(int page)
{
    int kind = kind_of(page);
    if (!kind) return 0;
    unsigned rows = SPF_HEADER_ROWS; /* v0.6 FUN_001a4969: .text 0xa5016 reads the file count at hdr + 8 (ReferenceCoords of the folder block) */
    uint64_t l = listed();
    if (listed_kind(l) == kind) {
        unsigned count = (unsigned)(l >> 8) & 0xffffu, limit = (unsigned)(l >> 24) & 0xffu;
        rows += count + (count < limit ? 1u : 0u); /* v0.6 .text 0xa5037: cmpl %eax, %edx; 0xa5039: adcl $0, %r14d */
    }
    return (int)rows;
}
int spooner_files_item(int page, int row, MenuItem* item, char* label)
{
    int kind = kind_of(page);
    if (!kind || !item || row < 0) return 0;
    if (row < SPF_HEADER_ROWS) {
        *item = (kind == SPF_KIND_MAPS ? kHeadMaps : kHeadVehicles)[row]; /* v0.6 .text 0x9fd4a: the kind's header table */
        return 1;
    }
    uint64_t l = listed();
    if (listed_kind(l) != kind) return 0;
    unsigned count = (unsigned)(l >> 8) & 0xffffu, limit = (unsigned)(l >> 24) & 0xffu;
    unsigned index = (unsigned)row - SPF_HEADER_ROWS; /* v0.6 .text 0x9fbc0: row minus the header count */
    if (index >= count) {
        if (index != count || count >= limit || !label) return 0;
        /* v0.6 .text 0x9fd85..0x9fdce: info row "More files not shown" with itoa(limit - count) */
        char* o = put_uint(s_more, limit - count, 1, s_more + sizeof s_more);
        *o = 0;
        *item = (MenuItem){.type = 5, .label = "More files not shown", .text = s_more};
        return 1;
    }
    const SpoonerFile* f = &bank((unsigned)(l >> 32))[index];
    /* v0.6 .text 0x9fc05 and 0x9fc0a: action 0x43, arg = index + 0x100 */
    *item = (MenuItem){.type = 0, .action = SPF_ROW_ACTION, .arg = (int32_t)(index + SPF_FILE_ARG), .label = f->name};
    /* v0.6 .text 0x9fc41..0x9fca3: text "by <author>" when the record's author is not empty */
    if (label) {
        char* o = label;
        *o = 0;
        if (f->author[0]) {
            o = put_text(o, "by ", o + 64);
            o = put_bytes(o, f->author, 0x46u, o + 64); /* FUN_0015e5bb copies at most 0x46 characters */
            *o = 0;
            item->text = label;
        }
    }
    return 1;
}
uint32_t spooner_files_token(int kind, int index, int cross)
{
    /* v0.6 .text 0xac1fd..0xac215: eax = index << 12 (.text 0xac200) + kind << 8 (.text 0xac1fd) + 2 * (cross == 1)
     * (.text 0xac203 and 0xac207) + 0xe (.text 0xac20b), then the kind again at bit 16 (.text 0xac212). In v0.6 that
     * kind overlaps an index from 16 on; this port puts it above the index, at bit 20. */
    return (uint32_t)(kind & 0xfu) << 20 | (uint32_t)(index & 0xffu) << 12 | (uint32_t)(kind & 0xfu) << 8 |
           (uint32_t)(cross == SPF_ARG_CROSS_IS_ONE ? SPF_TOKEN_DELETE : SPF_TOKEN_SPAWN);
}
static int load_in_progress(void)
{
    MapState state = map_load_status()->state;
    return (state >= MAP_OPENING && state <= MAP_CANCELLING) || s_build_busy;
}
int spooner_files_action(int page, uint8_t action, int arg)
{
    int kind = kind_of(page);
    if (!kind || action != SPF_ROW_ACTION) return 0;
    int save = kind == SPF_KIND_MAPS ? SPF_ARG_SAVE_MAPS : SPF_ARG_SAVE_VEHICLES;
    int reload = kind == SPF_KIND_MAPS ? SPF_ARG_RELOAD_MAPS : SPF_ARG_RELOAD_VEHICLES;
    uint32_t free = 0;
    if (arg == reload) {
        /* v0.6 FUN_001ab7a9, reload path: .text 0xac11b takes every function row with arg <= 0xff, .text 0xac123 stores
         * list kind 0 into DAT_0025d6d4 and .text 0xac0cf ends with sound 3 */
        __atomic_store_n(&s_listed, 0u, __ATOMIC_RELEASE);
        fx_sound_ok();
        return 1;
    }
    if (arg == save) {
        /* v0.6 .text 0xabe6c: the dispatcher stores the kind in DAT_0025d6e0; FUN_00129b92 (.text 0x2a636) then tests what there is to save */
        if (kind == SPF_KIND_MAPS && spooner_effects_count(SPOONER_KIND_OBJECT) == 0) {
            /* v0.6 .text 0x2a7df: "nothing spawned yet" for kind 4, told on .text 0x2a7f4 with sound 6 on .text 0x2a80e */
            set_status("Nothing spawned yet");
            fx_sound_fail();
            return 1;
        }
        if (!__atomic_compare_exchange_n(&s_token, &free, (uint32_t)kind << 24, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            fx_sound_fail();
        return 1;
    }
    if (arg < SPF_FILE_ARG) return 0;
    unsigned index = (unsigned)arg - SPF_FILE_ARG;
    int cross = g_spoonerCross == SPF_ARG_CROSS_IS_ONE;
    uint64_t l = listed();
    int refused = listed_kind(l) != kind; /* v0.6 .text 0xac1c3: the list must be this kind's */
    if (!refused) refused = index >= ((unsigned)(l >> 8) & 0xffffu); /* v0.6 .text 0xac1d3: index below the count */
    if (!refused && !cross) refused = load_in_progress(); /* v0.6 .text 0xac1e0..0xac1f3: kinds >= 4, Spawn, a load is running */
    uint32_t token = spooner_files_token(kind, (int)index, cross);
    /* v0.6 .text 0xac217..0xac24e: one compare-exchange into the mailbox; refused or taken -> sound 6 */
    if (refused || !__atomic_compare_exchange_n(&s_token, &free, token, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        fx_sound_fail();
    return 1;
}
const char* spooner_files_status(void) { return s_status; }
int spooner_files_osk_busy(void) { return s_save == SV_NAME || s_save == SV_AUTHOR_OPEN || s_save == SV_AUTHOR; }
int spooner_files_map_active(void) { return s_map_loading; }
uint64_t spooner_files_build_model(void) { return __atomic_load_n(&s_build_model, __ATOMIC_ACQUIRE); }
void spooner_files_set_name_hook(const char* (*hook)(uint64_t model)) { s_name_hook = hook; }
int spooner_files_map_file(int index, char* out, unsigned cap)
{
    uint64_t l = listed();
    if (!out || cap < 2 || index < 0 || listed_kind(l) != SPF_KIND_MAPS || (unsigned)index >= ((unsigned)(l >> 8) & 0xffffu))
        return 0;
    copy_cut(bank((unsigned)(l >> 32))[index].file, out, cap);
    return out[0] != 0;
}
void spooner_files_reset(void)
{
    s_list = LIST_IDLE;
    s_save = SV_NONE;
    s_req_kind = s_save_kind = 0;
    s_bank = 0;
    s_nfiles = s_heads = s_bad = s_names_len = s_names_pos = s_fs_pending = 0;
    s_reopens = s_author_wait = s_refusals = 0;
    s_map_loading = s_build_busy = 0;
    __atomic_store_n(&s_build_model, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_token, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_listed, 0u, __ATOMIC_RELEASE);
    g_spoonerCross = 0;
    s_last_author[0] = s_status[0] = s_saved_msg[0] = 0;
}

/* ============================== game reads (script thread) =========================================== */
static int pointer_ok(uint64_t p) { return p >= 0x10000u && p < 0x800000000000ull && !(p & 7u); }
/* FUN_0015bae8 (.text 0x5bae8): a handle of two zero words resolves to 0, otherwise the game's resolver answers. */
static uintptr_t entity_of(FxEntity e)
{
    if (!(e.slot[0] | e.slot[1])) return 0;
    uint64_t args[] = {e.slot[0], e.slot[1]};
    _Alignas(16) uint64_t handle[2] = {e.slot[0], e.slot[1]};
    args[0] = (uintptr_t)handle; /* the resolver takes the address of the two handle words */
    uintptr_t p = (uintptr_t)fx_call(GAME_ENTITY_FROM_HANDLE, args, 1);
    return pointer_ok(p) ? p : 0;
}
/* FUN_0015cdff (.text 0x5cdff): entity + 0x20 -> info + 0x60 -> model. This port tests the info pointer too. */
static uint64_t model_of(FxEntity e)
{
    uintptr_t entity = entity_of(e);
    if (!entity) return 0;
    uintptr_t info = (uintptr_t)fx_read64(entity + SPF_INFO);
    return pointer_ok(info) ? fx_read64(info + SPF_RAW_MODEL) : 0;
}
/* FUN_00166a24 with FUN_00167040 (.text 0x66a24, 0x67040): rotation in radians -> degrees, wrapped into -180..180 */
static int rotation_of(FxEntity e, float out[3])
{
    uint64_t args[3] = {e.slot[0], e.slot[1], 2};
    uint64_t raw[4] = {0, 0, 0, 0};
    fx_native(SPF_NAT_ENTITY_ROTATION, args, 3, raw);
    FxVec3 r = fx_vec3(raw);
    float v[3] = {r.x, r.y, r.z};
    for (unsigned i = 0; i < 3; ++i) {
        float deg = SPF_RAD_TO_DEG * v[i];
        if (deg > SPF_ANGLE_HIGH) deg += -360.0f;
        else if (deg < SPF_ANGLE_LOW) deg += 360.0f;
        out[i] = deg;
    }
    return 1;
}
static int position_of(FxEntity e, float out[3])
{
    uint64_t args[3] = {e.slot[0], e.slot[1], 1};
    uint64_t raw[4] = {0, 0, 0, 0};
    fx_native(SPF_NAT_ENTITY_COORDS, args, 3, raw);
    FxVec3 p = fx_vec3(raw);
    out[0] = p.x; out[1] = p.y; out[2] = p.z;
    return 1;
}
/* FUN_001a863c (.text 0xa863c): index of the model in the 327-row table, -1 when it is not a car of this menu. */
static int vehicle_row(uint64_t model)
{
    if (!model) return -1;
    for (unsigned i = 0; i < SPF_VEH_ROWS; ++i)
        if (model == ((uint64_t)kVeh[i].u_00 | ((uint64_t)kVeh[i].u_04 << 32))) return (int)i;
    return -1;
}

/* ============================== the saved entry and the XML text ===================================== */
typedef struct {
    uint64_t model;
    float pos[3], rot[3];
    uint8_t type, flags;
    char name[SPF_HASH_NAME_MAX + 1];
} Entry;
static Entry s_entries[SPF_ENTRIES_MAX];
static unsigned s_entry_count;
static float s_reference[3];

static void hash_name(uint64_t model, char out[SPF_HASH_NAME_MAX + 1])
{
    const char* hook = s_name_hook ? s_name_hook(model) : 0;
    if (hook && hook[0]) { copy_cut(hook, out, SPF_HASH_NAME_MAX + 1); return; }
    char* o = put_text(out, "0x", out + SPF_HASH_NAME_MAX + 1);
    o = put_hex(o, model, 16, out + SPF_HASH_NAME_MAX + 1);
    *o = 0;
}
/* loader sx_ent (0x25530..0x25b54) for an entry that is not attached: the element order and the texts are the
 * format strings of that function. `indent` is "    " for a map placement, "  " for the car of a build. */
static char* put_entry(char* o, unsigned index, const char* indent, int kind, char* end)
{
    const Entry* e = &s_entries[index];
    char line[16];
    char* end0 = line + sizeof line;
    int car = kind == SPF_KIND_VEHICLES && index == 0; /* loader .text 0x25104: only the car carries the player lines */
    *put_text(line, indent, end0) = 0;
    o = put_text(o, line, end);
    o = put_text(o, "<ModelHash>0x", end);
    o = put_hex(o, e->model, 16, end);
    o = put_text(o, "</ModelHash>\n", end);
    o = put_text(o, line, end);
    o = put_text(o, "<Type>", end);
    o = put_uint(o, e->type, 1, end);
    o = put_text(o, "</Type>\n", end);
    if (e->name[0]) { /* loader .text 0x2558e: the name line only when the entry has a name */
        o = put_text(o, line, end);
        o = put_text(o, "<HashName>", end);
        o = put_bytes(o, e->name, SPF_HASH_NAME_MAX, end);
        o = put_text(o, "</HashName>\n", end);
    }
    /* loader .text 0x255c3: InitialHandle is the index + 1 */
    o = put_text(o, line, end);
    o = put_text(o, "<InitialHandle>", end);
    o = put_uint(o, index + 1u, 1, end);
    o = put_text(o, "</InitialHandle>\n", end);
    /* loader .text 0x25611..0x256b4: four flag lines from entry + 0x3f; bit 2 is the inverted IsVisible (.text 0x2563c) */
    {
        static const char* const tag[4] = {"FrozenPos", "IsVisible", "IsInvincible", "IsCollisionProof"};
        static const uint8_t bit[4] = {SPF_FLAG_FROZEN, SPF_FLAG_INVISIBLE, SPF_FLAG_INVINCIBLE, SPF_FLAG_NO_COLLISION};
        for (unsigned i = 0; i < 4; ++i) {
            int on = (e->flags & bit[i]) != 0;
            if (i == 1u) on = !on;
            o = put_text(o, line, end);
            o = put_text(o, "<", end);
            o = put_text(o, tag[i], end);
            o = put_text(o, on ? ">true</" : ">false</", end);
            o = put_text(o, tag[i], end);
            o = put_text(o, ">\n", end);
        }
    }
    if (e->type == 3) { /* loader .text 0x256ba: the scale line of a ped or object, raw / 100.0 */
        o = put_text(o, line, end);
        o = put_text(o, "<Scale>", end);
        o = put_fixed(o, (float)SPF_SCALE_DEFAULT / 100.0f, 2, end);
        o = put_text(o, "</Scale>\n", end);
    }
    if (car) { /* loader .text 0x25710: v0.6 .text 0x2b352 and 0x2b37f copy two vehicle-player settings (DAT_002510d4, DAT_00251170) that this port does not have: 0 */
        o = put_text(o, line, end);
        o = put_text(o, "<PlayerInvisible>false</PlayerInvisible>\n", end);
        o = put_text(o, line, end);
        o = put_text(o, "<PlayerAlpha>0</PlayerAlpha>\n", end);
    }
    if (e->type == SPF_TYPE_VEHICLE) { /* loader .text 0x2575f: a vehicle always carries its properties block */
        o = put_text(o, line, end);
        o = put_text(o, "<VehicleProperties neon=\"0\">\n", end);
        o = put_text(o, line, end);
        o = put_text(o, "</VehicleProperties>\n", end);
    }
    if (!car) { /* loader .text 0x256ea and 0x257f3: the car of a build has no position */
        o = put_text(o, line, end);
        o = put_text(o, "<PositionRotation>", end);
        static const char* const axis[6] = {"X", "Y", "Z", "Pitch", "Roll", "Yaw"};
        for (unsigned i = 0; i < 6; ++i) {
            o = put_text(o, "<", end);
            o = put_text(o, axis[i], end);
            o = put_text(o, ">", end);
            o = put_fixed(o, i < 3 ? e->pos[i] : e->rot[i - 3], 4, end);
            o = put_text(o, "</", end);
            o = put_text(o, axis[i], end);
            o = put_text(o, ">", end);
        }
        o = put_text(o, "</PositionRotation>\n", end);
    }
    /* loader .text 0x2590f and 0x25960: not attached */
    o = put_text(o, line, end);
    o = put_text(o, "<Attachment isAttached=\"false\"/>\n", end);
    return o;
}
/* loader sx_text (0x24f10): the whole file. */
static int build_xml(int kind, const char* name, const char* author)
{
    static const char base[] = SPF_XML_BASE;
    char* o = s_xml;
    char* end = s_xml + sizeof s_xml;
    const char* word = kind == SPF_KIND_MAPS ? SPF_WORD_MAPS : SPF_WORD_VEHICLES;
    const char* root = kind == SPF_KIND_MAPS ? SPF_ROOT_MAPS : SPF_ROOT_VEHICLES;
    const char* dir = kind == SPF_KIND_MAPS ? "spooner/maps" : "spooner/vehicles";
    o = put_text(o, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n", end);
    o = put_text(o, "<!-- Leonida Spooner ", end);
    o = put_text(o, word, end);
    o = put_text(o, " (XML_COMMUNITY.md, \"Spooner maps and vehicles\"). Share it: copy this file into ", end);
    o = put_text(o, base, end);
    o = put_text(o, "/", end);
    o = put_text(o, dir, end);
    o = put_text(o, "/ -->\n<", end);
    o = put_text(o, root, end);
    o = put_text(o, " version=\"1\" name=\"", end);
    o = put_attr(o, name, end);
    o = put_text(o, "\" author=\"", end);
    o = put_attr(o, author, end);
    o = put_text(o, "\">\n", end);
    if (o + 1 >= end) return 0;
    if (kind == SPF_KIND_MAPS) {
        static const char* const axis[3] = {"X", "Y", "Z"};
        o = put_text(o, "  <ReferenceCoords>", end);
        for (unsigned i = 0; i < 3; ++i) {
            o = put_text(o, "<", end); o = put_text(o, axis[i], end); o = put_text(o, ">", end);
            o = put_fixed(o, s_reference[i], 4, end);
            o = put_text(o, "</", end); o = put_text(o, axis[i], end); o = put_text(o, ">", end);
        }
        o = put_text(o, "</ReferenceCoords>\n", end);
        for (unsigned i = 0; i < s_entry_count && o + 1 < end; ++i) {
            o = put_text(o, SPF_PLACEMENT_OPEN, end);
            o = put_entry(o, i, "    ", kind, end);
            o = put_text(o, SPF_PLACEMENT_CLOSE, end);
        }
    } else {
        o = put_entry(o, 0, "  ", kind, end);
        o = put_text(o, SPF_ATTACHMENTS_OPEN, end);
        for (unsigned i = 1; i < s_entry_count && o + 1 < end; ++i) {
            o = put_text(o, "    <Attachment>\n", end);
            o = put_entry(o, i, "      ", kind, end);
            o = put_text(o, "    </Attachment>\n", end);
        }
        o = put_text(o, SPF_ATTACHMENTS_CLOSE, end);
    }
    o = put_text(o, "</", end);
    o = put_text(o, root, end);
    o = put_text(o, ">\n", end);
    if (o + 1 >= end) return 0;
    *o = 0;
    s_xml_len = (unsigned)(o - s_xml);
    return 1;
}

/* ============================== collect (script thread) ============================================= */
/* v0.6 .text 0x2b997..0x2b9d4: a map holds the 32 Spooner object slots of this menu (table 0x146640, names 0x14c400),
 * each through FUN_001a884f(1, slot, handle, 3 lanes, name, 0), so type 3, with the freeze setting (.text 0xa89c1..0xa89ce:
 * flags = category 1 && DAT_0024ad70). Before that, .text 0x2b932..0x2b995 walks the eight vehicle slots (0x146cc0) with
 * two lanes. The roster of this port has objects only, oldest first. At most 32 (loader table 0x4b1a30); the rest is left
 * out. */
static int live_objects(void)
{
    int n = spooner_effects_count(SPOONER_KIND_ANY), live = 0;
    for (int i = 0; i < n; ++i) {
        FxEntity e;
        if (spooner_effects_entry(i, &e) == SPOONER_KIND_OBJECT && model_of(e)) ++live;
    }
    return live;
}
static void collect_map(void)
{
    int live = live_objects();
    s_entry_count = 0;
    s_left_out = live > (int)SPF_OBJECTS_MAX ? (unsigned)(live - (int)SPF_OBJECTS_MAX) : 0u;
    FxEntity player;
    /* v0.6 .text 0x2b23a and 0x2b245: the reference position is zeroed, then filled from the player */
    s_reference[0] = s_reference[1] = s_reference[2] = 0.0f;
    if (fx_player(&player)) {
        FxVec3 p;
        if (fx_coords(player, &p)) { s_reference[0] = p.x; s_reference[1] = p.y; s_reference[2] = p.z; }
    }
    int n = spooner_effects_count(SPOONER_KIND_ANY);
    for (int i = 0; i < n && s_entry_count < SPF_OBJECTS_MAX; ++i) {
        FxEntity e;
        if (spooner_effects_entry(i, &e) != SPOONER_KIND_OBJECT) continue;
        Entry* t = &s_entries[s_entry_count];
        t->model = model_of(e);
        if (!t->model) continue; /* FUN_001a884f answers -1 for a handle the game does not know: no entry, no count */
        position_of(e, t->pos);
        rotation_of(e, t->rot);
        t->type = SPF_TYPE_OBJECT;
        t->flags = g_spoonerFreeze ? SPF_FLAG_FROZEN : 0;
        hash_name(t->model, t->name);
        ++s_entry_count;
    }
}
/* ============================== folder listing (script thread) ===================================== */
/* loader 0x3a6b0 through cx_scan .text 0x2107d: a file counts when its name ends in ".xml", either case */
static int ends_with_xml(const char* s, unsigned n)
{
    static const char suffix[4] = {'.', 'x', 'm', 'l'};
    if (n < 4) return 0;
    for (unsigned i = 0; i < 4; ++i) if (lower((unsigned char)s[n - 4u + i]) != suffix[i]) return 0;
    return 1;
}
/* attribute value with the five named entities and numeric entities decoded (loader tx_unesc) */
static void attr_text(const char* s, unsigned n, char* out, unsigned cap)
{
    static const char* const names[5] = {"amp;", "lt;", "gt;", "quot;", "apos;"};
    static const char repl[5] = {'&', '<', '>', '"', '\''};
    unsigned o = 0;
    for (unsigned i = 0; i < n && o + 1 < cap; ++i) {
        char c = s[i];
        if (c == '&') {
            unsigned k = 0;
            while (k < 5) {
                unsigned l = text_len(names[k]), j = 0;
                while (j < l && i + j < n && s[i + j] == names[k][j]) ++j;
                if (j == l) break;
                ++k;
            }
            if (k < 5) { out[o++] = repl[k]; i += text_len(names[k]) - 1u; continue; }
            if (i + 2 < n && s[i + 1] == '#') {
                unsigned v = 0, j = i + 2;
                int hex = s[j] == 'x' || s[j] == 'X';
                if (hex) ++j;
                while (j < n) {
                    int d = (unsigned char)s[j];
                    d = d >= '0' && d <= '9' ? d - '0' : hex && d >= 'a' && d <= 'f' ? d - 'a' + 10 : hex && d >= 'A' && d <= 'F' ? d - 'A' + 10 : -1;
                    if (d < 0) break;
                    v = v * (hex ? 16u : 10u) + (unsigned)d;
                    ++j;
                }
                if (j < n && s[j] == ';' && v && v < 128u) { out[o++] = (char)v; i = j; continue; }
            }
        }
        out[o++] = c;
    }
    out[o] = 0;
}
/* value of attribute `key` of the start tag in s[0..n), "" when absent */
static void find_attr(const char* s, unsigned n, const char* key, char* out, unsigned cap)
{
    unsigned k = text_len(key);
    out[0] = 0;
    for (unsigned i = 0; i + k + 2u < n; ++i) {
        if (s[i] != ' ' && s[i] != '\t' && s[i] != '\n' && s[i] != '\r') continue;
        unsigned j = i + 1, q = 0;
        while (q < k && j + q < n && s[j + q] == key[q]) ++q;
        if (q != k) continue;
        j += k;
        while (j < n && (s[j] == ' ' || s[j] == '\t')) ++j;
        if (j >= n || s[j] != '=') continue;
        ++j;
        while (j < n && (s[j] == ' ' || s[j] == '\t')) ++j;
        if (j >= n || (s[j] != '"' && s[j] != '\'')) continue;
        char quote = s[j++];
        unsigned v = j;
        while (v < n && s[v] != quote) ++v;
        attr_text(s + j, v - j, out, cap);
        return;
    }
}
/* index just past the '>' of the root start tag, 0 when the head holds none (loader cx_scan: "the root element") */
static unsigned root_end(const char* s, unsigned n)
{
    unsigned i = 0;
    while (i < n) {
        if (s[i] != '<') { ++i; continue; }
        if (i + 1 < n && s[i + 1] == '?') { while (i < n && s[i] != '>') ++i; ++i; continue; }
        if (i + 3 < n && s[i + 1] == '!' && s[i + 2] == '-' && s[i + 3] == '-') {
            while (i + 2 < n && !(s[i] == '-' && s[i + 1] == '-' && s[i + 2] == '>')) ++i;
            i += 3;
            continue;
        }
        if (i + 1 < n && (s[i + 1] == '!' || s[i + 1] == '/')) { while (i < n && s[i] != '>') ++i; ++i; continue; }
        unsigned j = i + 1;
        char quote = 0;
        while (j < n && (quote || s[j] != '>')) {
            if (!quote && (s[j] == '"' || s[j] == '\'')) quote = s[j];
            else if (quote && s[j] == quote) quote = 0;
            ++j;
        }
        return j < n ? j + 1u : 0u;
    }
    return 0;
}
static int same_text(const char* a, const char* b)
{
    unsigned i = 0;
    for (; a[i] && a[i] == b[i]; ++i) {}
    return !a[i] && !b[i];
}
static int starts_with(const char* s, const char* prefix, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) if (s[i] != prefix[i]) return 0;
    return 1;
}
static void files_status(unsigned n)
{
    char t[64];
    char* end = t + sizeof t;
    /* v0.6 .text 0x2ad24 ("files:") and 0x2ad2b ("files (bad ones: loader.log):"), then the number of listed files */
    char* o = put_text(t, s_bad ? "Files (bad ones: loader.log): " : "Files: ", end);
    o = put_uint(o, n, 1, end);
    *o = 0;
    /* like savedloc.c: "Saved: <file>" survives the listing that follows a write */
    if (s_saved_msg[0]) { set_status(s_saved_msg); s_saved_msg[0] = 0; }
    else set_status(t);
}
static void list_failed(const char* why)
{
    int kind = s_req_kind;
    s_list = LIST_IDLE;
    s_fs_pending = 0;
    set_status(why);
    fx_sound_fail();
    /* v0.6 .text 0x2aa85: after a refusal the kind counts as listed (three rows) until the page is entered again */
    if (kind) publish(kind, 0, 0, s_bank);
}
static void finish_listing(void)
{
    /* drop the files whose head could not be read (v0.6: a bad file is counted and not listed) */
    unsigned w = 0;
    for (unsigned i = 0; i < s_nfiles; ++i)
        if (s_files[s_bank][i].file[0]) { if (w != i) s_files[s_bank][w] = s_files[s_bank][i]; ++w; }
    s_nfiles = w;
    /* loader .text 0x24076: qsort with cx_cmp (0x249e0): name, then author, both case-insensitive */
    for (unsigned i = 1; i < w; ++i) {
        SpoonerFile key = s_files[s_bank][i];
        unsigned j = i;
        while (j > 0 && (less_ci(key.name, s_files[s_bank][j - 1u].name) ||
                         (same_ci(key.name, s_files[s_bank][j - 1u].name) && less_ci(key.author, s_files[s_bank][j - 1u].author)))) {
            s_files[s_bank][j] = s_files[s_bank][j - 1u];
            --j;
        }
        s_files[s_bank][j] = key;
    }
    /* v0.6 menu .text 0x2acf7..0x2ad17: the last author of the folder becomes the default of the author prompt */
    s_last_author[0] = 0;
    for (unsigned i = w; i-- > 0;)
        if (s_files[s_bank][i].author[0]) { copy_cut(s_files[s_bank][i].author, s_last_author, sizeof s_last_author); break; }
    s_list = LIST_IDLE;
    /* v0.6 .text 0x2acd1..0x2ace3: the limit is min(the files of the listing, 201); the helper lists at most 200.
     * This port leaves unreadable files out of that count as well: they get no row. */
    unsigned total = s_total > s_bad ? s_total - s_bad : 0u;
    publish(s_req_kind, w, total > SPF_FILE_ROWS_CAP ? SPF_FILE_ROWS_CAP : total, s_bank);
    files_status(w);
    fx_sound_ok(); /* v0.6 .text 0xac0cf: a listing ends with sound 3 */
}
static void make_path(const SpoonerFile* f, int kind)
{
    char* end = s_path + sizeof s_path;
    char* o = put_text(s_path, dir_of(kind), end);
    o = put_text(o, "/", end);
    o = put_text(o, f->file, end);
    *o = 0;
}
static void head_done(const OlFsResult* r, void* user)
{
    (void)user;
    s_fs_pending = 0;
    SpoonerFile* e = &s_files[s_bank][s_heads];
    if (!r->ok || !r->data || r->len > sizeof s_head) {
        ++s_bad;            /* loader cx_scan .text 0x2112d: "not readable" */
        e->file[0] = 0;
    } else {
        unsigned n = r->len;
        for (unsigned i = 0; i < n; ++i) s_head[i] = (char)r->data[i];
        char name[96], author[96];
        name[0] = author[0] = 0;
        unsigned end = root_end(s_head, n);
        if (end) {
            find_attr(s_head, end, "name", name, sizeof name);
            find_attr(s_head, end, "author", author, sizeof author);
        }
        if (!name[0]) {
            /* loader .text 0x235c8..0x23602: without a name attribute the record gets the file name without ".xml" */
            char stem[SPF_FILE_MAX];
            unsigned l = text_len(e->file);
            copy_cut(e->file, stem, sizeof stem);
            if (l >= 4 && l - 4u < sizeof stem) stem[l - 4u] = 0;
            file_slug(stem, name, sizeof name);
        }
        copy_cut(name, e->name, sizeof e->name);
        copy_cut(author, e->author, sizeof e->author);
    }
    ++s_heads;
    if (s_heads == s_nfiles) finish_listing();
}
static void next_head(void)
{
    if (s_heads == s_nfiles) { finish_listing(); return; }
    if (ol_fs_busy()) return;
    make_path(&s_files[s_bank][s_heads], s_req_kind);
    s_fs_pending = 1;
    s_list_frame = g_frame;
    if (!ol_fs_read(s_path, 0, sizeof s_head - 1u, head_done, 0)) {
        s_fs_pending = 0;
        /* the file service is busy with someone else: the same file again next tick, eight times */
        if (++s_refusals == 8u) {
            ++s_bad;
            s_files[s_bank][s_heads].file[0] = 0;
            ++s_heads;
            s_refusals = 0;
        }
    } else s_refusals = 0;
}
static void listed_done(const OlFsResult* r, void* user)
{
    (void)user;
    s_fs_pending = 0;
    if (!r->ok || !r->data || r->len >= sizeof s_names || r->len != r->total) {
        if (r->ok) { list_failed("Folder too large"); return; }
        if (r->error && same_text(r->error, "open")) {
            /* v0.6 cx_op 0x1e3e8..0x1e40e creates the folder before it lists, so a missing folder is an empty one.
             * The file service creates it with the first write. */
            s_nfiles = s_bad = s_heads = s_total = 0;
            finish_listing();
            set_status("Folder is empty");
            return;
        }
        /* v0.6 .text 0x2aa3d: "needs the loader's helper" with sound 6, and .text 0x2aa85: the kind counts as listed */
        list_failed("Needs the loader's helper (folder)");
        return;
    }
    unsigned n = r->len;
    for (unsigned i = 0; i < n; ++i) s_names[i] = (char)r->data[i];
    s_names_len = n;
    s_names_pos = 0;
    s_nfiles = s_bad = s_heads = s_refusals = 0;
    s_total = 0;
    while (s_names_pos < n) {
        const char* name = s_names + s_names_pos;
        unsigned l = 0;
        while (s_names_pos + l < n && name[l]) ++l;
        s_names_pos += l + 1u;
        if (!ends_with_xml(name, l)) continue;
        ++s_total;
        if (s_nfiles >= SPF_FILES_MAX) continue; /* loader log: "entries left out"; the count still feeds the limit */
        SpoonerFile* e = &s_files[s_bank][s_nfiles++];
        copy_cut(name, e->file, sizeof e->file);
        e->name[0] = e->author[0] = 0;
    }
    if (!s_nfiles) { finish_listing(); return; }
    s_list = LIST_HEAD;
}
static void list_tick(void)
{
    if (s_list == LIST_IDLE) {
        /* v0.6 .text 0x2a89a..0x2a965: the kind comes from the page that is open; a listed folder of that kind is left alone */
        int kind = kind_of(g_page);
        if (!kind || s_save != SV_NONE || s_build_busy || listed_kind(listed()) == kind) return;
        if (s_fs_pending || ol_fs_busy()) return;
        s_req_kind = kind;
        s_bank ^= 1u;
        s_list = LIST_LISTING;
        s_fs_pending = 1;
        s_list_frame = g_frame;
        if (!ol_fs_list(dir_of(kind), listed_done, 0)) { s_list = LIST_IDLE; s_fs_pending = 0; }
        return;
    }
    if (s_fs_pending) {
        /* v0.6 .text 0x2af5e..0x2af7f: more than 300 frames after the request gives up with sound 6 */
        if ((uint32_t)((uint32_t)g_frame - (uint32_t)s_list_frame) > SPF_TIMEOUT_FRAMES) {
            /* v0.6 .text 0x2af75: the state clears, the kind does not count as listed, so the next tick asks again */
            list_failed("Folder timeout");
            __atomic_store_n(&s_listed, 0u, __ATOMIC_RELEASE);
        }
        return;
    }
    if (s_list == LIST_HEAD) next_head();
}

/* ============================== save (script thread) ================================================= */
/* v0.6 .text 0x2a7ae..0x2a7f4: kinds 2 and 5 need the player in a car that this menu knows (FUN_001a863c). */
static int build_car(FxEntity* car, uint64_t* model)
{
    FxEntity player;
    uint64_t raw[4] = {0, 0, 0, 0};
    if (!fx_player(&player)) return 0;
    uint64_t args[3] = {player.slot[0], player.slot[1], 0};
    fx_native(SPF_NAT_VEHICLE_PED_IS_IN, args, 3, raw);
    car->slot[0] = raw[0];
    car->slot[1] = raw[1];
    *model = model_of(*car);
    return *model && vehicle_row(*model) >= 0;
}
/* v0.6 .text 0x2b282..0x2b334: the car the player sits in as entry 0, two lanes (type 2). */
static int collect_build(void)
{
    FxEntity car;
    uint64_t model;
    s_entry_count = 0;
    if (!build_car(&car, &model)) return 0;
    Entry* t = &s_entries[0];
    t->model = model;
    t->pos[0] = t->pos[1] = t->pos[2] = 0.0f;
    t->rot[0] = t->rot[1] = t->rot[2] = 0.0f;
    t->type = SPF_TYPE_VEHICLE;
    t->flags = 0;            /* v0.6 .text 0xa89c1: a category other than 1 without an attachment record gets no flag */
    hash_name(t->model, t->name);
    s_entry_count = 1;
    return 1;
}
/* exact (case-insensitive) match against the files or the names of the folder that is listed for this kind */
static int listed_has(int kind, const char* text, int by_name)
{
    uint64_t l = listed();
    if (listed_kind(l) != kind) return 0;
    const SpoonerFile* files = bank((unsigned)(l >> 32));
    unsigned count = (unsigned)(l >> 8) & 0xffffu;
    if (count > SPF_FILES_MAX) count = SPF_FILES_MAX;
    for (unsigned i = 0; i < count; ++i)
        if (same_ci(by_name ? files[i].name : files[i].file, text)) return 1;
    return 0;
}
/* loader cx_new 0x2485e..0x24926: <name>_by_<author>.xml, then " (2)" .. " (99)", in the kind's folder. The
 * existence test of v0.6 is stat(); this port has no stat request, so it compares with the current listing. */
static int build_path(int kind)
{
    char nslug[SPF_NAME_MAX + 1], aslug[SPF_NAME_MAX + 1];
    file_slug(s_save_name, nslug, sizeof nslug);
    file_slug(s_save_author[0] ? s_save_author : SPF_AUTHOR_DEFAULT, aslug, sizeof aslug);
    for (unsigned n = 1u; n <= SPF_NAME_TRIES; ++n) {
        char* end = s_path + sizeof s_path;
        char* o = put_text(s_path, dir_of(kind), end);
        o = put_text(o, "/", end);
        o = put_text(o, nslug, end);
        o = put_text(o, "_by_", end);
        o = put_text(o, aslug, end);
        if (n > 1u) {
            o = put_text(o, " (", end);
            o = put_uint(o, n, 1, end);
            o = put_text(o, ")", end);
        }
        o = put_text(o, ".xml", end);
        *o = 0;
        if (o + 1 >= end) return 0;
        if (!listed_has(kind, s_path + text_len(dir_of(kind)) + 1u, 0)) return 1;
    }
    return 0;
}
static void write_done(const OlFsResult* r, void* user)
{
    (void)user;
    s_fs_pending = 0;
    s_save = SV_NONE;
    if (!r->ok) { set_status("Save failed (write)"); fx_sound_fail(); return; }
    /* v0.6 .text 0x2bb77 logs "sx: save kind %d: %d entries"; this port shows the count with the file name */
    char t[SPF_FILE_MAX + 40];
    char* end = t + sizeof t;
    char* o = put_text(t, "Saved: ", end);
    o = put_text(o, s_path + text_len(dir_of(s_save_kind)) + 1u, end);
    o = put_text(o, " (", end);
    o = put_uint(o, s_entry_count, 1, end);
    if (s_left_out) {
        o = put_text(o, " entries, ", end);
        o = put_uint(o, s_left_out, 1, end);
        o = put_text(o, " left out", end);
    } else o = put_text(o, s_entry_count == 1u ? " entry" : " entries", end);
    o = put_text(o, ")", end);
    *o = 0;
    set_status(t);
    copy_cut(t, s_saved_msg, sizeof s_saved_msg);
    /* the folder is listed again, so the new file appears (v0.6 cx_op ends every op with a listing) */
    __atomic_store_n(&s_listed, 0u, __ATOMIC_RELEASE);
}
static void prepare_save(void)
{
    int kind = s_save_kind;
    if (kind == SPF_KIND_MAPS) collect_map();
    else if (!collect_build()) { set_status("Get in a car first"); fx_sound_fail(); s_save = SV_NONE; return; }
    if (!s_entry_count) { set_status("Nothing spawned yet"); fx_sound_fail(); s_save = SV_NONE; return; }
    if (!build_path(kind)) { set_status("Already saved: nothing written"); fx_sound_fail(); s_save = SV_NONE; return; }
    if (!build_xml(kind, s_save_name, s_save_author[0] ? s_save_author : SPF_AUTHOR_DEFAULT)) {
        set_status("Save too large: nothing written");
        fx_sound_fail();
        s_save = SV_NONE;
        return;
    }
    s_save = SV_WRITE;
    s_refusals = 0;
    s_save_frame = g_frame;
}
/* v0.6 .text 0x1d0b6..0x1d0d7: a keyboard closed without text opens again, up to 150 times, then sound 6 */
static int reopen(const char* title, const char* def)
{
    if (s_reopens < SPF_OSK_REOPEN_MAX && ol_osk_open(title, def)) { ++s_reopens; return 1; }
    set_status("Keyboard closed: nothing saved");
    fx_sound_fail();
    s_save = SV_NONE;
    return 0;
}
static void begin_save(int kind)
{
    FxEntity car;
    uint64_t model;
    if (kind == SPF_KIND_VEHICLES && !build_car(&car, &model)) {
        set_status("Get in a car first"); /* v0.6 .text 0x2a7d5: the text of every refusal of kinds 2 and 5 */
        fx_sound_fail();
        return;
    }
    s_save_kind = kind;
    s_reopens = 0;
    s_save_name[0] = s_save_author[0] = 0;
    /* v0.6 .text 0x1d07b: the title of prompt 10 comes from the kind ("Map name", "Build name") */
    if (!ol_osk_open(kind == SPF_KIND_MAPS ? "Map name" : "Build name", 0)) {
        set_status("Keyboard refused");
        fx_sound_fail();
        return;
    }
    s_save = SV_NAME;
    set_status("Type the name (keyboard)");
}
static void save_tick(void)
{
    char text[64];
    int r;
    switch (s_save) {
    case SV_NONE: return;
    case SV_NAME:
        r = ol_osk_poll(text, sizeof text);
        if (r == 0) return;
        if (r < 0) { reopen(s_save_kind == SPF_KIND_MAPS ? "Map name" : "Build name", 0); return; }
        copy_cut(text, s_save_name, sizeof s_save_name); /* v0.6 .text 0x1d2b9: 31 characters; empty is allowed */
        s_author_wait = 0;
        s_save = SV_AUTHOR_OPEN;
        set_status("Type the author (keyboard)");
        return;
    case SV_AUTHOR_OPEN:
        /* savedloc.c: the game closes its dialog in the frame that reports state 1, so the next prompt waits */
        if (++s_author_wait < 4u) return;
        if (!ol_osk_open("Author (your name)", s_last_author)) { s_save_author[0] = 0; prepare_save(); return; }
        s_save = SV_AUTHOR;
        return;
    case SV_AUTHOR:
        r = ol_osk_poll(text, sizeof text);
        if (r == 0) return;
        if (r < 0) { reopen("Author (your name)", s_last_author); return; }
        s_save_author[0] = 0;
        if (r == 1) copy_cut(text, s_save_author, sizeof s_save_author); /* closed empty: saved without an author */
        if (s_save_author[0]) copy_cut(s_save_author, s_last_author, sizeof s_last_author);
        /* v0.6 .text 0x2af5e: 300 frames from here for the rest of the save */
        s_save_frame = g_frame;
        prepare_save();
        return;
    case SV_WRITE:
        if (s_list != LIST_IDLE || s_fs_pending || ol_fs_busy()) return;
        /* The state and the pending flag go up before the post: the file service may answer inline. */
        s_save = SV_WRITING;
        s_fs_pending = 1;
        if (!ol_fs_write(s_path, (const unsigned char*)s_xml, s_xml_len, 0, true, write_done, 0)) {
            s_fs_pending = 0;
            s_save = SV_WRITE;
            if (++s_refusals == 8u) { set_status("Save refused"); fx_sound_fail(); s_save = SV_NONE; }
        } else s_refusals = 0;
        return;
    case SV_WRITING: return; /* write_done() ends the save */
    }
}

/* ============================== requests (script thread) ============================================= */
static void build_done(const OlFsResult* r, void* user)
{
    (void)user;
    s_fs_pending = 0;
    s_build_busy = 0;
    __atomic_store_n(&s_build_model, 0u, __ATOMIC_RELEASE);
    uint64_t model = 0;
    if (r->ok && r->data && r->len < sizeof s_head) {
        unsigned n = r->len;
        for (unsigned i = 0; i < n; ++i) s_head[i] = (char)r->data[i];
        /* loader sx_text .text 0x25104: the car is the first entry of a build, written before <SpoonerAttachments> */
        for (unsigned i = 0; i + 20u < n; ++i) {
            if (s_head[i] != '<') continue;
            if (i + 19u < n && starts_with(s_head + i, "<SpoonerAttachments", 19u)) break;
            if (i + 12u < n && starts_with(s_head + i, "<ModelHash>0x", 13u)) {
                for (unsigned k = i + 13u; k < i + 29u && k < n; ++k) {
                    int c = (unsigned char)s_head[k], d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
                    if (d < 0) break;
                    model = model << 4 | (unsigned)d;
                }
                break;
            }
        }
    }
    __atomic_store_n(&s_build_model, model, __ATOMIC_RELEASE);
    if (!model) { set_status("No car in this build"); fx_sound_fail(); return; }
    char t[48] = "Build car: 0x";
    char* o = put_hex(t + text_len(t), model, 16, t + sizeof t);
    *o = 0;
    set_status(t);
}
static void spawn_tick(void)
{
    const MapStatus* st;
    if (s_map_loading) {
        /* v0.6 .text 0x2a5e4..0x2a620: "spawned:" (.text 0x2a5eb, string 0xda934) or "spawned, some left out
         * (menu.log, loader.log):" (.text 0x2a5db and 0x2a5f2, string 0xdbb74), sound 3 or 6; this port adds a count */
        st = map_load_status();
        if (st->state != MAP_DONE && st->state != MAP_ERROR && st->state != MAP_CANCELLED) return;
        s_map_loading = 0;
        if (st->state == MAP_DONE) {
            char t[80];
            char* o = put_text(t, st->skipped ? "Spawned, some left out (menu.log, loader.log): " : "Spawned: ", t + sizeof t);
            o = put_uint(o, st->skipped ? st->skipped : st->placed, 1, t + sizeof t);
            *o = 0;
            set_status(t);
            if (st->skipped) fx_sound_fail(); else fx_sound_ok();
        } else if (st->state == MAP_ERROR) {
            char t[64] = "Spawn failed: ";
            char* o = put_text(t + text_len(t), st->error ? st->error : "xml", t + sizeof t);
            *o = 0;
            set_status(t);
            fx_sound_fail();
        } else set_status("Spawn cancelled");
        return;
    }
    if (!s_build_busy) return;
    if (s_fs_pending) {
        if ((uint32_t)((uint32_t)g_frame - (uint32_t)s_save_frame) > SPF_TIMEOUT_FRAMES) {
            s_build_busy = 0;
            set_status("Build timeout");
            fx_sound_fail();
        }
        return;
    }
    if (s_list != LIST_IDLE || ol_fs_busy()) return;
    s_fs_pending = 1;
    s_save_frame = g_frame;
    if (!ol_fs_read(s_path, 0, sizeof s_head - 1u, build_done, 0)) {
        s_fs_pending = 0;
        if (++s_refusals == 8u) { s_build_busy = 0; set_status("Build refused"); fx_sound_fail(); }
    } else s_refusals = 0;
}
static void take_token(void)
{
    uint32_t t = __atomic_exchange_n(&s_token, 0u, __ATOMIC_ACQ_REL);
    if (!t) return;
    if ((t & 0xffu) == 0u) { /* a save: the kind sits above the token bits (v0.6 .text 0xabe6c stores it in DAT_0025d6e0) */
        int kind = (int)(t >> 24) & 0xf;
        if (s_save != SV_NONE || s_build_busy) { fx_sound_fail(); return; }
        begin_save(kind);
        return;
    }
    int kind = (int)(t >> 20) & 0xf, cross = (t & 0xffu) == SPF_TOKEN_DELETE; /* .text 0xac20b: 0xe, or 0x10 after the +2 */
    unsigned index = ((unsigned)t >> 12) & 0xffu;
    uint64_t l = listed();
    if (listed_kind(l) != kind || index >= ((unsigned)(l >> 8) & 0xffffu)) { fx_sound_fail(); return; }
    const SpoonerFile* f = &bank((unsigned)(l >> 32))[index];
    make_path(f, kind);
    if (cross) {
        /* v0.6 .text 0xac207: Delete is token 0x10 (0xe + 2); the helper then runs cx_remove -> remove(). fs_client.h has no
         * such request, so this port refuses instead of deleting. */
        set_status("Delete needs an unlink request in the file service");
        fx_sound_fail();
        return;
    }
    if (kind == SPF_KIND_MAPS) {
        /* v0.6 token 0xe (.text 0xac20b): the helper parses the file and the menu spawns its entries; here map_loader.c does both */
        if (!map_load_begin_dir(SPF_DIR_MAPS, f->file)) {
            set_status("Spawn refused (name or loader busy)");
            fx_sound_fail();
            return;
        }
        s_map_loading = 1;
        set_status("Spawn: loading");
        return;
    }
    s_refusals = 0;
    s_build_busy = 1;
}
void spooner_files_tick(void)
{
    take_token();
    list_tick();
    save_tick();
    spawn_tick();
}
