"""Exercise the two Inventory rows across the real table and a recording game boundary."""
from pathlib import Path
import subprocess
import tempfile
import unittest


class Loadout(unittest.TestCase):
    def test_inventory(self):
        menu = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'inventory'
            subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Isrc',
                            '-D__attribute__(x)=', 'tests/test_weapon_loadout.c', 'src/weapon_menu.c',
                            'src/tables/menu_weapon.c', 'src/inventory_more.c', 'src/weapon_inventory2.c',
                            'src/weapon_loadout.c', 'src/tables/weapon_list.c', '-o', exe], cwd=menu, check=True, timeout=30)
            subprocess.run([exe], check=True, timeout=5)
