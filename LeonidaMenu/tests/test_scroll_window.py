import pathlib
import re
import subprocess
import tempfile
import unittest

SRC = pathlib.Path(__file__).resolve().parents[1] / 'src'


class ScrollWindow(unittest.TestCase):
    def test_expanding_window_fills_rows_without_moving_selection(self):
        # Compile the actual navigation routine without the console input hooks.
        pad = (SRC / 'pad.c').read_text()
        match = re.search(r'^__attribute__\(\(noinline\)\) void go\(.*?^}', pad,
                          re.MULTILINE | re.DOTALL)
        if match is None:
            self.fail('Navigation routine not found in pad.c')
        go = match.group()
        fixture = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "menu_confirm.h"
static OlDeletePrompt deletion;
static int32_t g_page, g_first, g_sel, g_maxVisible, g_rev, g_scrollRev;
static int32_t page_items(int32_t page) { return page == 46 ? 10 : 30; }
static void pad_event(uint16_t detail) { (void)detail; }
'''
        main = r'''
int main(void) {
    g_maxVisible = 6;
    go(46, 8);
    assert(g_first == 3 && g_sel == 8);
    g_maxVisible = 18;
    int revision = g_scrollRev;
    deletion.armed = true;
    go(46, g_sel);
    if (g_first != 0) {
        fprintf(stderr, "expanded short page starts at %d, expected 0\n", g_first);
        return 1;
    }
    assert(g_sel == 8 && g_scrollRev == revision + 1);
    assert(ol_delete_pending(&deletion));
    g_maxVisible = 6;
    go(2, 29);
    assert(g_first == 24 && !ol_delete_pending(&deletion));
    g_maxVisible = 18;
    go(2, g_sel);
    assert(g_first == 12 && g_sel == 29);
    go(2, 28);
    assert(g_first == 12 && g_sel == 28);
    go(2, 0);
    assert(g_first == 0 && g_sel == 0);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            exe = pathlib.Path(tmp) / 'scroll'
            subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror',
                            '-I', SRC, '-x', 'c', '-', '-o', str(exe)],
                           input=fixture + go + main, text=True, check=True)
            subprocess.run([exe], cwd=tmp, check=True)
