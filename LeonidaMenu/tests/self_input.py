"""Exercise the production pad value handler without linking the PS5 pad hook."""
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / 'src'
MENU = [str(SRC / 'self_menu.c'), str(SRC / 'tables/menu_self.c')]


def pad_input():
    pad = (SRC / 'pad.c').read_text()
    start = pad.index('void change(const MenuItem* item, int32_t direction)')
    change = pad[start:pad.index('\n}', start) + 2]
    return r"""
#include <assert.h>
#include "self_menu.h"
static int32_t g_maxVisible, g_page, g_sel;
static uint32_t g_valRev;
static void go(int page, int sel) { (void)page; (void)sel; assert(0); }
static void pad_event(uint16_t detail) { (void)detail; }
static void sound_hash(uint32_t hash) { (void)hash; }
""" + change + r"""
static void select_row(int page, int row, int direction)
{
    MenuItem item;
    assert(self_menu_item(page, row, &item, 0));
    assert(item.value && (item.type == 2 || item.type == 4));
    uint32_t before = g_valRev;
    change(&item, direction);
    assert(g_valRev == before + 1);
}
"""
