"""Weapon Menu (v0.6 p46) > Crosshair > "Crosshair style": src/xhair_style.c, the v0.6 block .text 0x20b67..0x20d11.

test_xhair_style.c drives the module against a fake of the three game objects it walks (asset record -> owner ->
HUD entry) and compares the ordered trace of every game access with the instruction order of the v0.6 block.
This file runs it and reads every constant of the module back from the v0.6 menu-ELF: the style table, each
instruction the module cites, the native handler and its slot count, the row the choice lives in, and
tools/v06_port.py --verify.
"""
from pathlib import Path
import hashlib
import json
import re
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SRC = HERE.parent / 'src'
MODULE = SRC / 'xhair_style.c'
HEADER = SRC / 'xhair_style.h'
ROWS = SRC / 'tables' / 'menu_weapon.c'
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import v06_evidence as ev  # noqa: E402

CC = ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-DXHAIR_STYLE_TEST', '-I' + str(SRC)]
CLANG = '/opt/homebrew/opt/llvm@23/bin/clang'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
# the cross-compile rule of docs/v06-portproces.md, with -Werror so a warning fails the gate
CROSS = [CLANG, '-Isrc', '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding', '-fno-builtin', '-nostdlib', '-fPIC',
         '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi', '-mbmi2', '-Wall', '-Wextra', '-Werror',
         '-DOL_TICK_RPC', '-DOL_VO_RELAY']
ELF_FALLBACK = Path.home() / '.hermes/cache/scratch/rea-parity/leonida06-menu.elf'
V06_ELF_SHA256 = '3c08933dc6c2945386f8c0bc01f639c0fb9bea43d670e6ebad1486fc06fb1e76'
STYLE_NAMES = ['Game', 'None', 'Dot', 'Simple', 'Pistol', 'Auto', 'Shotgun', 'Sniper', 'Rocket launcher',
               'Grenade launcher', 'Centre dot']
# the small-letter token whose Jenkins hash the style word is ("Game" is the word 0: no override)
STYLE_TOKENS = [None, 'none', 'dot', 'simple', 'pistol', 'auto', 'shotgun', 'sniper', 'rocket_launcher',
                'grenade_launcher', 'center']
STYLE_TABLE_VADDR = 0x1024E0  # .rodata
STYLE_NAMES_VADDR = 0xC4000  # .data.rel.ro, the names array of p46 row 15
STYLE_ROW_VADDR = 0x184A04  # .bss, the row value word the block reads at .text 0x20b67
HELD_WEAPON, ASSET_LOOKUP = 0x717D7E0, 0x1ED7BE0
ROW_LINE = '{4, 0, 0, 0, 0, "Crosshair style", (int32_t *)&g_weapon.crosshairStyle, 0, 10, 0, 0, kCrosshairStyle, 0},'

