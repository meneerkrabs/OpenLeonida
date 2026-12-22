"""Exercise the v0.6 Paint links through the real category filter, with no writes."""
from pathlib import Path
import subprocess
import tempfile
import unittest

if __package__:
    from .test_bullets_paint import STUB
else:
    from test_bullets_paint import STUB

SRC = Path(__file__).resolve().parents[1] / 'src'
PROBE = r"""
#include <assert.h>
#include "paint_preview.h"
#include "scan.h"
#include "items.h"
static VehicleItem items[5];
static VehicleItemDef defs[5];
uint64_t g_wdItems[2560];
intptr_t* vc_item_def(uint32_t token) { return token < 5 ? (intptr_t*)&items[token] : 0; }
uint32_t veh_item_label(const void* item) { return ((const VehicleItem*)item)->resource.hash; }
const char* lbl_text(uint32_t hash) { return hash == 1 ? "Pearl" : 0; }
int vc_collect(intptr_t vehicle, intptr_t data, uint64_t category, int mode) {
    assert(vehicle == 7 && data == 8 && !mode && category);
    uint32_t tokens[] = {1, 2, 1, 3, 4};
    return vc_add_from((intptr_t)tokens, 5, (int)category, 0);
}
int main(void) {
    const uint32_t hashes[] = {0x1b060a0c, 0x45080836, 0x805d8f10, 0xd2d6addc};
    const int args[] = {114, 115, 84, 116};
    for (int i = 0; i < 4; ++i) {
        assert(links[i].page == 41 && links[i].type == 1 && links[i].arg == args[i]);
        int style = paint_preview_style(130, links[i].arg);
        assert(style < -1 && !paint_preview_style(43, links[i].arg));
        for (int k = 1; k <= 4; ++k) {
            defs[k].category = k == 2 ? hashes[(i+1)%4] : hashes[i];
            items[k].resource = (VehicleResource){.hash=k, .enabled=k!=3, .definition=(uintptr_t)&defs[k]};
        }
        assert(paint_preview_fill(style, 7, 8) == 2);
        assert(g_wdItems[0] == 1 && g_wdItems[1] == 4);
        MenuItem row = {.action = 28}; char label[191];
        for (int j = 0; j < 2; ++j) {
            assert(paint_preview_item(style, g_wdItems[j], &row, label));
            assert(row.type == 5 && !row.action && !row.value && !row.page && !row.arg);
            assert(!strcmp(row.label, j ? "#00000004" : "Pearl"));
        }
        defs[1].category = 0; /* shared list no longer describes this category */
        assert(!paint_preview_item(style, 1, &row, label));
    }
    assert(!paint_preview_style(130, 113) && !paint_preview_fill(-1, 7, 8));
    assert(!paint_preview_fill(INT32_MIN, 7, 8) && !paint_preview_fill(-84, 0, 0));
    assert(!calls && !nwr);
    return 0;
}
"""


class Preview(unittest.TestCase):
    def test_paint_links(self):
        table = (SRC / 'tables/menu_vehsub.c').read_text().split('const MenuItem kVehsubPaint[', 1)[1].split('};', 1)[0]
        links = [line for line in table.splitlines() if '.page = 41,' in line]
        self.assertEqual(len(links), 4)
        scan = (SRC / 'scan.c').read_text()
        filt = scan[scan.index('int vc_add_from('):scan.index('int vc_collect(')]
        with tempfile.TemporaryDirectory() as tmp:
            probe = Path(tmp) / 'preview.c'
            exe = Path(tmp) / 'preview'
            probe.write_text(STUB + '\n#include "types.h"\nstatic const MenuItem links[] = {\n' +
                             '\n'.join(links) + '\n};\n' + PROBE + filt)
            subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I', SRC, probe,
                            SRC / 'bullets_paint.c', SRC / 'paint_preview.c', '-o', exe], check=True)
            subprocess.run([exe], check=True, timeout=5)
        self.assertIn('paint_preview_fill(g_vcStyle, vehicle, data)', scan)
        self.assertIn('paint_preview_style(parent, arg)', (SRC / 'pad.c').read_text())
        items = (SRC / 'items.c').read_text().split('case 41: {', 1)[1]
        self.assertLess(items.index('paint_preview_item('), items.index('item->action = 28;'))
