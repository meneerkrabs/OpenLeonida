/* Host boundaries for the menu-link build, not a second script loader. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "natives.h"

static NativeResult unexpected_native(uintptr_t handler, const uint64_t *slots, int n)
{
    (void)handler; (void)slots; (void)n;
    abort();  /* example.luauc only logs */
}

/* As in glue_host_test.c: replace only the inline game call in the real glue. */
#define nat_result unexpected_native
#include "vise/vise_glue.c"
#undef nat_result

static union { ControlBlock ctrl; unsigned char bytes[0x4000]; } page;
ControlBlock *g_args = &page.ctrl;
static uint32_t now_ms;
static char messages[128];
static size_t used;

uint32_t fx_read32(uintptr_t addr) { (void)addr; return now_ms; }

/* The process uses the host allocator, not the console's freestanding libc. */
void ol_libc_set_clock_ms(uint64_t (*clock_ms)(void *), void *ud) { (void)clock_ms; (void)ud; }
int ol_libc_set_arena(void *ptr, size_t size) { (void)ptr; (void)size; return 0; }
size_t ol_libc_arena_stats(size_t *cur, size_t *peak) { *cur = *peak = 0; return 0; }

static void record(void *ud, vise_log_level_t level, const char *msg, size_t n)
{
    (void)ud;
    if (level == VISE_LOG_ERROR) fprintf(stderr, "%.*s\n", (int)n, msg);
    if (n >= sizeof messages - used) abort();
    memcpy(messages + used, msg, n);
    used += n;
    messages[used] = 0;
}

void script_go(void)
{
    uint32_t go = OL_CTRL_VISE_GO_MAGIC;
    memcpy(page.bytes + OL_CTRL_VISE_GO, &go, sizeof go);
}

void script_tick(void)
{
    now_ms += 16;
    ol_vise_tick();
    if (s_mgr) s_be.cfg.log = record;
}

void script_status(void)
{
    vise_script_status st;
    if (!s_mgr) puts("not started");
    else if (!vise_script_manager_status(s_mgr, "example.luauc", &st)) puts("not loaded");
    else printf("enabled=%d errors=%u ticks=%llu log=%s\n", st.enabled, st.errors,
                (unsigned long long)st.ticks, messages);
}

void script_stop(void)
{
    if (!vise_script_manager_shutdown(&s_mgr)) abort();
}