# .text 0x20b67..0x20d16: the crosshair block, every instruction that carries the logic
BLOCK = [
    (0x20b67, 'cmpl $0x0, 0x163e96(%rip) # 0x184a04'), (0x20b6e, 'movq 0x163e93(%rip), %r12 # 0x184a08'),
    (0x20b75, 'setne %al'), (0x20b78, 'testq %r12, %r12'), (0x20b7b, 'setne %cl'), (0x20b7e, 'orb %al, %cl'),
    (0x20b80, 'jne 0x20b94'),
    (0x20b94, 'movl 0xf97c6(%rip), %eax # 0x11a360'), (0x20b9a, 'testb $0x1, %al'), (0x20b9c, 'jne 0x20bbe'),
    (0x20bae, 'callq 0x5c598'), (0x20bb3, 'movq 0x163e4e(%rip), %r12 # 0x184a08'), (0x20bbe, 'xorl %ebx, %ebx'),
    (0x20bc0, 'cmpl $0x0, 0x163e3d(%rip) # 0x184a04'), (0x20bd0, 'orb %al, %cl'), (0x20bd2, 'cmpb $0x1, %cl'),
    (0x20bd5, 'jne 0x20d16'),
    (0x20bdb, 'cmpl $0x0, 0x163e22(%rip) # 0x184a04'), (0x20be2, 'jle 0x20bf8'), (0x20bea, 'cmpl $0xa, %eax'),
    (0x20bed, 'jg 0x20bf8'), (0x20bef, 'movslq 0x163e0e(%rip), %r13 # 0x184a04'), (0x20bf8, 'xorl %r13d, %r13d'),
    (0x20bfb, 'leaq 0xe18de(%rip), %rax # 0x1024e0'), (0x20c07, 'movl (%rax,%r13,4), %r14d'),
    (0x20c0b, 'movl 0xf9737(%rip), %eax # 0x11a348'), (0x20c11, 'pushq $0xa'), (0x20c14, 'divl %ecx'),
    (0x20c16, 'testl %edx, %edx'), (0x20c18, 'je 0x20c27'),
    (0x20c1a, 'cmpl 0x163df3(%rip), %r14d # 0x184a14'), (0x20c21, 'je 0x20d16'),
    (0x20c27, 'testq %r13, %r13'), (0x20c2c, 'sete %al'), (0x20c2f, 'xorb $0x1, %cl'), (0x20c34, 'jne 0x20c4d'),
    (0x20c3e, 'callq 0x5c18a'), (0x20c4a, 'movl %eax, %r15d'),
    (0x20c4d, 'testq %r12, %r12'), (0x20c50, 'je 0x20cb3'), (0x20c52, 'movl 0x163db8(%rip), %edi # 0x184a10'),
    (0x20c58, 'cmpl %edi, %r15d'), (0x20c5b, 'jne 0x20c6a'), (0x20c5d, 'cmpl 0x163db0(%rip), %r14d # 0x184a14'),
    (0x20c64, 'je 0x20d16'), (0x20c6a, 'callq 0x9f081'), (0x20c6f, 'cmpq 0x163d92(%rip), %rax # 0x184a08'),
    (0x20c76, 'jne 0x20ca4'), (0x20c78, 'movl 0x254(%r12), %eax'), (0x20c80, 'cmpl 0x163d8e(%rip), %eax # 0x184a14'),
    (0x20c86, 'jne 0x20ca4'), (0x20c88, 'movl 0x163d8a(%rip), %eax # 0x184a18'),
    (0x20c8e, 'movl %eax, 0x254(%r12)'), (0x20c96, 'movl 0x163d80(%rip), %eax # 0x184a1c'),
    (0x20c9c, 'movl %eax, 0x258(%r12)'), (0x20ca4, 'andq $0x0, 0x163d5c(%rip) # 0x184a08'),
    (0x20cac, 'andl $0x0, 0x163d61(%rip) # 0x184a14'), (0x20cb3, 'testq %r13, %r13'), (0x20cb6, 'je 0x20d16'),
    (0x20cb8, 'movl %r15d, %edi'), (0x20cbb, 'callq 0x9f081'), (0x20cc0, 'testq %rax, %rax'),
    (0x20cc3, 'je 0x20d16'), (0x20cc5, 'movq %rax, 0x163d3c(%rip) # 0x184a08'),
    (0x20ccc, 'movl %r15d, 0x163d3d(%rip) # 0x184a10'), (0x20cd3, 'movl %r14d, 0x163d3a(%rip) # 0x184a14'),
    (0x20cdd, 'leaq 0xc7d2e(%rip), %rdi # 0xe8a12'), (0x20ce7, 'movl 0x254(%rax), %ecx'),
    (0x20ced, 'movl %ecx, 0x163d25(%rip) # 0x184a18'), (0x20cf3, 'movl 0x258(%rax), %r8d'),
    (0x20cfa, 'movl %r8d, 0x163d1b(%rip) # 0x184a1c'), (0x20d01, 'movl %r14d, 0x258(%rax)'),
    (0x20d08, 'movl %r14d, 0x254(%rax)'), (0x20d11, 'callq 0x25d72'),
]
# FUN_00168501 (.text 0x68501): list key, the plain game call, record +0x28 -> owner +0x10 -> entry +0x08
LOOKUP = [
    (0x68509, 'pushq $0x8'), (0x6850c, 'leaq 0x8703d(%rip), %rcx # 0xef550'), (0x68513, 'cmpq $0xc2c, %rax'),
    (0x6851b, 'cmpl %edi, -0x8(%rax,%rcx)'), (0x68521, 'movl (%rax,%rcx), %ebx'), (0x68524, 'addq $0x1c, %rax'),
    (0x6852a, 'testl %ebx, %ebx'), (0x6852e, 'movl $0x1ed7be0, %eax'), (0x68533, 'callq *%rax'),
    (0x68563, 'movq 0x28(%rax), %rdx'), (0x68589, 'movq 0x10(%rdx), %rsi'), (0x685a7, 'cmpl %ebx, 0x8(%rsi)'),
    (0x685aa, 'cmoveq %rdx, %rax'),
    (0x9f081, 'testl %edi, %edi'), (0x9f083, 'je 0x9f099'), (0x9f089, 'callq 0x68501'),
    (0x9f093, 'movq 0x10(%rax), %rax'),
    # the wrappers: FUN_0015c18a (held weapon) and FUN_0015c598 (player ped and coordinates)
    (0x5c1bf, 'pushq $0x5'), (0x5c1c2, 'movl $0x6d7d7e0, %edi'), (0x5c1ca, 'callq 0x5b9cf'),
    (0x5c5b5, 'movl $0x6c7c1d0, %edi'), (0x5c60a, 'pushq $0x3'), (0x5c60d, 'movl $0x6b5d2e0, %edi'),
]


