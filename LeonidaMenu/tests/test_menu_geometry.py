import pathlib
import subprocess
import tempfile
import unittest

SRC = pathlib.Path(__file__).resolve().parents[1] / 'src'


class MenuGeometry(unittest.TestCase):
    def test_footer_follows_visible_rows(self):
        source = r'''
#include <assert.h>
#include "menu_geometry.h"
int main(void) {
    OlMenuGeometry full = ol_menu_geometry(18, 18);
    OlMenuGeometry compact = ol_menu_geometry(18, 6);
    OlMenuGeometry short_page = ol_menu_geometry(3, 6);
    OlMenuGeometry empty = ol_menu_geometry(0, 6);
    assert(full.body_height == 1152 && full.footer_y == 1756);
    assert(compact.body_height == 384 && compact.footer_y == 988);
    assert(compact.footer_center_y == 1025.5);
    assert(short_page.body_height == 192 && short_page.footer_y == 796);
    assert(empty.body_height == 0 && empty.footer_y == 604);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            exe = pathlib.Path(tmp) / 'geometry'
            subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror',
                            '-I', str(SRC), '-x', 'c', '-', '-o', str(exe)],
                           input=source, text=True, check=True)
            subprocess.run([exe], cwd=tmp, check=True)
