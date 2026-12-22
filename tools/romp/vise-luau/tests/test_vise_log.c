/* The producer writes through CTRL, the loader only sees independent copies. */
#include <assert.h>
#include <string.h>
#include "vise_log_reader.h"

static _Alignas(8) unsigned char page[0x4000];
static uint32_t last;
static unsigned reads, fail_at, lines;
static char output[OL_VISE_LOG_COUNT][80];

static bool read_ctrl(uint32_t off, void *dst, uint32_t len)
{
    assert(off <= sizeof page && len <= sizeof page - off);
    if (++reads == fail_at) return false;
    memcpy(dst, page + off, len);
    return true;
}

static void record(const char *line)
{
    assert(lines < OL_VISE_LOG_COUNT && strlen(line) < sizeof output[0]);
    strcpy(output[lines++], line);
}

static void poll_log(void)
{
    struct ol_vise_log_header h;
    memcpy(&h, page + OL_CTRL_VISE_LOG, sizeof h);
    reads = lines = 0;
    ol_vise_log_poll(&h, &last, read_ctrl, record);
}

int main(void)
{
    struct ol_vise_log_header *h = (void *)(page + OL_CTRL_VISE_LOG);
    struct ol_vise_log_record *slots = (void *)(page + OL_CTRL_VISE_RECORDS);
    memset(page, 0x5a, sizeof page); /* unknown layout: ignore, even if published is nonzero */
    poll_log();
    assert(!reads && !lines && !last);
    ol_vise_log_push(NULL, "ignored", 7);
    ol_vise_log_push(page, NULL, 42);
    assert(h->magic != OL_VISE_LOG_MAGIC);

    /* Several calls in one tick, including a non-terminated view and control bytes. */
    ol_vise_log_push(page, "one!", 3);
    ol_vise_log_push(page, "\n\r\0%\033\177", 6);
    ol_vise_log_push(page, "", 0);
    poll_log();
    assert(lines == 3 && last == 3);
    assert(!strcmp(output[0], "vise log 1 one"));
    assert(!strcmp(output[1], "vise log 2 ???%??"));
    assert(!strcmp(output[2], "vise log 3 "));
    poll_log();
    assert(!reads && !lines);

    /* A burst larger than the ring drops only the oldest records. */
    for (unsigned i = 0; i < OL_VISE_LOG_COUNT + 2; ++i) {
        char c = (char)('a' + i);
        ol_vise_log_push(page, &c, 1);
    }
    for (fail_at = 1; fail_at <= 2; ++fail_at) {
        poll_log();
        assert(!lines && last == 3); /* neither a failed copy nor a failed guard consumes */
    }
    fail_at = 0;
    poll_log();
    assert(lines == OL_VISE_LOG_COUNT && last == 13);
    for (unsigned i = 0; i < lines; ++i) {
        char expected[32];
        snprintf(expected, sizeof expected, "vise log %u %c", 6 + i, 'c' + i);
        assert(!strcmp(output[i], expected));
    }

    /* A writer reusing the oldest slot can tear its text before seq changes. */
    for (unsigned i = 0; i < OL_VISE_LOG_COUNT; ++i) ol_vise_log_push(page, "ok", 2);
    h->started = h->published + 1;
    slots[last % OL_VISE_LOG_COUNT].text[0] = '!';
    poll_log();
    assert(lines == OL_VISE_LOG_COUNT - 1 && !strcmp(output[0], "vise log 15 ok"));
    ol_vise_log_push(page, "bad", 3);
    slots[last % OL_VISE_LOG_COUNT].len = UINT32_MAX;
    ol_vise_log_push(page, "bad", 3);
    slots[(last + 1) % OL_VISE_LOG_COUNT].seq = 0;
    ol_vise_log_push(page, "next", 4);
    poll_log();
    assert(lines == 1 && !strcmp(output[0], "vise log 24 next"));

    /* Unsigned sequence rollover, max decimal width, truncation and sentinels. */
    last = h->published = UINT32_MAX - 1;
    char long_msg[100];
    memset(long_msg, 'x', sizeof long_msg);
    ol_vise_log_push(page, long_msg, sizeof long_msg);
    ol_vise_log_push(page, "zero", 4);
    ol_vise_log_push(page, "one", 3);
    poll_log();
    assert(lines == 3 && last == 1);
    assert(!strcmp(output[0], "vise log 4294967295 xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"));
    assert(!strcmp(output[1], "vise log 0 zero") && !strcmp(output[2], "vise log 1 one"));
    for (size_t i = 0; i < sizeof page; ++i) {
        if (i >= OL_CTRL_VISE_LOG && i < OL_CTRL_VISE_LOG + sizeof *h) continue;
        if (i >= OL_CTRL_VISE_RECORDS && i < OL_CTRL_VISE_RECORDS + OL_VISE_LOG_COUNT * sizeof *slots) continue;
        assert(page[i] == 0x5a);
    }
    puts("VISE log: burst, retry, overflow, overwrite, malformed records and wrap OK");
}
