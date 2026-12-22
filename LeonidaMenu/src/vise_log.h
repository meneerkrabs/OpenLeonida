#ifndef OL_VISE_LOG_H
#define OL_VISE_LOG_H

#include <stddef.h>
#include <stdint.h>

/* CTRL page, single menu writer. Header follows the MDSL event (+0x1c0);
 * records live after ControlBlock and before the UI pointer (+0x800). */
#define OL_CTRL_VISE_LOG 0x1c4u
#define OL_CTRL_VISE_RECORDS 0x220u
#define OL_VISE_LOG_MAGIC 0x31474c56u /* VLG1 */
#define OL_VISE_LOG_COUNT 8u
#define OL_VISE_LOG_TEXT 48u

struct ol_vise_log_header {
    uint32_t magic, published, started;
};
struct ol_vise_log_record {
    uint32_t seq, len;
    unsigned char text[OL_VISE_LOG_TEXT];
};
_Static_assert((OL_VISE_LOG_COUNT & (OL_VISE_LOG_COUNT - 1u)) == 0, "slot order across u32 wrap");
_Static_assert(OL_CTRL_VISE_LOG + sizeof(struct ol_vise_log_header) <= OL_CTRL_VISE_RECORDS, "log header");
_Static_assert(OL_CTRL_VISE_RECORDS + OL_VISE_LOG_COUNT * sizeof(struct ol_vise_log_record) <= 0x800, "log slots");

static inline void ol_vise_log_push(void *ctrl, const char *msg, size_t len)
{
    if (!ctrl || !msg) return;
    unsigned char *base = ctrl;
    struct ol_vise_log_header *h = (void *)(base + OL_CTRL_VISE_LOG);
    struct ol_vise_log_record *slots = (void *)(base + OL_CTRL_VISE_RECORDS);
    uint32_t seq = h->magic == OL_VISE_LOG_MAGIC ? h->published + 1u : 1u;
    struct ol_vise_log_record *slot = &slots[(seq - 1u) % OL_VISE_LOG_COUNT];
    if (len > sizeof slot->text) len = sizeof slot->text;
    /* Invalidate the previous occupant before touching its bytes. The loader
     * samples started separately after copying the records, never an ACK. */
    __atomic_store_n(&h->started, seq, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    slot->seq = seq;
    slot->len = (uint32_t)len;
    __builtin_memcpy(slot->text, msg, len);
    __atomic_store_n(&h->published, seq, __ATOMIC_RELEASE);
    __atomic_store_n(&h->magic, OL_VISE_LOG_MAGIC, __ATOMIC_RELEASE);
}
#endif
