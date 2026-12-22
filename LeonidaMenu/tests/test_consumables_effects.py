"""Consumables Menu effects (v0.6 action 61): tables against the v0.6 ELF, and the give/use/refill flow.

The C harness (test_consumables_effects.c) links consumables_effects.c against tests/fx_host_stub.c and a
scripted cons_game_* seam, so no test touches a game address.

The table test compares src/tables/consumable_items.c with the bytes of the v0.6 menu ELF. The ELF is not part
of the repo: set LEONIDA_V06_ELF, or keep it at the path the parity work uses. Without the ELF the byte compare
is skipped and only the pinned SHA-256 of those same bytes is checked.
"""
from pathlib import Path
import csv
import hashlib
import os
import re
import struct
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
ROOT = SRC.parent.parent
ELF = Path(os.environ.get('LEONIDA_V06_ELF',
                          Path.home() / '.hermes/cache/scratch/rea-parity/leonida06-menu.elf'))

# v0.6 menu ELF: .rodata is vaddr 0xd3600 at file offset 0xd4600, so file offset = vaddr + 0x1000.
REGISTRY_VADDR, REGISTRY_COUNT = 0xfb790, 76
WEAPONS_VADDR, WEAPON_ROW, WEAPON_COUNT = 0xef550, 0x1c, 111
REGISTRY_SHA256 = '04a4021539b42ba8f287b4dc56c3a7e83cb739fa27f53e03c6a8124341945b01'
WEAPONS_SHA256 = 'e10347884cef91a1c20bdc5f121696f6993e4d47f5a813837b69adcd95f5d467'  # of packed (u32 hash, u8 flags)

# FUN_00168bca: every hash it names and the kind it returns; everything else is 0.
KINDS = {0x98c9086d: 5, 0xa73aaf14: 5, 0x5377ebc6: 1, 0xa97b9828: 1, 0xaef4a2d2: 1, 0xe7db948f: 1,
         0x0c6e5db4: 1, 0x1b91fbfb: 1, 0xbfd0c5c4: 3, 0x083e46a4: 4, 0xa4d3299c: 2}


def relr_addresses(elf):
    """Every address the ELF's DT_RELR table relocates (section .relr.dyn)."""
    shoff, = struct.unpack_from('<Q', elf, 0x28)
    shentsize, shnum = struct.unpack_from('<HH', elf, 0x3a)
    out = []
    for i in range(shnum):
        sh_type, = struct.unpack_from('<I', elf, shoff + i * shentsize + 4)
        if sh_type != 19:  # SHT_RELR
            continue
        offset, size = struct.unpack_from('<QQ', elf, shoff + i * shentsize + 0x18)
        base = 0
        for (entry,) in struct.iter_unpack('<Q', elf[offset:offset + size]):
            if entry & 1 == 0:
                out.append(entry)
                base = entry + 8
            else:
                bits, k = entry >> 1, 0
                while bits:
                    if bits & 1:
                        out.append(base + 8 * k)
                    bits >>= 1
                    k += 1
                base += 8 * 63
    return out


