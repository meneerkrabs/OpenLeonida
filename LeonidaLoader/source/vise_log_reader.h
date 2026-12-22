#ifndef OL_VISE_LOG_READER_H
#define OL_VISE_LOG_READER_H

#include <stdbool.h>
#include <stdio.h>
#include "vise_log.h"

/* The existing fast status read gives us the committed upper bound. Only
 * fetch records when it changes. Use a fresh started sample after the copy:
 * any slot reused during the copy is unsafe, even if its old seq was read. */
static inline void ol_vise_log_poll(const struct ol_vise_log_header *h, uint32_t *last,
                                    bool (*read_ctrl)(uint32_t, void *, uint32_t),
                                    void (*log_line)(const char *))
{
    if (h->magic != OL_VISE_LOG_MAGIC || h->published == *last) return;
    struct ol_vise_log_record slots[OL_VISE_LOG_COUNT];
    uint32_t started;
    if (!read_ctrl(OL_CTRL_VISE_RECORDS, slots, sizeof slots) ||
        !read_ctrl(OL_CTRL_VISE_LOG + offsetof(struct ol_vise_log_header, started),
                   &started, sizeof started)) return;

    uint32_t count = h->published - *last;
    if (count > OL_VISE_LOG_COUNT) count = OL_VISE_LOG_COUNT;
    for (; count; --count) {
        uint32_t seq = h->published - count + 1u;
        const struct ol_vise_log_record *s = &slots[(seq - 1u) % OL_VISE_LOG_COUNT];
        if (started - seq >= OL_VISE_LOG_COUNT || s->seq != seq || s->len > sizeof s->text) continue;
        char line[sizeof "vise log 4294967295 " + OL_VISE_LOG_TEXT];
        int n = snprintf(line, sizeof line, "vise log %u ", (unsigned)seq);
        if (n < 0 || (size_t)n + s->len >= sizeof line) continue;
        for (uint32_t i = 0; i < s->len; ++i) {
            unsigned char c = s->text[i];
            line[n++] = c >= 32 && c <= 126 ? (char)c : '?';
        }
        line[n] = 0;
        log_line(line);
    }
    *last = h->published;
}
#endif
