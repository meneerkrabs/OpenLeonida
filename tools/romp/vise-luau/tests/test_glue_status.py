"""Exercise the shipped menu glue, not the SDK-only host implementation."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
STUB = r'''
#include <assert.h>
#include <string.h>
#include "vise/vise_glue.c"

ControlBlock *g_args;
static unsigned samples;
size_t ol_libc_arena_stats(size_t *cur, size_t *peak) {
    ++samples;
    *cur = 17;
    *peak = 29;
    return 524288;
}

/* Synthetic table: only a local receiver can be called. */
static unsigned received;
static void record_slots(NativeCtx *ctx) {
    const uint64_t *a = ctx->args;
    if (!received) { /* Legacy five-slot coordinate request becomes exactly eight. */
        assert(ctx->arg_count == 8 && a[0] == 1 && a[1] == 2);
        assert(a[2] == (3 | (UINT64_C(4) << 32)) && a[3] == 5 && a[4] == 1);
        assert(!(a[5] | a[6] | a[7]));
    } else {
        assert(ctx->arg_count == (received == 1 ? 8 : 16));
        for (int i = 0; i < ctx->arg_count; ++i) assert(a[i] == UINT64_MAX - i);
    }
    ++received;
    ((NativeResult *)ctx->result)->slot[3] = UINT64_MAX;
}

static void check_transport(void) {
    ps5_ol_native_entry_t entry = {DECK_PLACE_HASH, (uintptr_t)record_slots};
    ps5_ol_table_t table = {&entry, 1};
    ps5_ol_backend_config_t cfg = {.ud = &table, .lookup = ps5_ol_table_lookup, .send = vise_send};
    ps5_ol_backend_init(&s_be, &cfg);
    vise_native_ctx_v1 c = {.size = sizeof c, .arg_count = 5, .args = {1, 2, 3, 4, 5}};
    assert(s_be.base.invoke_native(s_be.base.ud, entry.hash, &c) == VISE_OK);
    for (unsigned i = 0; i < 16; ++i) c.args[i] = UINT64_MAX - i;
    for (c.arg_count = 8; c.arg_count <= 16; c.arg_count *= 2) {
        c.returns[3] = 0;
        assert(s_be.base.invoke_native(s_be.base.ud, entry.hash, &c) == VISE_OK);
        assert(c.return_count == 4 && c.returns[3] == UINT64_MAX);
    }
    c.arg_count = 17;
    assert(s_be.base.invoke_native(s_be.base.ud, entry.hash, &c) == VISE_ERR_NOT_SUPPORTED);
    assert(received == 3);
}

int main(void) {
    check_transport();
    ControlBlock ctrl = {0};
    dbg_store(0x23);
    assert(!samples);
    g_args = &ctrl;
    const unsigned stages[] = {0x20, 0x23, 0xE0, 0xE1, 0x39, 0x33, 0x25, 0x51, 0x52};
    for (unsigned i = 0; i < 256; ++i) {
        unsigned stage = stages[i % (sizeof stages / sizeof *stages)];
        dbg_store(stage);
        uint32_t words[5];
        memcpy(words, (const unsigned char *)&ctrl + 0x1a0, sizeof words);
        assert(words[0] == 0 && words[1] == stage);
        assert(words[2] == 17 && words[3] == 29 && words[4] == 524288);
    }
    assert(samples == 256);
}
'''


class GlueStatus(unittest.TestCase):
    def test_stage_and_arena_without_waiting_for_a_loader(self):
        sdk = ROOT.parent / 'sdk-integratie'
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / 'status'
            (Path(tmp) / 'vise').symlink_to(ROOT / 'menu-link/src-vise', target_is_directory=True)
            # Discard the unrelated entry points: no game, VM or loader to poll in this test.
            strip = '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections'
            subprocess.run(['clang', '-std=gnu17', '-O2', '-Wall', '-Wextra', '-Werror',
                            '-ffunction-sections', '-fdata-sections', strip, '-I', tmp,
                            '-I', ROOT.parents[2] / 'LeonidaMenu/src', '-I', ROOT / 'luau/VM/include',
                            '-I', ROOT.parent / 'sdk-deck-plugin/include', '-I', sdk / 'include',
                            '-I', sdk / 'vendor/VISE/sdk/include', sdk / 'src/ps5_vise_backend_openleonida.c',
                            '-o', out, '-x', 'c', '-'],
                           input=STUB, text=True, check=True)
            # A hang guard for a batch, not a timing assertion about a single tick.
            subprocess.run([out], check=True, timeout=3)


if __name__ == '__main__':
    unittest.main()
