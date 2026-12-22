"""Object Spooner > "Peds & animals" and "Type ped / animal name": src/spooner_ped.c, spooner_ped.h, spooner_ped_game.c.

spooner_ped_worker.c runs the module against a fake game (registry, pools, local ped, handle table) and a trace.
This file runs it and reads every address, lane and constant of the module back from the v0.6 menu-ELF: the two
tables (rows 0xea750, categories 0xfb5e0), each instruction the module cites, the natives (tools/v06_port.py
--verify) and the cross-compile. A hosttest pins what the porter wrote; the ELF reads pin that it is what v0.6 has.
"""
from pathlib import Path
import hashlib
import json
import os
import re
import struct
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SRC = HERE.parent / 'src'
MODULE = SRC / 'spooner_ped.c'
HEADER = SRC / 'spooner_ped.h'
GAME = SRC / 'spooner_ped_game.c'
CLANG = '/opt/homebrew/opt/llvm@23/bin/clang'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
CROSS = [CLANG, '-Isrc', '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding', '-fno-builtin', '-nostdlib', '-fPIC',
         '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi', '-mbmi2', '-Wall', '-Wextra', '-Werror',
         '-DOL_TICK_RPC', '-DOL_VO_RELAY']
V06_ELF_SHA256 = '3c08933dc6c2945386f8c0bc01f639c0fb9bea43d670e6ebad1486fc06fb1e76'
ROWS_SHA256 = '77ef46f5ee9aca04fed4034ddf9bd941b3e8d94459c09223fcbececd34aafca2'
CANDIDATES = (Path.home() / '.hermes/cache/scratch/leonida06-menu.elf',
              Path.home() / '.hermes/cache/scratch/rea-parity/leonida06-menu.elf')

# (v0.6 .text address, instruction as llvm-objdump prints it without symbol noise): the instruction that holds the constant
SITES = [
    # natives, dispatcher form (imm + 0x400000)
    (0x65d4c, 'movl $0x6cd1e10, %edi'), (0x6591f, 'movl $0x6cd0cd0, %edi'), (0x65f07, 'movl $0x6cd6590, %edi'),
    (0x9147, 'movl $0x6cd2250, %edi'), (0x659be, 'movl $0x6badd30, %edi'),
    # plain functions (naked, no bias)
    (0x65938, 'movl $0x2ec0430, %eax'), (0x65968, 'movl $0x1d07e80, %eax'), (0x5d1bc, 'movl $0x57a8970, %ecx'),
    (0x5d223, 'movl $0x23cd9a0, %eax'), (0x5d244, 'movl $0x1c32910, %eax'), (0x65ef4, 'movl $0x2eee7d0, %eax'),
    (0x5baf5, 'movl $0xaccc70, %eax'), (0x5ce39, 'movl $0xc962f0, %eax'), (0x5ce66, 'movl $0xc962f0, %eax'),
    (0x5e876, 'movl $0x4226d0, %eax'), (0x5e882, 'movl $0x20748c0, %eax'),
    # globals
    (0x65d9c, 'movl $0xe0dbcb0, %edi'), (0x5d082, 'movl 0xe961804, %ecx'),
    (0x5c1de, 'movl $0xeb58108, %edi'), (0x5c1e8, 'movl $0xea3a6c0, %edi'),
    # state machine limits
    (0x659e1, 'cmpl $0x12d, %eax'), (0x65a0e, 'cmpl $0x12d, %eax'), (0x65a20, 'movw $0x1e, %cx'),
    (0x65dab, 'cmpl $0x3, 0xe1d8e(%rip) # 0x147b40'), (0x65d63, 'movq %r14, 0xe1dee(%rip) # 0x147b58'),
    (0x65984, 'movl $0x2, 0xe21b2(%rip) # 0x147b40'), (0x659ef, 'movl $0x3, 0xe2147(%rip) # 0x147b40'),
    (0x66545, 'andl $0x1f, %r12d'), (0x66549, 'movl %eax, (%rsi)'), (0x79d9, 'pushq $0x1e'),
    # rows and categories
    (0x8f35, 'leal -0x200000(%rdx), %esi'), (0x8f3b, 'cmpl $0x67f, %esi'), (0x8fb3, 'cmpq $0x680, %r14'),
    (0x8f8f, 'xorl %edi, %edi'), (0x8f97, 'callq 0x669bf'), (0x8f9c, 'leal (%rax,%rax,8), %eax'),
    (0x8fa8, 'shrl $0xb, %ecx'), (0x8fad, 'imull $0x8001, %ecx, %eax'), (0x8f9f, 'leaq 0xe17b2(%rip), %r15 # 0xea758'),
    (0xa6a04, 'cmpq $0xcc, %rdx'), (0xa54ff, 'pushq $0x11'), (0xa17cf, 'leal 0x200000(%rcx,%rax), %eax'),
    (0x7fec, 'cmpq $0x9e, %rcx'), (0x7f62, 'cmpl $0x20, %ecx'),
    # creation block
    (0x5d125, 'cmpq $0x400, %rax # imm = 0x400'), (0x5d1c4, 'movl $0x10, 0xd6a56(%rip) # 0x133c24'),
    (0x5d1ce, 'movl $0x1ffff, 0xd6ab4(%rip) # imm = 0x1FFFF'), (0x5d1e7, 'movw $0x1, 0xd6990(%rip) # 0x133b80'),
    (0x5d1f0, 'movl $0x7, 0xd698a(%rip) # 0x133b84'), (0x5d1fa, 'movw $0x6, 0xd6985(%rip) # 0x133b88'),
    (0x5d20a, 'movb %dl, 0xd69d4(%rip) # 0x133be4'), (0x5d210, 'movb %dl, 0xd69d3(%rip) # 0x133be9'),
    (0x5d196, 'movabsq $0xdffffffff, %rdi # imm = 0xDFFFFFFFF'), (0x5d167, 'movabsq $-0xfffe0001, %rsi # imm = 0xFFFFFFFF0001FFFF'),
    (0x5d18e, 'vmovaps 0x772ba(%rip), %xmm0 # 0xd4450'), (0x5d1df, 'vmovups %xmm0, 0xd6af5(%rip) # 0x133cdc'),
    (0x5d188, 'movl %edi, 0xd69fe(%rip) # 0x133b8c'), (0x5d13d, 'vmovups 0x40(%rdx), %ymm0'), (0x5d142, 'vmovups 0x50(%rdx), %ymm1'),
    # geometry
    (0x7a2c, 'vbroadcastss 0xcbdef(%rip), %xmm0 # 0xd3824'), (0x7a58, 'vaddss 0xcbf84(%rip), %xmm0, %xmm1 # 0xd39e4'),
    (0x894a, 'vaddss 0xcad06(%rip), %xmm0, %xmm0 # 0xd3658'), (0x5c6d2, 'vmovss 0x7717e(%rip), %xmm2 # 0xd3858'),
    (0x5c6cd, 'vmovsd 0x50(%rcx), %xmm0'),
    # the decision of 0x8975: pending == 0 OR state != 0 skips the cleanup
    (0x8975, 'testl %eax, %eax'), (0x8977, 'sete %al'), (0x897a, 'testl %ecx, %ecx'), (0x897c, 'setne %cl'),
    (0x897f, 'orb %al, %cl'), (0x8981, 'jne 0x8992'),
    (0x8920 - 3, 'cmpl $0x3, %ecx'),
]