def elf_path():
    for path in (ev.ELF, ELF_FALLBACK):
        if path.exists():
            return path
    return None


def sections(data):
    """(name, type, flags, vaddr, file offset, size) of every section header: vaddr -> file offset for any."""
    shoff = struct.unpack_from('<Q', data, 0x28)[0]
    shentsize, shnum = struct.unpack_from('<HH', data, 0x3A)
    return [struct.unpack_from('<IIQQQQ', data, shoff + i * shentsize) for i in range(shnum)]


def vaddr_bytes(data, vaddr, n):
    for _name, typ, _flags, addr, off, size in sections(data):
        if typ != 8 and addr <= vaddr and vaddr + n <= addr + size:  # 8 = SHT_NOBITS
            return data[off + vaddr - addr:off + vaddr - addr + n]
    raise AssertionError('v0.6 0x%x is not in a file-backed section' % vaddr)


def cstring(data, vaddr):
    raw = vaddr_bytes(data, vaddr, 256)
    return raw.split(b'\0', 1)[0].decode('latin1')


def joaat(text):
    value = 0
    for byte in text.encode():
        value = (value + byte) & 0xFFFFFFFF
        value = (value + (value << 10)) & 0xFFFFFFFF
        value ^= value >> 6
    value = (value + (value << 3)) & 0xFFFFFFFF
    value ^= value >> 11
    return (value + (value << 15)) & 0xFFFFFFFF


def disassembly(elf, start, stop):
    """{address: instruction} of one aligned range, without the symbol annotations."""
    out = subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', '--start-address=%#x' % start, '--stop-address=%#x' % stop,
                          str(elf)], capture_output=True, text=True, check=True, timeout=120).stdout
    lines = {}
    for match in re.finditer(r'^\s*([0-9a-f]+):\s+(.*)$', out, re.M):
        text = re.sub(r'<[^>]*>', '', match.group(2))
        text = re.sub(r'\s*# imm = \S+$', '', text)  # llvm repeats a 32-bit immediate; the rip targets stay
        lines[int(match.group(1), 16)] = re.sub(r'\s+', ' ', text).strip()
    return lines