class Effects(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.exe = Path(cls.tmp.name) / 'consumables_effects'
        subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC),
                        '-Dfx_native=fx_native_stub', '-c', str(HERE / 'fx_host_stub.c'),
                        '-o', str(Path(cls.tmp.name) / 'fx_host_stub.o')], check=True, timeout=60)
        # Exercise the actual action-61 switch arm without pulling in unrelated page owners.
        pad = (SRC / 'pad.c').read_text()
        arm = re.search(r'case CONSUMABLES_MENU_SPAWN:.*?(?=\n\s*case )', pad, re.S)
        if not arm:
            raise AssertionError('missing action-61 pad route')
        (Path(cls.tmp.name) / 'consumables_pad.inc').write_text(arm[0])
        subprocess.run([os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC),
                        '-D__attribute__(x)=', '-I', cls.tmp.name, str(SRC / 'tables/menu_consumables.c'),
                        str(HERE / 'test_consumables_effects.c'), str(Path(cls.tmp.name) / 'fx_host_stub.o'),
                        str(SRC / 'consumables_effects.c'), str(SRC / 'consumables_menu.c'),
                        str(SRC / 'tables' / 'consumable_items.c'), '-o', str(cls.exe)],
                       check=True, timeout=60)

    def run_case(self, name):
        result = subprocess.run([str(self.exe), name], capture_output=True, text=True, timeout=20)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(result.stdout.strip().splitlines()[-1], 'ok', result.stdout)
        return result.stdout

    def tables(self):
        lines = dict(line.split(' ', 1) for line in self.run_case('tables').splitlines() if ' ' in line)
        items = [int(x, 16) for x in lines['items'].split()]
        weapons = [(int(h, 16), int(f, 16)) for h, f in (x.split(':') for x in lines['weapons'].split())]
        kinds = [int(x) for x in lines['kinds'].split()]
        return items, weapons, kinds

    def test_registry_is_the_v06_table_byte_for_byte(self):
        items, weapons, _ = self.tables()
        self.assertEqual(len(items), REGISTRY_COUNT)
        self.assertEqual(len(weapons), WEAPON_COUNT)
        packed_items = struct.pack('<%dI' % REGISTRY_COUNT, *items)
        packed_weapons = b''.join(struct.pack('<IB', h, f) for h, f in weapons)
        self.assertEqual(hashlib.sha256(packed_items).hexdigest(), REGISTRY_SHA256)
        self.assertEqual(hashlib.sha256(packed_weapons).hexdigest(), WEAPONS_SHA256)
        if not ELF.exists():
            self.skipTest('v0.6 menu ELF not reachable (LEONIDA_V06_ELF); pinned SHA-256 checked only')
        elf = ELF.read_bytes()
        self.assertEqual(elf[0xfc790:0xfc790 + 4 * REGISTRY_COUNT], packed_items)
        self.assertEqual(REGISTRY_VADDR + 0x1000, 0xfc790)
        rows = [elf[WEAPONS_VADDR + 0x1000 + i * WEAPON_ROW:][:WEAPON_ROW] for i in range(WEAPON_COUNT)]
        self.assertEqual([(struct.unpack_from('<I', r)[0], r[0x19]) for r in rows], weapons)
        # Neither table holds pointers: no relocation may land inside them.
        hits = [a for a in relr_addresses(elf)
                if REGISTRY_VADDR <= a < REGISTRY_VADDR + 4 * REGISTRY_COUNT
                or WEAPONS_VADDR <= a < WEAPONS_VADDR + WEAPON_ROW * WEAPON_COUNT]
        self.assertEqual(hits, [])

    def test_registry_matches_the_parity_table(self):
        path = ROOT / 'parity' / 'v06' / 'actions' / 'spooner-consumables.md'
        if not path.exists():
            self.skipTest('parity/v06/actions not reachable from this copy')
        text = path.read_text().split('## Item-registry')[1]
        want = [int(m.group(1), 16) for m in re.finditer(r'^\| \d+ \| .*? \| `(0x[0-9a-f]{8})` \|$', text, re.M)]
        self.assertEqual(self.tables()[0], want)

    def test_item_kinds_follow_FUN_00168bca(self):
        items, _, kinds = self.tables()
        self.assertEqual(kinds, [KINDS.get(h, 0) for h in items])
        self.assertEqual({i: k for i, k in enumerate(kinds) if k},
                         {12: 5, 31: 1, 32: 1, 33: 1, 34: 1, 35: 1, 36: 1, 66: 2, 67: 3, 68: 4, 74: 5})
        self.assertTrue(set(KINDS) <= set(items))  # every hash the function names is a registry item

    def test_table_to_inventory(self):
        items, _, _ = self.tables()
        packed = struct.pack('<76I', *items)
        self.assertEqual(hashlib.sha256(packed).hexdigest(), REGISTRY_SHA256)
        self.assertIn('tested 76', self.run_case('rows'))

    def test_wrong_page_action_or_arg_is_refused(self):
        self.run_case('rejects')

    def test_give_then_hand_use_after_eleven_frames(self):
        self.run_case('give_and_use')

    def test_use_falls_back_to_the_registry_tree_and_reports_no_animation(self):
        self.run_case('use_tree')

    def test_a_busy_ped_is_cleared_at_most_three_times(self):
        self.run_case('busy')

    def test_missing_inventory_item_or_player_gives_nothing(self):
        self.run_case('failures')

    def test_reject_invalid_settings_refused_give_and_changed_owner(self):
        self.run_case('guards')

    def test_inventory_only_items_and_the_refused_transaction(self):
        self.run_case('inventory_only')

    def test_six_pack_is_given_without_the_carried_prop(self):
        self.run_case('sixpack')

    def test_body_armor_refills_the_six_slots(self):
        self.run_case('armour')

    def test_explosives_pack_sets_the_ammo_item_to_its_maximum(self):
        self.assertIn('explosive_weapons 4', self.run_case('explosives'))

    def test_ammo_pack_walks_the_owned_firearms(self):
        self.assertIn('ammo_weapons 56', self.run_case('ammo'))

    def test_ground_is_left_as_a_request(self):
        self.run_case('ground')