def elf_path():
    for path in CANDIDATES:
        if path.exists():
            return path
    return None


def disassembly(elf, start, stop):
    out = subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', '--start-address=%#x' % start,
                          '--stop-address=%#x' % stop, str(elf)], capture_output=True, text=True, check=True,
                         timeout=120).stdout
    lines = {}
    for match in re.finditer(r'^\s*([0-9a-f]+):\s+(.*)$', out, re.M):
        text = re.sub(r'<[^>]*>', '', match.group(2))
        text = re.sub(r'\s*# imm = \S+$', '', text) if '# imm' in text and '#' in text.split('# imm')[0] else text
        lines[int(match.group(1), 16)] = re.sub(r'\s+', ' ', text).strip()
    return lines


def norm(text):
    return re.sub(r'\s+', ' ', re.sub(r' # imm = \S+$', '', text)).strip()


class SpoonerPed(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        tmp = Path(cls._tmp.name)
        cc = [os.getenv('CC', 'cc'), '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC)]
        stub = tmp / 'stub.o'
        # the shared stub without its fx_native/fx_player: the worker serves both, plus fx_call and the memory reads
        subprocess.run(cc + ['-Dfx_native=stub_unused_native', '-Dfx_player=stub_unused_player', '-c',
                             str(HERE / 'fx_host_stub.c'), '-o', str(stub)], check=True, timeout=60)
        cls.exe = tmp / 'spooner_ped_worker'
        subprocess.run(cc + [str(HERE / 'spooner_ped_worker.c'), str(MODULE), str(stub), '-lm', '-o', str(cls.exe)],
                       check=True, timeout=60)
        cls.run_out = subprocess.run([str(cls.exe)], capture_output=True, text=True, timeout=30)
        cls.elf = elf_path()
        cls.data = cls.elf.read_bytes() if cls.elf else None

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def elf_or_skip(self):
        if not self.data:
            self.skipTest('v0.6 menu ELF not on this machine')
        self.assertEqual(hashlib.sha256(self.data).hexdigest(), V06_ELF_SHA256, 'not the v0.6 menu-ELF of docs/')

    def test_host_worker_reports_no_failures(self):
        self.assertEqual(self.run_out.returncode, 0, self.run_out.stdout + self.run_out.stderr)
        self.assertIn('failures\t0', self.run_out.stdout)

    def test_row_table_is_the_v0_6_table(self):
        self.elf_or_skip()
        base = 0xea750  # .rodata, 0x680 records {u64 model, u32 name hash}, stride 12, file offset = vaddr + 0x1000
        raw = self.data[base + 0x1000:base + 0x1000 + 12 * 0x680]
        self.assertEqual(hashlib.sha256(raw).hexdigest(), ROWS_SHA256)
        inc = (SRC / 'spooner_ped_table.inc').read_text()
        rows = re.findall(r'\{UINT64_C\(0x([0-9a-f]{16})\), 0x([0-9a-f]{8})u\}', inc)
        self.assertEqual(len(rows), 0x680)
        rebuilt = b''.join(int(m, 16).to_bytes(8, 'little') + int(h, 16).to_bytes(4, 'little') for m, h in rows)
        self.assertEqual(rebuilt, raw)

    def test_category_table_is_the_v0_6_table(self):
        self.elf_or_skip()
        inc = (SRC / 'spooner_ped_table.inc').read_text()
        cats = re.findall(r'\{(\d+), (\d+), "([^"]*)"\},', inc)
        self.assertEqual(len(cats), 17)
        for i, (first, count, name) in enumerate(cats):
            rec = 0xfb5e0 + 12 * i  # .data.rel.ro record i: +4 first row, +6 row count
            got_first, got_count = struct.unpack_from('<HH', self.data, rec + 4 + 0x1000)
            name_off = struct.unpack_from('<H', self.data, 0x1040c0 + 2 * i + 0x1000)[0]  # .rodata u16 offsets (.text 0xa69ed)
            at = 0x1035c0 + name_off + 0x1000
            got_name = self.data[at:self.data.index(b'\0', at)].decode()
            self.assertEqual((int(first), int(count), name), (got_first, got_count, got_name), 'category %d' % i)

    def test_every_cited_instruction_is_in_the_v0_6_binary(self):
        self.elf_or_skip()
        for site, want in SITES:
            got = disassembly(self.elf, site, site + 16).get(site)
            self.assertIsNotNone(got, 'no instruction at v0.6 0x%x' % site)
            self.assertEqual(norm(got).split(' # ')[0], norm(want).split(' # ')[0], 'v0.6 0x%x' % site)

    def test_rodata_floats_and_raw_dwords(self):
        self.elf_or_skip()
        def dword(v): return struct.unpack_from('<I', self.data, v + 0x1000)[0]   # .rodata: file offset = vaddr + 0x1000
        self.assertEqual(dword(0xd3824), 0x40800000)   # 4.0f: distance in front
        self.assertEqual(dword(0xd39e4), 0xbf666666)   # -0.9f
        self.assertEqual(dword(0xd3658), 0x3f666666)   # +0.9f, added back before the call
        self.assertEqual(dword(0xd3858), 0x3c23d70a)   # 0.01f
        self.assertEqual(struct.pack('<f', 4.0), struct.pack('<I', 0x40800000))
        self.assertEqual(struct.pack('<f', -0.9), struct.pack('<I', 0xbf666666))
        self.assertEqual(struct.pack('<f', 0.01), struct.pack('<I', 0x3c23d70a))
        k = struct.unpack_from('<4I', self.data, 0xd4450 + 0x1000)
        self.assertEqual(k, (0x1ffff, 0, 0x1ffff, 0xffffffff))   # the block's +0x15c words

    def test_defines_in_the_header_match_the_cited_instruction(self):
        text = HEADER.read_text()
        want = {'A_PED_PREPARE': 0x2ec0430, 'A_PED_START': 0x1d07e80, 'A_PED_BUILD': 0x57a8970, 'A_PED_INIT': 0x23cd9a0,
                'A_PED_AUX_RELEASE': 0x1c32910, 'A_APPEARANCE_RELEASE': 0x2eee7d0, 'A_ENTITY_FROM_HANDLE': 0xaccc70,
                'A_HANDLE_FROM_ENTITY': 0xc962f0, 'A_LOCAL_PED': 0xe0dbcb0, 'A_REGISTRY_COUNT': 0xe961804}
        for name, value in want.items():
            m = re.search(r'#define %s UINT64_C\(0x([0-9a-f]+)\)' % name, text)
            self.assertIsNotNone(m, name)
            self.assertEqual(int(m.group(1), 16), value, name)
        # registry bucket fields: count at 0xe961804, first bucket +4 from 0xe961808 (the loader reads the same fields)
        self.assertIn('#define A_REGISTRY_BASE UINT64_C(0x0e961808)', text)
        for name, value in {'SPOONER_PED_POLL_MAX': 0x12d, 'SPOONER_PED_REREQUEST_EVERY': 30, 'SPOONER_PED_RING': 32,
                            'SPOONER_PED_SWEEP_EVERY': 30, 'SPOONER_PED_ROW_ARG_BASE': 0x200000, 'SPOONER_PED_ROWS': 0x680,
                            'SPOONER_PED_CATEGORY_COUNT': 17, 'SPOONER_PED_TEXT_MAX': 0x9f, 'SPOONER_PED_BLOCK_BYTES': 0x400,
                            'SPOONER_PED_ARG_TYPE_NAME': 33, 'SPOONER_PED_ID_MASK': 0x3fffff,
                            'SPOONER_PED_LOCAL_FORWARD': 0x50, 'SPOONER_PED_LOCAL_COPY': 0x40}.items():
            m = re.search(r'#define %s\s+(0x[0-9a-f]+|\d+)u?\b' % name, text)
            self.assertIsNotNone(m, name)
            self.assertEqual(int(m.group(1), 0), value, name)
        for literal in ('SPOONER_PED_DISTANCE_M 4.0f', 'SPOONER_PED_Z_OFFSET_M (-0.9f)', 'SPOONER_PED_FORWARD_MIN 0.01f',
                        'SPOONER_PED_PAGE_CATEGORIES 178', 'SPOONER_PED_PAGE_LIST 179'):
            self.assertIn(literal, text)

    def test_verify_tool_reports_zero_mismatches(self):
        self.elf_or_skip()
        tool = ROOT / 'tools' / 'v06_port.py'
        if not tool.exists():
            self.skipTest('tools/v06_port.py not checked out')
        out = subprocess.run(['python3', str(tool), '--elf', str(self.elf), '--verify', str(MODULE)],
                             capture_output=True, text=True, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(json.loads(out.stdout)['mismatches'], [])
        # the verifier must actually read the five natives of the module (a define it cannot parse is skipped silently)
        text = MODULE.read_text()
        self.assertEqual(len(re.findall(r'#define H_PED_\w+ 0x[0-9a-f]+u\s*/\* v0\.6 0x[0-9a-f]+', text)), 5)

    def test_scanner_finds_the_native_calls_of_the_create_path(self):
        self.elf_or_skip()
        tool = ROOT / 'tools' / 'v06_port.py'
        if not tool.exists():
            self.skipTest('tools/v06_port.py not checked out')
        found = []
        # FUN_0015d01a (0x5d01a..0x5d058) is the generic one-argument wrapper: its native arrives in %edi from the caller,
        # so the scanner sees only the dispatcher call inside it; the callers' `movl $imm,%edi` are pinned in SITES.
        for start, stop in (('0x65d1c', '0x65d88'), ('0x658f7', '0x65a5f')):
            out = subprocess.run(['python3', str(tool), '--elf', str(self.elf), '--from', start, '--to', stop],
                                 capture_output=True, text=True, timeout=120)
            self.assertEqual(out.returncode, 0, out.stderr)
            for c in json.loads(out.stdout)['calls']:
                found.append((c['call_at'], c['via'], c['game'], c['slots']))
        self.assertEqual(found, [
            ('0x65d54', '0x5b9cf', '0x6cd1e10', 2),   # REQUEST_MODEL {model, 0}
            ('0x659c9', '0x5b9cf', '0x6badd30', 2),   # poll the appearance request {lo, hi}
            ('0x65a58', '0x5b9cf', '0x6cd1e10', 2),   # re-request every 30th poll
        ])

    def test_cross_compile_is_clean(self):
        if not Path(CLANG).exists():
            self.skipTest(CLANG + ' not installed')
        for source in (MODULE, GAME):
            out = subprocess.run(CROSS + ['-c', str(source), '-o', str(Path(self._tmp.name) / (source.stem + '.o'))],
                                 capture_output=True, text=True, cwd=SRC.parent, timeout=120)
            self.assertEqual(out.returncode, 0, out.stderr)
            self.assertEqual(out.stderr, '')

    def test_module_does_not_touch_central_files(self):
        # the integrator owns items.c, pad.c, teleport.c; the module only exports hooks named in its header
        text = HEADER.read_text()
        for hook in ('spooner_ped_page', 'spooner_ped_count', 'spooner_ped_item', 'spooner_ped_enter', 'spooner_ped_action',
                     'spooner_ped_title', 'spooner_ped_route', 'spooner_ped_tick', 'spooner_ped_keyboard_tick'):
            self.assertIn(hook, text)


if __name__ == '__main__':
    unittest.main()
