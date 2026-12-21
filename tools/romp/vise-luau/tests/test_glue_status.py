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

int main(void) {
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
                            '-I', sdk / 'vendor/VISE/sdk/include', '-o', out, '-x', 'c', '-'],
                           input=STUB, text=True, check=True)
            # A hang guard for a batch, not a timing assertion about a single tick.
            subprocess.run([out], check=True, timeout=3)


if __name__ == '__main__':
    unittest.main()
