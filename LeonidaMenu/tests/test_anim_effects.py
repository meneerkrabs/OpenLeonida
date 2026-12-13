"""Animation effects: host run against the fx stub, the recovered preset table, and the v0.6 evidence itself.

The C harness (test_anim_effects.c) asserts the exact native slots and the 0x98 parameter block bytes.
The evidence tests below read the v0.6 decompilation, disassembly and binaries and check that every snippet the
implementation cites is really there; they skip when those artifacts are not on this machine.
"""
import json
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parents[1]
SCRATCH = Path.home() / '.hermes/cache/scratch/rea-parity'
FUNCTIONS = SCRATCH / 'v06-decomp/functions'
DISASM = SCRATCH / 'v06-disasm.txt'
MENU = SCRATCH / 'leonida06-menu.elf'
LOADER = Path.home() / '.local/share/gta6-ship/dl/LeonidaMenu_v0.6/LeonidaMenu_v0.6/LeonidaLoader_v0.6.elf'
QUICK_JSON = REPO / 'parity/v06/quick-anims.json'
TOOL = REPO / 'tools/v06_quick_anims.py'
MODULE = ('anim_effects.c', 'anim_effects.h', 'anim_clips.c', 'anim_clips.h', 'anim_clips_game.c',
          'tables/menu_anim_presets.c')


def squash(text):
    return re.sub(r'\s+', ' ', text)