class XhairStyle(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        tmp = Path(cls._tmp.name)
        stub = tmp / 'fx_host_stub.o'
        # the shared stub without its fx_native/fx_player: the worker records both itself
        subprocess.run(CC + ['-Dfx_native=fx_record_native', '-Dfx_player=xhair_stub_player', '-c',
                             str(HERE / 'fx_host_stub.c'), '-o', str(stub)], check=True, timeout=60)
        cls.exe = tmp / 'xhair_style'
        subprocess.run(CC + [str(HERE / 'test_xhair_style.c'), str(MODULE), str(SRC / 'tables' / 'weapon_list.c'),
                             str(stub), '-o', str(cls.exe)], check=True, timeout=60)
        cls.run_out = subprocess.run([str(cls.exe)], capture_output=True, text=True, timeout=30)
        cls.table = subprocess.run([str(cls.exe), 'table'], capture_output=True, timeout=30, check=True).stdout
        cls.elf = elf_path()
        cls.data = cls.elf.read_bytes() if cls.elf else None

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def elf_or_skip(self):
        if not self.data:
            self.skipTest('v0.6 menu ELF not on this machine')

    def test_harness_reports_no_failures(self):
        self.assertEqual(self.run_out.returncode, 0, self.run_out.stdout + self.run_out.stderr)
        self.assertIn('failures\t0', self.run_out.stdout)

    def test_style_table_is_the_v0_6_table(self):
        self.elf_or_skip()
        self.assertEqual(hashlib.sha256(self.data).hexdigest(), V06_ELF_SHA256)
        self.assertEqual(len(self.table), 4 * len(STYLE_NAMES))
        self.assertEqual(self.table, vaddr_bytes(self.data, STYLE_TABLE_VADDR, len(self.table)))
        # the list stops after the eleventh word
        self.assertEqual(struct.unpack('<I', vaddr_bytes(self.data, STYLE_TABLE_VADDR + len(self.table), 4))[0], 0)

    def test_every_style_word_is_the_jenkins_hash_of_its_choice(self):
        words = struct.unpack('<%dI' % len(STYLE_NAMES), self.table)
        self.assertEqual(words[0], 0)  # Game
        for word, name, token in zip(words[1:], STYLE_NAMES[1:], STYLE_TOKENS[1:]):
            self.assertEqual(word, joaat(token), name)

    def test_row_choice_is_the_v0_6_choice(self):
        self.elf_or_skip()
        meta = json.loads((ROOT / 'parity' / 'v06' / 'row-metadata.json').read_text())
        row = next(r for r in meta['pages']['46'] if r['label'] == 'Crosshair style')
        self.assertEqual((row['kind_name'], row['min'], row['max']), ('choice', 0, 10))
        self.assertEqual(int(row['value'], 16), STYLE_ROW_VADDR)
        self.assertEqual(int(row['names'], 16), STYLE_NAMES_VADDR)
        self.assertEqual(row['choices'], STYLE_NAMES)
        # the names array of the image: eleven pointers, then a zero
        pointers = struct.unpack('<12Q', vaddr_bytes(self.data, STYLE_NAMES_VADDR, 12 * 8))
        self.assertEqual([cstring(self.data, p) for p in pointers[:11]], STYLE_NAMES)
        self.assertEqual(pointers[11], 0)
        # the row value word is the word the block reads first (.text 0x20b67) and the one the row writes
        self.assertIn('# 0x%x' % STYLE_ROW_VADDR, disassembly(self.elf, 0x20B67, 0x20B6E)[0x20B67])

    def test_every_cited_instruction(self):
        self.elf_or_skip()
        got = disassembly(self.elf, 0x20B67, 0x20D16)
        got.update(disassembly(self.elf, 0x68501, 0x685B5))
        got.update(disassembly(self.elf, 0x9F081, 0x9F0A0))
        got.update(disassembly(self.elf, 0x5C18A, 0x5C1D8))
        got.update(disassembly(self.elf, 0x5C598, 0x5C640))
        for address, text in BLOCK + LOOKUP:
            self.assertEqual(got.get(address), text, 'v0.6 .text %#x' % address)

    def test_log_line_names_the_block(self):
        self.elf_or_skip()
        self.assertEqual(cstring(self.data, 0xE8A12), 'r46w crosshair: weapon %x style %x (was %x / %x)')

    def test_game_addresses_match_the_v0_6_binary(self):
        self.elf_or_skip()
        # tools/v06_evidence.py: the dispatcher form (immediate + 0x400000) of the held-weapon native
        self.assertEqual(ev.check_module(self, MODULE, self.data), 1)
        # the plain game call: `movl $imm, %eax; callq *%rax`, used as is
        self.assertEqual(ev.immediate(self.data, 0x6852E, 'eax'), ASSET_LOOKUP)
        text = MODULE.read_text()
        defines = {name: int(value, 16) for name, value in
                   re.findall(r'#define (\w+) (0x[0-9a-fA-F]+)u\b', text)}
        self.assertEqual(defines, {'H_HELD_WEAPON': HELD_WEAPON, 'A_ASSET_LOOKUP': ASSET_LOOKUP})
        # the v0.6 list the key comes from is the ported kWeaponList: `leaq 0x8703d(%rip), %rcx` at 0x6850c
        # reads .rodata 0xef550, and the loop stops at 8 + 0x6f * 0x1c
        code = ev.elf_bytes(self.data, 0x6850C, 7)
        self.assertEqual(code[:3], b'\x48\x8d\x0d')
        self.assertEqual(0x68513 + struct.unpack_from('<i', code, 3)[0], 0xEF550)
        self.assertEqual(8 + 0x6F * 0x1C, 0xC2C)

    def test_verify_tool_reports_zero_mismatches(self):
        tool = ROOT / 'tools' / 'v06_port.py'
        if not tool.exists() or not self.elf:
            self.skipTest('v0.6 menu-ELF or tools/v06_port.py not checked out')
        out = subprocess.run(['python3', str(tool), '--elf', str(self.elf), '--verify', str(MODULE)],
                             capture_output=True, text=True, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(json.loads(out.stdout)['mismatches'], [])

    def test_scanner_finds_the_native_calls_of_the_cluster(self):
        """tools/v06_port.py --from/--to over the two wrappers. Both call the handling entry 0x5b9cf directly
        (not the 0x5c160 wrapper), so the scanner only sees them since it reads both entry points."""
        tool = ROOT / 'tools' / 'v06_port.py'
        if not tool.exists() or not self.elf:
            self.skipTest('v0.6 menu-ELF or tools/v06_port.py not checked out')
        found = []
        for start, stop in (('0x5c18a', '0x5c1d8'), ('0x5c598', '0x5c645')):
            out = subprocess.run(['python3', str(tool), '--elf', str(self.elf), '--from', start, '--to', stop],
                                 capture_output=True, text=True, timeout=120)
            self.assertEqual(out.returncode, 0, out.stderr)
            for c in json.loads(out.stdout)['calls']:
                found.append((c['call_at'], c['via'], c['game'], c['slots']))
        self.assertEqual(found, [
            ('0x5c1ca', '0x5b9cf', '0x6d7d7e0', 5),  # FUN_0015c18a: held weapon, {ped0, ped1, &hash, 0, 0}
            ('0x5c5cd', '0x5b9cf', '0x6c7c1d0', 0),  # FUN_0015c598: PLAYER_PED_ID
            ('0x5c618', '0x5b9cf', '0x6b5d2e0', 3),  # FUN_0015c598: GET_ENTITY_COORDS {e0, e1, 1}
        ])
        # image offset + the bias the handling adds at .text 0x5ba2d is the handler the module names
        self.assertEqual(0x6D7D7E0 + 0x400000, HELD_WEAPON)
        self.assertEqual(0x6C7C1D0 + 0x400000, 0x707C1D0)  # fx.c NATIVE_PLAYER_PED_ID (fx_player)
        # the bias is code, not a convention: addq $0x400000, %rax right before callq *%rax
        body = disassembly(self.elf, 0x5BA2D, 0x5BA3C)
        self.assertEqual(body[0x5BA2D], 'addq $0x400000, %rax')
        self.assertEqual(body[0x5BA3A], 'callq *%rax')
        self.assertEqual(disassembly(self.elf, 0x5C17B, 0x5C180)[0x5C17B], 'callq 0x5b9cf')

    def test_held_weapon_is_a_registered_native_with_five_slots(self):
        natives = {}
        for line in (ROOT / 'tools' / 'game' / 'native_handlers.tsv').read_text().splitlines()[1:]:
            field = line.split('\t')
            natives[int(field[0], 16)] = (field[1], field[2])
        self.assertEqual(natives[HELD_WEAPON], ('0x465FE2ABC5781BB4', '_0x465FE2ABC5781BB4'))
        shapes = json.loads((ROOT / 'parity' / 'v06' / 'actions' / 'shapes.json').read_text())
        shape = shapes['0x%x' % (HELD_WEAPON - 0x400000)]
        self.assertEqual((shape['shape'], shape['args']), ('native', 5))
        # the lookup is not a native: no handler is registered at the rebased address either
        self.assertNotIn(ASSET_LOOKUP, natives)

    def test_row_points_at_the_ported_words(self):
        text = ROWS.read_text()
        names = re.search(r'kCrosshairStyle\[\] = \{(.*?)\};', text, re.S).group(1)
        self.assertEqual(re.findall(r'"([^"]*)"', names), STYLE_NAMES)
        self.assertEqual(text.count(ROW_LINE), 1)
        lines = text.splitlines()
        at = next(i for i, line in enumerate(lines) if line.strip() == ROW_LINE)
        # no console measurement yet, so the row keeps the honest marker and names what is missing
        self.assertTrue(lines[at - 1].strip().startswith('/* effect: needs '), lines[at - 1])
        self.assertIn('int32_t crosshairStyle;', (SRC / 'weapon_menu.h').read_text())

    def test_module_stays_inside_the_fx_contract(self):
        text = MODULE.read_text()
        code = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
        for banned in ('memcpy', 'memset', 'malloc', 'natives.h', 'offsets.h', 'GAME_', 'float', 'double'):
            self.assertNotIn(banned, code, banned)
        self.assertEqual(sorted(set(re.findall(r'#include "([^"]+)"', code))),
                         ['fx.h', 'weapon_effects.h', 'weapon_menu.h', 'xhair_style.h'])
        # every game-range literal is one of the two defines: nothing is called by a bare number
        defines = {HELD_WEAPON, ASSET_LOOKUP}
        for value in re.findall(r'\b0x[0-9a-fA-F]{7,}\b', code):
            if 0x400000 <= int(value, 16) < 0x10000000:
                self.assertIn(int(value, 16), defines, value)
        self.assertEqual(re.findall(r'fx_native\((\w+), \w+, (\d+),', code), [('H_HELD_WEAPON', '5')])
        self.assertEqual(re.findall(r'fx_call\((\w+), \w+, (\d+)\)', code), [('A_ASSET_LOOKUP', '1')])
        # one native, one plain call, three pointer reads, four word reads, four word writes
        self.assertEqual(len(re.findall(r'\bfx_read64\(', code)), 3)
        self.assertEqual(len(re.findall(r'\bfx_read32\(', code)), 4)
        self.assertEqual(len(re.findall(r'\bfx_write32\(', code)), 4)
        self.assertNotIn('fx_write16(', code)
        self.assertEqual(code.count('fx_player('), 1)

    def test_v0_6_guards_are_spelled_out(self):
        """Three guards of v0.6 have no observable effect with today's tables (held is 0 for "Game", no list
        entry has hash 0). They stay in the source as written, so a later table cannot slip past them."""
        text = MODULE.read_text()
        for literal in ('if (weapon == 0) return 0; /* .text 0x9f081 */',
                        'if (index == XHAIR_STYLE_GAME) return;',
                        'if (key == 0) return 0; /* .text 0x6852a */'):
            self.assertEqual(text.count(literal), 1, literal)

    def test_cross_compile_is_clean(self):
        if not Path(CLANG).exists():
            self.skipTest(CLANG + ' not installed')
        out = subprocess.run(CROSS + ['-c', str(MODULE), '-o', str(Path(self._tmp.name) / 'xhair_style.o')],
                             capture_output=True, text=True, cwd=SRC.parent, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(out.stderr, '')
        # the header on its own, as the integrator's teleport.c will include it
        unit = Path(self._tmp.name) / 'header_unit.c'
        unit.write_text('#include "xhair_style.h"\nvoid (*volatile xhair_tick_probe)(uint32_t) = xhair_style_tick;\n')
        out = subprocess.run(CROSS + ['-c', str(unit), '-o', str(Path(self._tmp.name) / 'header_unit.o')],
                             capture_output=True, text=True, cwd=SRC.parent, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(out.stderr, '')

if __name__ == '__main__':
    unittest.main()