# Reviewed by hash, not by the conflicting names in the three source tables.
NATIVES = {
    'PED_BUSY':       ('0x0742F4121381B7F0', 0xbccc),
    'PED_CLEAR':      ('0x73B08EDD443F0130', 0xbd6d),
    'CAN_USE':        ('0x09D93418D2E643B2', 0xbec4),
    'START_USE':      ('0xABA16E88DDC31078', 0xbf0d),
    'ARMOUR_GET':     ('0x9B2B5774602469A3', 0xabe2),
    'ARMOUR_SET':     ('0xC3357AF4A6E5DEC9', 0xac13),
    'HAS_WEAPON':     ('0x770BD74372134FD0', 0x60d1c),
    'AMMO_ITEM':      ('0xCD94608B80152C74', 0x68e8d),
    'AMMO_MAX':       ('0x85DF36CC23E9EDD3', 0x68eae),
    'SET_ITEM_COUNT': ('0xEE189281A02E1E0F', 0x68eea),
}


class Source(unittest.TestCase):
    def test_effects_call_the_game_only_through_fx_and_the_seam(self):
        text = (SRC / 'consumables_effects.c').read_text()
        self.assertNotIn('offsets.h', text)
        self.assertNotIn('natives.h', text)
        self.assertNotRegex(text, r'\(\s*\*\s*\)\s*\(')  # no function-pointer casts
        self.assertNotRegex(text, r'\b(memcpy|memset|memcmp|strlen)\b')
        game = (SRC / 'consumables_game.c').read_text()
        self.assertNotRegex(game, r'\b(memcpy|memset|memcmp|strlen)\b')

    def test_every_native_cites_its_v06_call_site(self):
        text = (SRC / 'consumables_effects.c').read_text()
        defines = re.findall(r'#define (CONS_NATIVE_\w+) UINT64_C\((0x[0-9a-f]+)\)\s*/\* (0x[0-9a-f]+) @', text)
        self.assertEqual(len(defines), 10)
        self.assertEqual({name[len('CONS_NATIVE_'):] for name, _, _ in defines}, set(NATIVES))
        with (ROOT / 'tools/game/native_handlers.tsv').open() as stream:
            handlers = {(r[1], r[0]) for r in csv.reader(stream, delimiter='\t') if r and not r[0].startswith('#')}
        with (ROOT / 'tools/romp/sdk-native-table/data/native_table.tsv').open() as stream:
            table = {(r['joaat-hash'], r['ps5_handler']) for r in csv.DictReader(stream, delimiter='\t')}
        image = ELF.read_bytes() if ELF.exists() else None
        for name, runtime, offset in defines:
            key, site = NATIVES[name[len('CONS_NATIVE_'):]]
            self.assertIn((key, runtime), handlers, name)
            self.assertIn((key, runtime), table, name)
            self.assertEqual(int(runtime, 16), int(offset, 16) + 0x400000, name)
            if image:
                self.assertEqual(struct.unpack_from('<BI', image, site + 0x1000), (0xbf, int(offset, 16)), name)
        if image:
            # Plain inventory give is mov eax,imm32; no dispatcher bias.
            self.assertEqual(struct.unpack_from('<BI', image, 0xc29e + 0x1000), (0xb8, 0x3afc1e0))


if __name__ == '__main__':
    unittest.main()
