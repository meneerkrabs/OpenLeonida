/* An offline support archive. No directory listing, log reads, user strings
 * or environment data. Only two bounded, uncompressed text members. */
#include "host.h"
#include "internal.h"
#include "storage.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>

static void le16(uint8_t *p, uint16_t n)
{
    p[0] = (uint8_t)n;
    p[1] = (uint8_t)(n >> 8);
}
static void le32(uint8_t *p, uint32_t n)
{
    le16(p, (uint16_t)n);
    le16(p + 2, (uint16_t)(n >> 16));
}

BOOL supportBundle(char *out, int cap)
{
    if (!out || cap <= 0) return FALSE;
    *out = 0;
    if (vw_storage_root() < 0) return FALSE;
    char path[64], text[2][96];
    const char names[2][9] = {"info.txt", "mods.txt"};
    int n = snprintf(path, sizeof path, "ViceHook-support-%" PRIu64 ".zip", vw_now());
    if (n < 0 || n >= cap || (size_t)n >= sizeof path) return FALSE;
    int lengths[] = {snprintf(text[0], sizeof text[0], "POSIX loopback\ngame=%" PRIu32 "\nhook=%" PRIu32 "\n",
                              getGameVersion(), getHookVersion()),
                     snprintf(text[1], sizeof text[1], "plugins=%d\n", getPluginCount())};

    /* Fixed-width names and no extra fields, comments, timestamps or descriptors. */
    enum { NAME = 8, LOCAL = 30 + NAME, CENTRAL = 46 + NAME, END = 22 };
    uint8_t zip[2 * (LOCAL + CENTRAL) + sizeof text + END] = {0};
    size_t offsets[2], pos = 0;
    for (unsigned i = 0; i < 2; ++i) {
        if (lengths[i] < 0 || (size_t)lengths[i] >= sizeof text[i]) return FALSE;
        unsigned len = (unsigned)lengths[i];
        offsets[i] = pos;
        uint8_t *local = zip + pos;
        le32(local, 0x04034b50);
        le16(local + 4, 10);
        le16(local + 12, 33); /* DOS epoch 1980-01-01 */
        le32(local + 14, (uint32_t)crc32(0, (const Bytef *)text[i], len));
        le32(local + 18, len);
        le32(local + 22, len);
        le16(local + 26, NAME);
        memcpy(local + 30, names[i], NAME);
        memcpy(local + LOCAL, text[i], len);
        pos += LOCAL + len;
    }
    size_t directory = pos;
    for (unsigned i = 0; i < 2; ++i) {
        uint8_t *entry = zip + pos;
        le32(entry, 0x02014b50);
        le16(entry + 4, 20);
        memcpy(entry + 6, zip + offsets[i] + 4, 26);
        le32(entry + 42, (uint32_t)offsets[i]);
        memcpy(entry + 46, names[i], NAME);
        pos += CENTRAL;
    }
    uint8_t *end = zip + pos;
    le32(end, 0x06054b50);
    le16(end + 8, 2);
    le16(end + 10, 2);
    le32(end + 12, 2 * CENTRAL);
    le32(end + 16, (uint32_t)directory);
    if (!vw_file_write(path, zip, pos + END)) return FALSE;
    memcpy(out, path, (size_t)n + 1);
    return TRUE;
}