class AnimEffectsHost(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        exe = Path(cls.tmp.name) / 'anim-effects'
        subprocess.run(['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-I', str(SRC),
                        str(HERE / 'test_anim_effects.c'), str(HERE / 'fx_host_stub.c'), str(SRC / 'anim_effects.c'),
                        str(SRC / 'anim_clips.c'), str(SRC / 'tables/menu_anim_presets.c'), '-o', str(exe)],
                       check=True, timeout=60)
        cls.run_result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_state_machine_slots_and_block_bytes(self):
        self.assertEqual(self.run_result.returncode, 0, self.run_result.stdout[-2000:] + self.run_result.stderr[-2000:])
        self.assertEqual(self.run_result.stdout.splitlines()[-1], 'anim effects ok')

    def test_compiled_table_equals_the_recovered_json(self):
        doc = json.loads(QUICK_JSON.read_text())
        want = [f'preset|{p["group"]}|{p["row"]}|{p["v06_index"]}|{p["dict_hash"]}|{p["label"]}|{p["dict"]}'
                for p in doc['presets']]
        got = [line for line in self.run_result.stdout.splitlines() if line.startswith('preset|')]
        self.assertEqual(len(got), 67)
        self.assertEqual(got, want)
        self.assertEqual([g['rows'] for g in doc['groups']], [16, 12, 16, 9, 14])
        self.assertEqual([g['v06_arg'] for g in doc['groups']], [1048576, 1048577, 1048578, 1048579, 1048580])

    def test_table_order_is_the_quick_browser_order(self):
        """Row n of open page 54..58 must be preset n of that group: same labels, same order."""
        inc = (SRC / 'tables/menu_animation_quick.inc').read_text()
        blocks = re.findall(r'const MenuItem kQuick\w+\[\d+\] = \{(.*?)\n\};', inc, re.S)
        self.assertEqual(len(blocks), 5)
        doc = json.loads(QUICK_JSON.read_text())
        for group, block in enumerate(blocks):
            labels = re.findall(r'\.label = "([^"]*)"', block)
            self.assertEqual(labels, [p['label'] for p in doc['presets'] if p['group'] == group])

    def test_module_is_freestanding_and_goes_through_fx(self):
        for name in ('anim_effects.c', 'anim_clips.c', 'anim_clips_game.c', 'tables/menu_anim_presets.c'):
            text = (SRC / name).read_text()
            code = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
            self.assertEqual(re.findall(r'\b(?:memcpy|memset|memcmp|strlen|strcmp|__builtin_\w+)\b', code), [], name)
            self.assertEqual(re.findall(r'#include <(?!stdint\.h)[^>]+>', code), [], name)
        effects = re.sub(r'/\*.*?\*/', '', (SRC / 'anim_effects.c').read_text(), flags=re.S)
        self.assertEqual(re.findall(r'0x0?[67][0-9a-fA-F]{6}\b', effects), [], 'handlers belong in anim_effects.h')
        self.assertNotIn('natives.h', effects)
        self.assertNotIn('offsets.h', effects)

    def test_handlers_are_the_named_tsv_natives(self):
        header = (SRC / 'anim_effects.h').read_text()
        tsv = {}
        for line in (REPO / 'tools/game/native_handlers.tsv').read_text().splitlines():
            parts = line.split('\t')
            if len(parts) >= 4 and parts[0].startswith('0x'):
                tsv[parts[2]] = (int(parts[0], 16), parts[3])
        want = {'REQUEST_DICT': 'REQUEST_ANIM_DICT', 'DICT_LOADED': 'HAS_ANIM_DICT_LOADED',
                'DICT_EXISTS': '_DOES_ANIM_DICT_EXIST', 'REMOVE_DICT': 'REMOVE_ANIM_DICT',
                'TASK_PLAY': 'TASK_PLAY_ANIM', 'STOP_TASK': 'STOP_ANIM_TASK', 'IS_PLAYING': 'IS_ENTITY_PLAYING_ANIM',
                'PED_VEHICLE': 'GET_VEHICLE_PED_IS_IN'}
        for short, name in want.items():
            found = re.findall(rf'#define ANIM_NATIVE_{short} (0x[0-9a-f]+)u', header)
            self.assertEqual([int(value, 16) for value in found], [tsv[name][0]], name)
        self.assertEqual(tsv['TASK_PLAY_ANIM'][1], 'Entity ped, Any params')
        shapes = json.loads((REPO / 'parity/v06/actions/shapes.json').read_text())
        slots = {'REQUEST_ANIM_DICT': 1, 'HAS_ANIM_DICT_LOADED': 1, '_DOES_ANIM_DICT_EXIST': 1, 'REMOVE_ANIM_DICT': 1,
                 'TASK_PLAY_ANIM': 3, 'STOP_ANIM_TASK': 5, 'IS_ENTITY_PLAYING_ANIM': 5}
        for name, count in slots.items():
            shape = shapes[f'0x{tsv[name][0] - 0x400000:x}']
            self.assertEqual((shape['shape'], shape['args']), ('native', count), name)


@unittest.skipUnless(FUNCTIONS.is_dir() and DISASM.is_file() and MENU.is_file(), 'v0.6 analysis artifacts not present')
class AnimEvidence(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.instructions = {}
        for match in re.finditer(r'^\s*([0-9a-f]+):\t[^\t\n]*\t([^\n]+)', DISASM.read_text(), re.M):
            cls.instructions[int(match[1], 16)] = squash(match[2])
        cls.menu = MENU.read_bytes()

    def function(self, vaddr):
        return squash((FUNCTIONS / f'0x{vaddr + 0x100000:x}.c').read_text())

    def assertInsn(self, address, *tokens):
        text = self.instructions.get(address, '')
        for token in tokens:
            self.assertIn(token, text, f'{address:#x}: {text!r}')

    def test_block_layout_in_fun_0016af9d(self):
        body = self.function(0x6af9d)
        for quote in ('for (lVar1 = 0; lVar1 != 0x98; lVar1 = lVar1 + 1) { (&DAT_00251858)[lVar1] = 0; }',
                      '_DAT_0025186c = vmovlps_avx(auVar2);', '_DAT_00251878 = vmovlps_avx(auVar3);',
                      '_DAT_002518a8 = 0x3e800000;', '_DAT_00251880 = 0xffffffff;', '_DAT_00251860 = param_2;',
                      '_DAT_00251864 = param_3;', '_DAT_00251890 = param_4;', 'local_18 = &DAT_00251858;',
                      'local_28 = *param_1;', 'uStack_20 = param_1[1];',
                      'FUN_0015b9cf(0x6d3e140,&local_28,3,local_48);'):
            self.assertIn(quote, body)
        # offsets relative to the block base 0x251858 are the ANIM_BLOCK_* constants
        header = (SRC / 'anim_effects.h').read_text()
        offsets = {name: int(value, 16) for name, value in re.findall(r'#define ANIM_BLOCK_(\w+) (0x[0-9a-f]+)', header)}
        self.assertEqual(offsets, {'SIZE': 0x98, 'DICT': 0x251860 - 0x251858, 'CLIP': 0x251864 - 0x251858,
                                   'ONE_A': 0x25186c - 0x251858, 'ONE_B': 0x251870 - 0x251858,
                                   'BLEND_A': 0x251878 - 0x251858, 'BLEND_B': 0x25187c - 0x251858,
                                   'MINUS1': 0x251880 - 0x251858, 'LOOP': 0x251890 - 0x251858,
                                   'BLEND_C': 0x2518a8 - 0x251858})

    def test_block_layout_in_fun_0018f068_agrees(self):
        body = self.function(0x8f068)
        for quote in ('(&DAT_0026c9e8)[lVar1] = 0;', '_DAT_0026c9f0 = _DAT_00269320;', '_DAT_0026c9fc = vmovlps_avx(auVar2);',
                      '_DAT_0026ca08 = vmovlps_avx(auVar3);', '_DAT_0026ca38 = 0x3e800000;', '_DAT_0026ca10 = 0xffffffff;',
                      'FUN_0015b9cf(0x6d3e140,&local_48,3,local_28);'):
            self.assertIn(quote, body)
        self.assertEqual((0x26c9f0 - 0x26c9e8, 0x26c9fc - 0x26c9e8, 0x26ca08 - 0x26c9e8, 0x26ca10 - 0x26c9e8,
                          0x26ca38 - 0x26c9e8), (0x08, 0x14, 0x20, 0x28, 0x50))

    def test_block_constants_are_one_and_a_quarter(self):
        at = lambda vaddr: self.menu[vaddr + 0x1000:vaddr + 0x1004]
        self.assertEqual(at(0xd3650), bytes.fromhex('0000803f'))  # DAT_001d3650
        self.assertEqual(at(0xd3744), bytes.fromhex('0000803e'))  # DAT_001d3744
        self.assertEqual(at(0xd49c4), bytes.fromhex('0000803e'))  # menu tick, blend "Off"
        self.assertEqual(struct.unpack('<f', at(0xd3650))[0], 1.0)
        self.assertEqual(struct.unpack('<f', at(0xd3744))[0], 0.25)
        self.assertEqual(struct.unpack_from('<i', self.menu, 0x11945c + 0x1000)[0], 15)  # Radius (m) default

    def test_menu_tick_builds_the_same_block_and_passes_three_slots(self):
        self.assertInsn(0x1e28a, 'lea', 'r13', '160620')
        self.assertInsn(0x1e355, 'cmp', 'rsi,0x98')
        self.assertInsn(0x1e35e, 'BYTE PTR [rsi+r13*1],0x0')
        self.assertInsn(0x1e368, 'vbroadcastss', 'd3650')
        self.assertInsn(0x1e379, 'ecx', '160628')
        self.assertInsn(0x1e37f, 'edx', '16062c')
        self.assertInsn(0x1e385, 'vmovlps', '160634')
        self.assertInsn(0x1e39d, 'd49c0')
        self.assertInsn(0x1e3a7, 'vmovd', 'xmm1', '[rsi+rdx*4]')
        self.assertInsn(0x1e446, 'xmm1', '160640')
        self.assertInsn(0x1e44e, 'xmm0', '160644')
        self.assertInsn(0x1e456, 'xmm0', '160670')
        self.assertInsn(0x1e468, 'adc', 'edx,0xffffffff')
        self.assertInsn(0x1e46b, 'edx', '160648')
        self.assertInsn(0x1e475, 'setne', 'dl')
        self.assertInsn(0x1e478, 'QWORD PTR', 'rdx', '160658')
        self.assertInsn(0x1e3d3, '151bb4')  # the Loop toggle copy that feeds +0x38
        self.assertInsn(0x1e6a3, 'edi,0x6d3e140')
        self.assertInsn(0x1e6b9, 'QWORD PTR [rsp+0xd0],r13')
        self.assertInsn(0x1e6c1, 'push', '0x3')
        self.assertInsn(0x1e6cc, 'call', '5b9cf')
        self.assertEqual((0x160628 - 0x160620, 0x16062c - 0x160620, 0x160634 - 0x160620, 0x160640 - 0x160620,
                          0x160644 - 0x160620, 0x160648 - 0x160620, 0x160658 - 0x160620, 0x160670 - 0x160620),
                         (0x08, 0x0c, 0x14, 0x20, 0x24, 0x28, 0x38, 0x50))

    def test_debug_word_is_only_read_by_the_menu(self):
        """The alternate branches of the block builder hang off the dword at 0x11a4f8 (.bss, zero at start)."""
        refs = [text for text in self.instructions.values() if '# 11a4f8 ' in text]
        self.assertEqual(len(refs), 2)
        self.assertTrue(all(text.startswith('lea') for text in refs))
        begin, end = 0x1e283, 0x1e89d  # the play loop: r14 holds 0x11a4f8 from 0x1e283 until the loop exit
        uses = [text for address, text in self.instructions.items() if begin <= address < end and '[r14]' in text]
        self.assertTrue(uses)
        for text in uses:
            self.assertRegex(text, r'^(test|bt|bextr|mov +e[a-d]x,|mov +r8d,)', text)
        self.assertGreaterEqual(0x11a4f8, 0x11a340)  # .bss starts at 0x11a340 (readelf)

    def test_dictionary_and_clip_are_hashes(self):
        self.assertInsn(0x21975, 'call', '669bf')
        self.assertInsn(0x21989, 'imul', 'ebx,ecx,0x8001')
        self.assertInsn(0x219a2, 'imul', 'esi,ecx,0x8001')
        self.assertInsn(0x219af, 'call', '71805')
        self.assertInsn(0x669c8, 'lea', 'edx,[rcx-0x41]')
        self.assertInsn(0x669ce, 'cmp', 'dl,0x1a')
        self.assertInsn(0x669d9, 'imul', 'ecx,edi,0x401')
        self.assertInsn(0x669e1, 'shr', 'eax,0x6')
        body = self.function(0x71949)
        for quote in ('iVar2 = FUN_0015d01a(0x6cd1830,param_1);', 'FUN_0015d01a(0x6cd12e0,uVar5);', 'DAT_00251b40 = 1;'):
            self.assertIn(quote, body)
        wrapper = self.function(0x5d01a)
        self.assertIn('FUN_0015b9cf(param_1,&local_28,2,local_48);', wrapper)
        self.assertIn('return (byte)local_48[0] & 1;', wrapper)
        self.assertIn('(*(code *)(param_1 + 0x400000))(&local_50);', self.function(0x5b9cf))

    def test_bounded_wait_and_default_clip(self):
        self.assertInsn(0x1e913, 'edi,0x6cd1940')
        self.assertInsn(0x1eac5, 'cmp', 'eax,0x12c')
        self.assertInsn(0x1eb93, 'call', '72ea3')
        self.assertInsn(0x72f15, 'esi,0x44e21c90')
        body = self.function(0x72ea3)
        for quote in ('iVar2 = FUN_00175470(lVar3,0x44e21c90);', 'iVar5 = 0x44e21c90;', '*param_2 = iVar5;',
                      'iVar1 = FUN_00175470(lVar3,iVar5);'):
            self.assertIn(quote, body)
        for address, operand in ((0x72a60, '0xea3df00'), (0x72a70, '0xea3df08'), (0x72ac2, '0xeab7a18'),
                                 (0x72acf, '0xeab7a10'), (0x72b03, '0xeab7a00'), (0x72b5d, '0xeab79e0'),
                                 (0x72b6c, '0xeab79cc'), (0x72b8a, '0xeab79c0'), (0x72bc5, '0xeab79c8')):
            self.assertInsn(address, 'ds:' + operand)
            self.assertIn(f'UINT64_C(0x0{operand[2:]})', (SRC / 'anim_clips_game.c').read_text())
        self.assertInsn(0x72bee, 'QWORD PTR [rdi+0x48]')
        self.assertInsn(0x72bfc, 'DWORD PTR [rdi+0x50]')
        self.assertInsn(0x72c70, 'QWORD PTR [r9+0x10]')
        self.assertInsn(0x72b44, 'imul', 'r10d,edx,0xc')

    def test_stop_and_is_playing_layouts(self):
        stop = self.function(0x8d711)
        for quote in ('local_48 = vpmovzxdq_avx(auVar1);', 'local_58 = DAT_00269310;', 'local_38 = 0x3e800000;',
                      'FUN_0015b9cf(0x6d1d1c0,&local_58,5,local_28);'):
            self.assertIn(quote, stop)
        playing = self.function(0x6b5be)
        for quote in ('local_28 = (ulong)uVar1;', 'local_20 = (ulong)*puVar2;', 'local_18 = 1;',
                      'FUN_0015b9cf(0x6b63630,local_38,5,local_58);', 'uVar1 = (byte)local_58[0] & 1;'):
            self.assertIn(quote, playing)
        self.assertIn('FUN_0015d01a(0x6cd0d30,DAT_00251b80);', self.function(0x6ba65))
        self.assertIn('FUN_0015b9cf(0x6aeeb50,&local_d8,3,local_b8);', self.function(0x72f7e))

    def test_quick_rows_dispatch_on_the_embedded_table(self):
        self.assertInsn(0x1cd8a, 'lea', 'eax,[r15-0x10]')
        self.assertInsn(0x1cd8e, 'cmp', 'eax,0x42')
        self.assertInsn(0x1cd9b, 'lea', 'bda30')
        self.assertInsn(0x1cda2, 'xor', 'esi,esi')
        self.assertInsn(0x1cda6, 'edi,DWORD PTR [r15+rax*1-0x100]')
        self.assertInsn(0x1cdae, 'call', '71805')

    @unittest.skipUnless(LOADER.is_file(), 'v0.6 loader not present')
    def test_generator_reproduces_the_committed_json_from_the_binaries(self):
        run = subprocess.run([sys.executable, '-B', str(TOOL), '--check'], capture_output=True, text=True, timeout=120)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        with tempfile.TemporaryDirectory() as tmp:
            out, table = Path(tmp) / 'q.json', Path(tmp) / 't.c'
            subprocess.run([sys.executable, '-B', str(TOOL), '--out', str(out), '--emit-c', str(table)], check=True,
                           capture_output=True, timeout=120)
            self.assertEqual(table.read_text(), (SRC / 'tables/menu_anim_presets.c').read_text())


if __name__ == '__main__':
    unittest.main()
