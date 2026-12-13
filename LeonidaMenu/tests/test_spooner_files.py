"""Object Spooner > Saved maps (XML) / Saved vehicles (XML): evidence, behaviour and gates of src/spooner_files.c.

Evidence: every v0.6 address the module cites is read back from the menu ELF (root rows, kind codes, the row
builder, the count formula, the request token, the dispatcher, the save path, the entry writer, the natives, the
strings) and the XML text is pinned to the v0.6 loader's own format strings and limits. Behaviour: the module with
map_loader.c, spooner_spawn.c and osk.c runs against a scripted game (spooner_files_stub.c) and a file service over
a temporary folder (fs_client_stub.c); the saved file is parsed back and spawned through map_loader.c.
Gates: tools/v06_port.py --verify gives 0 mismatches and the PS5 cross-compile is clean."""
import ctypes as C
import json
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parents[1]
sys.path.insert(0, str(HERE))
import v06_evidence as ev  # noqa: E402

ELF = ev.ELF
LOADER = pathlib.Path.home() / '.local/share/gta6-ship/dl/LeonidaMenu_v0.6/LeonidaMenu_v0.6/LeonidaLoader_v0.6.elf'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
CLANG = '/opt/homebrew/opt/llvm@23/bin/clang'
MODULE = SRC / 'spooner_files.c'
PAGE_MAPS, PAGE_VEHICLES = 190, 191
DIR_MAPS = '/data/leonida/xml/spooner/maps'
DIR_VEHICLES = '/data/leonida/xml/spooner/vehicles'
ACTION = 0x43
SAVE_MAPS, RELOAD_MAPS, SAVE_VEHICLES, RELOAD_VEHICLES = 65, 64, 81, 80
MODEL_A = 0x6C0DA6B3A572B265   # an object model that is not in kVeh
MODEL_B = 0x170B8D42F4F788A6   # prefab_am_int_pilot_chair_01: not in kVeh either


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def fmt(v):
    """What printf("%.4f") prints for the float the module holds."""
    return '%.4f' % f32(v)


def esc(s):
    return s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')


def veh_rows():
    """kVeh as this tree decodes it: {u_00, u_04, hash, u_0c, text_offset}."""
    text = (SRC / 'tables/decoded.c').read_text()
    i = text.index('kVeh[327]')
    body = text[text.index('{', i) + 1:text.index('\n};', i)]
    rows = [[int(w, 16) for w in re.findall(r'0x([0-9a-f]+)u', r)] for r in re.findall(r'\{[^{}]*\}', body)]
    assert len(rows) == 327
    return rows


VEHICLE_MODEL = veh_rows()[0][0] | veh_rows()[0][1] << 32   # 0x9132b1fa6b156c7c: the first row of kVeh


# ---------------------------------------------------------------- the menu ELF -----------------------------------------------
def u64(data, va):
    return struct.unpack('<Q', ev.elf_bytes(data, va, 8))[0]


def i32(data, va):
    return struct.unpack('<i', ev.elf_bytes(data, va, 4))[0]


def cstr(data, va, limit=4096):
    out = bytearray()
    for i in range(limit):
        b = ev.elf_bytes(data, va + i, 1)[0]
        if not b:
            break
        out.append(b)
    return out.decode('latin-1')


def menu_row(data, va):
    """A v0.6 menu row of 0x40 bytes."""
    b = ev.elf_bytes(data, va, 0x40)
    names_at = struct.unpack_from('<Q', b, 0x28)[0]
    lo, hi = struct.unpack_from('<ii', b, 0x18)
    names = []
    if 0xbccf0 <= names_at < 0x118000:      # only the choice row carries names: one per value, no end marker
        names = [cstr(data, u64(data, names_at + 8 * i)) for i in range(max(0, hi - lo + 1))]
    label_at = struct.unpack_from('<Q', b, 8)[0]
    return {'type': b[0], 'page': b[1], 'action': b[2], 'flags': b[3], 'arg': struct.unpack_from('<i', b, 4)[0],
            'label': cstr(data, label_at) if label_at else None, 'min': struct.unpack_from('<i', b, 0x18)[0],
            'max': struct.unpack_from('<i', b, 0x1c)[0], 'names': names, 'hash': struct.unpack_from('<I', b, 0x38)[0]}


_ins_cache = {}


def ins(site, elf=ELF):
    """The instruction text at an address (each pinned address is an instruction start)."""
    key = (str(elf), site)
    if key not in _ins_cache:
        out = subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', '--start-address=%d' % site,
                              '--stop-address=%d' % (site + 12), str(elf)], capture_output=True, text=True,
                             check=True).stdout
        m = re.search(r'\s+([0-9a-f]+):\s+(.*)', out)
        _ins_cache[key] = re.sub(r'\s+', ' ', m.group(2).strip()) if m else '<no instruction>'
    return _ins_cache[key]


def rip(site, elf=ELF):
    """The absolute address of the rip-relative operand at an address."""
    m = re.search(r'# 0x([0-9a-f]+)', ins(site, elf))
    return int(m.group(1), 16) if m else None


def pins(*pairs):
    for site, needle in pairs:
        line = ins(site)
        if needle not in line:
            raise AssertionError('v0.6 .text 0x%x is %r, expected %r' % (site, line, needle))


def pins_rip(*pairs):
    for site, target in pairs:
        got = rip(site)
        if got != target:
            raise AssertionError('v0.6 .text 0x%x reads 0x%x, expected 0x%x (%r)' % (site, got or 0, target, ins(site)))


# ---------------------------------------------------------------- the loader ELF ---------------------------------------------
class Loader:
    """The v0.6 loader: segments, symbols and pointer relocations (the helper that writes these files in v0.6)."""

    def __init__(self):
        self.data = LOADER.read_bytes()
        d = self.data
        phoff = struct.unpack_from('<Q', d, 0x20)[0]
        phentsize, phnum = struct.unpack_from('<HH', d, 0x36)
        self.segs = []
        for i in range(phnum):
            p_type, _flags, p_offset, p_vaddr, _paddr, p_filesz, p_memsz, _align = struct.unpack_from('<IIQQQQQQ', d, phoff + i * phentsize)
            if p_type == 1:
                self.segs.append((p_vaddr, p_offset, p_filesz, p_memsz))
        shoff = struct.unpack_from('<Q', d, 0x28)[0]
        shentsize, shnum, _ = struct.unpack_from('<HHH', d, 0x3a)
        sections = [struct.unpack_from('<IIQQQQIIQQ', d, shoff + i * shentsize) for i in range(shnum)]
        self.symbols = {}   # address -> names
        self.rela = {}
        for name, typ, _flags, _addr, off, size, link, _info, _align, entsize in sections:
            if typ == 2:  # SYMTAB
                stroff = sections[link][4]
                for k in range(size // entsize):
                    st_name, st_info, _other, _shndx, st_value, _size = struct.unpack_from('<IBBHQQ', d, off + k * entsize)
                    if st_value:
                        self.symbols.setdefault(st_value, []).append(self.text_at(stroff + st_name))
            if typ == 4:  # RELA
                for k in range(size // 24):
                    r_offset, r_info, r_addend = struct.unpack_from('<QQq', d, off + k * 24)
                    if r_info & 0xffffffff == 8:  # R_X86_64_RELATIVE
                        self.rela[r_offset] = r_addend

    def raw(self, va, n):
        for vaddr, offset, filesz, memsz in self.segs:
            if vaddr <= va < vaddr + memsz:
                at = offset + (va - vaddr)
                return self.data[at:at + n] if at + n <= offset + filesz else b''
        return b''

    def text_at(self, off):
        end = self.data.index(b'\x00', off)
        return self.data[off:end].decode('latin-1')

    def cstr(self, va):
        out = bytearray()
        for i in range(4096):
            b = self.raw(va + i, 1)
            if not b or b == b'\x00':
                break
            out += b
        return out.decode('latin-1')

    def ptr(self, va):
        """A pointer word: the relocation addend when the image has one, otherwise the stored word."""
        word = struct.unpack('<Q', self.raw(va, 8))[0] if self.raw(va, 8) else 0
        return self.rela.get(va, word)


# ---------------------------------------------------------------- the shared library ----------------------------------------
HOOK = C.CFUNCTYPE(C.c_void_p, C.c_uint64)   # spooner_files_set_name_hook: model hash -> name (a kept buffer's address)


class MenuItem(C.Structure):
    _fields_ = [('type', C.c_uint8), ('page', C.c_uint8), ('action', C.c_uint8), ('flags', C.c_uint8),
                ('arg', C.c_int32), ('label', C.c_char_p), ('value', C.POINTER(C.c_int32)),
                ('min', C.c_int32), ('max', C.c_int32), ('step', C.c_int32), ('reserved_24', C.c_uint32),
                ('names', C.POINTER(C.c_char_p)), ('text', C.c_char_p)]


def build(tmp):
    rows = veh_rows()
    (tmp / 'kveh.inc').write_text(',\n'.join('\t{%s}' % ', '.join('0x%08xu' % w for w in r) for r in rows))
    (tmp / 'kveh_stub.c').write_text('#include "tables.h"\nconst VehicleRow kVeh[327] = {\n#include "kveh.inc"\n};\n')
    lib = tmp / 'spooner_files.so'
    cmd = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I', str(SRC), '-shared', '-fPIC',
           str(SRC / 'spooner_files.c'), str(SRC / 'map_xml.c'), str(SRC / 'map_loader.c'), str(SRC / 'spooner_spawn.c'),
           str(SRC / 'osk.c'), str(HERE / 'fs_client_stub.c'), str(HERE / 'spooner_files_stub.c'),
           str(tmp / 'kveh_stub.c'), '-o', str(lib), '-lm']
    subprocess.run(cmd, check=True, capture_output=True, text=True)
    return lib


def load(lib):
    m = C.CDLL(str(lib))
    for f in (m.sf_status, m.sf_title, m.spooner_files_title, m.spooner_files_status):
        f.restype = C.c_char_p
    for f in (m.sf_script_pos, m.sf_script_rot, m.sf_pos):
        f.argtypes = [C.c_float] * 3
    m.sf_object.argtypes = [C.c_uint64] * 5
    m.sf_object_broken.argtypes = [C.c_uint64] * 3
    m.sf_car.argtypes = [C.c_uint64] * 5
    m.sf_script_car.argtypes = [C.c_uint64] * 2
    m.sf_osk_answer.argtypes = [C.c_int, C.c_char_p]
    m.sf_created_model.restype = C.c_uint64
    m.sf_created_pos.restype = C.c_float
    m.sf_call_arg.restype = C.c_uint64
    m.sf_call_handler.restype = C.c_uint64
    m.spooner_files_token.restype = C.c_uint32
    m.spooner_files_build_model.restype = C.c_uint64
    return m


def row(m, page, index):
    item, buf = MenuItem(), C.create_string_buffer(256)
    got = m.spooner_files_item(page, index, C.byref(item), buf)
    names = []
    if item.names:
        i = 0
        while True:
            p = item.names[i]
            if not p:
                break
            names.append(p.decode())
            i += 1
    return got, item.type, item.action, item.arg, (item.label or b'').decode(), (item.text or b'').decode(), \
        names, item.min, item.max


def v06_map(name, author, ref, entries):
    """The map text as the v0.6 loader's format strings spell it: entries are (model, hash name, pos, rot, frozen)."""
    out = ('<?xml version="1.0" encoding="UTF-8"?>\n'
           '<!-- Leonida Spooner map (XML_COMMUNITY.md, "Spooner maps and vehicles"). Share it: copy this file into '
           '/data/leonida/xml/spooner/maps/ -->\n')
    out += '<SpoonerPlacements version="1" name="%s" author="%s">\n' % (esc(name), esc(author))
    out += '  <ReferenceCoords>' + ''.join('<%s>%s</%s>' % (a, fmt(v), a) for a, v in zip('XYZ', ref)) + '</ReferenceCoords>\n'
    for i, (model, hname, pos, rot, frozen) in enumerate(entries):
        out += '  <Placement>\n'
        out += '    <ModelHash>0x%016X</ModelHash>\n    <Type>3</Type>\n' % model
        if hname:
            out += '    <HashName>%s</HashName>\n' % hname
        out += '    <InitialHandle>%d</InitialHandle>\n' % (i + 1)
        out += '    <FrozenPos>%s</FrozenPos>\n    <IsVisible>true</IsVisible>\n' % ('true' if frozen else 'false')
        out += '    <IsInvincible>false</IsInvincible>\n    <IsCollisionProof>false</IsCollisionProof>\n'
        out += '    <Scale>1.00</Scale>\n'
        out += '    <PositionRotation>' + ''.join('<%s>%s</%s>' % (a, fmt(v), a) for a, v in zip(('X', 'Y', 'Z', 'Pitch', 'Roll', 'Yaw'), pos + rot)) + '</PositionRotation>\n'
        out += '    <Attachment isAttached="false"/>\n'
        out += '  </Placement>\n'
    out += '</SpoonerPlacements>\n'
    return out


# ---------------------------------------------------------------- evidence: the menu -----------------------------------------
class MenuEvidence(unittest.TestCase):
    """Addresses and constants that spooner_files.c cites, read back from the v0.6 menu ELF."""

    @classmethod
    def setUpClass(cls):
        cls.data = ELF.read_bytes()

    def test_root_rows_open_186_and_187(self):
        # kSpoonerRoot rows 5 and 6: subpages with page byte 0xba / 0xbb and the label hashes of the two titles
        for va, page, title in ((0xc67f0, 0xba, 'Saved maps (XML)'), (0xc6830, 0xbb, 'Saved vehicles (XML)')):
            r = menu_row(self.data, va)
            self.assertEqual((r['type'], r['page'], r['action'], r['arg']), (1, page, 0, 0), hex(va))
            self.assertEqual(r['label'], title)
        self.assertEqual(menu_row(self.data, 0xc67f0)['hash'] | 0, menu_row(self.data, 0xc67f0)['hash'])
        self.assertEqual([menu_row(self.data, a)['hash'] for a in (0xc67f0, 0xc6830)], [0xe698271c, 0xa23926b0])

    def test_kinds_and_action(self):
        # page 186 is file kind 4 and page 187 is kind 5; a row of these pages acts with 0x43
        pins((0x2a8ba, 'cmpl $0xba, %eax'), (0x2a8de, 'pushq $0x4'), (0x2a8ca, 'cmpl $0xbb, %eax'), (0x2a91e, 'pushq $0x5'),
             (0x9fc05, 'movb $0x43, 0x2(%r14)'))
        for va, action, arg, label in ((0xd1670, ACTION, SAVE_MAPS, 'Save all spawned as a map'),
                                       (0xd1730, ACTION, SAVE_VEHICLES, 'Save my car + attachments')):
            r = menu_row(self.data, va)
            self.assertEqual((r['action'], r['arg'], r['label']), (action, arg, label), hex(va))

    def test_header_tables_match_the_module(self):
        lib = Behaviour.lib
        for page, table in ((PAGE_MAPS, 0xd1670), (PAGE_VEHICLES, 0xd1730)):
            for index in range(3):
                old = menu_row(self.data, table + 0x40 * index)
                self.assertEqual(row(lib, page, index)[:3], (1, old['type'], old['action']), (page, index))
                got = row(lib, page, index)
                self.assertEqual((got[2], got[3], got[4], got[6], got[7], got[8]),
                                 (old['action'], old['arg'], old['label'], old['names'], old['min'], old['max']), (page, index))
        # the cross choice of both middle rows: "Spawn", "Delete" (two names at 0xd1480)
        self.assertEqual([cstr(self.data, u64(self.data, 0xd1480)), cstr(self.data, u64(self.data, 0xd1488))], ['Spawn', 'Delete'])

    def test_header_row_count(self):
        # the kind entries of table 0xd1300 carry three header rows for kind 4 (0xd1338) and kind 5 (0xd1348)
        self.assertEqual((i32(self.data, 0xd1338), i32(self.data, 0xd1348)), (3, 3))
        self.assertEqual((u64(self.data, 0xd1330), u64(self.data, 0xd1340)), (0xd1670, 0xd1730))

    def test_file_rows_and_the_info_row(self):
        # file row: index + 0x100, action 0x43, the joaat text of the record; from the limit on an info row of type 5
        pins((0x9fbc0, 'subl 0x8(%rax,%rcx), %r12d'), (0x9fbcb, 'cmpl 0xbdafa(%rip), %r12d'), (0x9fbd2, 'jge 0x9fd85'),
             (0x9fbfd, 'leal 0x100(%r12), %eax'), (0x9fc0a, 'movl %eax, 0x4(%r14)'), (0x9fc0e, 'leaq 0x652bb(%rip), %rax'),
             (0x9fc15, 'movl (%rax,%rbx,4), %eax'), (0x9fc18, 'movl %eax, 0x38(%r14)'), (0x9fc41, 'cmpb $0x0, 0x888(%rax,%r15)'),
             (0x9fd89, 'movl 0xbd941(%rip), %esi'), (0x9fd8f, 'subl 0xbd937(%rip), %esi'), (0x9fd9f, 'callq 0x5baff'),
             (0x9fda4, 'movq $0x5, (%r14)'), (0x9fdab, 'leaq 0x3fb32(%rip), %rax'), (0x9fdce, 'movq $0x1f05e3a1, 0x38(%r14)'))
        pins_rip((0x9fbcb, 0x15d6cc), (0x9fd89, 0x15d6d0), (0x9fd8f, 0x15d6cc), (0x9fc0e, 0x104ed0), (0x9fdab, 0xdf8e4))
        self.assertEqual(cstr(self.data, 0xdf8e4), 'More files not shown')

    def test_row_count_formula(self):
        # rows = header + files + (files < limit); the limit is min(files, 201)
        pins((0xa4ffb, 'cmpl $0xbb, %ecx'), (0xa5001, 'cmovel %r14d, %eax'), (0xa5016, 'movl 0x8(%rcx,%rdx), %ecx'),
             (0xa5037, 'cmpl %eax, %edx'), (0xa5039, 'adcl $0x0, %r14d'), (0x2acd1, 'cmpl $0xc9, %eax'),
             (0x2acd6, 'cmovbl %eax, %ecx'), (0x2acd9, 'movl %ecx, 0x1329ed(%rip)'), (0x2ace3, 'movl %eax, 0x1329e7(%rip)'))
        pins_rip((0x2acd9, 0x15d6cc), (0x2ace3, 0x15d6d0))

    def test_entering_the_page_lists_again(self):
        pins((0x4af2d, 'andl $-0x2, %ecx'), (0x4af30, 'cmpl $0xba, %ecx'), (0x4af3d, 'xorl %eax, %eax'),
             (0x4af3f, 'movl %eax, 0x13a38b(%rip)'), (0x4af45, 'movl %eax, 0x112789(%rip)'))
        pins_rip((0x4af3f, 0x1852d0), (0x4af45, 0x15d6d4))

    def test_request_token(self):
        # token = kind << 16 | index << 12 | kind << 8 | 2 * (cross == 1) + 0xe; one compare-exchange into the mailbox
        pins((0xac170, 'movl 0xd915a(%rip), %eax'), (0xac17c, 'cmpl $0xba, %edx'), (0xac184, 'pushq $0x4'),
             (0xac1a3, 'cmpl $0xbb, %edx'), (0xac1af, 'pushq $0x5'), (0xac1b2, 'cmpl $0x1, %eax'),
             (0xac1b9, 'movl 0xb1514(%rip), %r8d'), (0xac1c3, 'cmpl %edx, %r8d'), (0xac1cc, 'leal -0x100(%rcx), %r8d'),
             (0xac1d3, 'cmpl 0xb14f2(%rip), %r8d'), (0xac1e0, 'cmpl $0x4, %edx'), (0xac1e3, 'setb %r9b'),
             (0xac1e7, 'orb %sil, %r9b'), (0xac1ec, 'cmpl $0x0, 0xa058d(%rip)'), (0xac1fd, 'shll $0x8, %edx'),
             (0xac200, 'shll $0xc, %eax'), (0xac203, 'andl $0x1, %r9d'), (0xac207, 'leal (%rdx,%r9,2), %edx'),
             (0xac20b, 'leal 0xe(%rax,%rdx), %eax'), (0xac20f, 'movl %r8d, %edx'), (0xac212, 'shll $0x10, %edx'),
             (0xac215, 'orl %eax, %edx'), (0xac219, 'lock'), (0xac21a, 'cmpxchg'))
        pins_rip((0xac170, 0x1852d0), (0xac1b9, 0x15d6d4), (0xac1d3, 0x15d6cc), (0xac1ec, 0x14c780))
        self.assertIn('0x15d6c8', ins(0xac21a))   # the mailbox itself
        lib = Behaviour.lib
        # the port keeps the v0.6 fields and moves the kind to bit 20 (in v0.6 it overlaps an index from 16 on)
        self.assertEqual(lib.spooner_files_token(4, 3, 0), 4 << 20 | 3 << 12 | 4 << 8 | 0xe)
        self.assertEqual(lib.spooner_files_token(4, 3, 1), 4 << 20 | 3 << 12 | 4 << 8 | 0x10)
        self.assertEqual(lib.spooner_files_token(5, 0, 1), 5 << 20 | 0 << 12 | 5 << 8 | 0x10)
        self.assertEqual(lib.spooner_files_token(4, 0, 0) & 0xffff, 0x40e)

    def test_dispatcher_reload_and_save(self):
        # save: kind = bits 4..6 of the argument with low nibble 1, stored in DAT_0025d6e0; reload: low nibble 0,
        # list kind 0, sound 3
        pins((0xabe43, 'movl $0x304, %eax'), (0xabe4a, 'bextrl %eax, %ecx, %eax'), (0xabe52, 'cmpl $0x100, %ecx'),
             (0xabe5c, 'cmpl $0x1, %edx'), (0xabe6c, 'movl %eax, 0xb186e(%rip)'), (0xabfe3, 'cmpl $0x100, %ecx'),
             (0xabfed, 'cmpl $0x2, %edx'), (0xac11b, 'cmpl $0xff, %ecx'), (0xac123, 'movl $0x0, 0xb15a7(%rip)'),
             (0xac0cf, 'pushq $0x3'))
        pins_rip((0xabe6c, 0x15d6e0), (0xac123, 0x15d6d4))

    def test_listing_tick(self):
        pins((0x2a89a, 'movl 0xfdec0(%rip), %eax'), (0x2a965, 'je 0x2b91d'), (0x2af5e, 'movl 0xef3e4(%rip), %eax'),
             (0x2af64, 'subl 0x132782(%rip), %eax'), (0x2af6a, 'cmpl $0x12d, %eax'), (0x2af6f, 'jb 0x2b131'),
             (0x2af75, 'movl $0x0, 0x132759(%rip)'), (0x2af7f, 'pushq $0x6'), (0x2aa3d, 'leaq 0xb28a0(%rip), %rdi'),
             (0x2aa85, 'movl %r13d, 0x132c48(%rip)'), (0x2ad24, 'leaq 0xb886e(%rip), %rax'), (0x2ad2b, 'leaq 0xb23f6(%rip), %rdi'))
        pins_rip((0x2a89a, 0x128760), (0x2af5e, 0x11a348), (0x2af64, 0x15d6ec), (0x2af75, 0x15d6d8), (0x2aa3d, 0xdd2e4),
                 (0x2aa85, 0x15d6d4), (0x2ad24, 0xe3599), (0x2ad2b, 0xdd128))
        self.assertEqual([cstr(self.data, a) for a in (0xdd2e4, 0xe3599, 0xdd128)],
                         ["needs the loader's helper", 'files:', 'files (bad ones: loader.log):'])

    def test_save_path(self):
        pins((0x2a636, 'cmpl $0x0, 0x1330a3(%rip)'), (0x2a7ae, 'movl $0x0, 0x132f28(%rip)'), (0x2a7d5, 'cmpl $0x5, %r12d'),
             (0x2a7df, 'leaq 0xb834a(%rip), %rax'), (0x2a7f4, 'callq 0x4c15a'), (0x2a80e, 'callq 0x5c645'),
             (0x2a6d7, 'movl $0x6aeeb50, %edi'), (0x2b2a1, 'movl $0x6aeeb50, %edi'), (0x2b23a, 'andl $0x0, -0x68(%rbp)'),
             (0x2b245, 'vxorps %xmm0, %xmm0, %xmm0'), (0x2b282, 'vmovaps -0x80(%rbp), %xmm0'), (0x2b320, 'pushq $0x2'),
             (0x2b32f, 'callq 0xa884f'), (0x2b334, 'movq -0x30(%rbp), %r15'), (0x2b932, 'xorl %r12d, %r12d'),
             (0x2b93c, 'leaq 0x11b37d(%rip), %rbx'), (0x2b94a, 'cmpq $0x8, %r15'), (0x2b950, 'cmpl $0x4, %r14d'),
             (0x2b989, 'callq 0xa884f'), (0x2b997, 'leaq 0x11aca2(%rip), %rbx'), (0x2b99e, 'leaq 0x120a5b(%rip), %r15'),
             (0x2b9a8, 'cmpq $0x20, %r12'), (0x2b9c2, 'pushq $0x1'), (0x2b9cb, 'pushq $0x3'), (0x2b9d4, 'callq 0xa884f'),
             (0x2bb77, 'callq 0x25d72'), (0x2acf7, 'cmpb $0x0, 0x30(%rax)'), (0x2ad17, 'vmovups %ymm0, 0xfdb61(%rip)'),
             (0x2a5e4, 'cmpl $0x0, 0x4d30(%rbx)'), (0x2a620, 'callq 0x5c645'), (0x2a7c8, 'leaq 0xb2946(%rip), %rdi'),
             (0x2a5db, 'leaq 0xb1592(%rip), %rdi'), (0x2a5eb, 'leaq 0xb0342(%rip), %rax'), (0x2a5f2, 'leaq 0xb157b(%rip), %rdi'))
        pins_rip((0x2a636, 0x15d6e0), (0x2a7ae, 0x15d6e0), (0x2a7df, 0xe2b30), (0x2b93c, 0x146cc0), (0x2b997, 0x146640),
                 (0x2b99e, 0x14c400), (0x2ad17, 0x128880), (0x2a7c8, 0xdd115), (0x2a5db, 0xdbb74), (0x2a5eb, 0xda934),
                 (0x2a5f2, 0xdbb74))
        self.assertEqual([cstr(self.data, a) for a in (0xe2b30, 0xdd115, 0xda934, 0xdbb74)],
                         ['nothing spawned yet', 'get in a car first', 'spawned:', 'spawned, some left out (menu.log, loader.log):'])

    def test_entry_writer(self):
        # FUN_001a884f: handle at +0, type byte at +0x3e from the lane count, scale word 100 at +0x38, name cap 23
        pins((0xa8908, 'movb %al, 0x3e(%r15)'), (0xa890c, 'movw $0x64, 0x38(%r15)'), (0xa891f, 'cmpq $0x17, %rax'),
             (0xa8942, 'movl $0x6b5d2e0, %edi'), (0xa89c1, 'cmpl $0x1, %r12d'), (0xa89ce, 'setne %cl'),
             (0x5bae8, 'cmpq $0x0, (%rdi)'), (0x5ce0d, 'movq 0x20(%rax), %rax'), (0x5ce11, 'movq 0x60(%rax), %rax'))
        # FUN_001a863c: the car table of 327 rows; FUN_00167040: radians to degrees
        pins((0xa863c, 'pushq $-0x1'), (0xa8644, 'leaq 0x497e5(%rip), %rdx'), (0xa864d, 'cmpq $0x147, %rcx'),
             (0x6704f, 'movl $0x6b60530, %edi'), (0x6705c, 'vmovss 0x6c7d0(%rip), %xmm0'), (0x670a7, 'vmovss %xmm5, (%rbx,%rax,4)'))
        pins_rip((0xa8644, 0xf1e30), (0x6705c, 0xd3834))
        self.assertEqual([list(struct.unpack_from('<IIIHH', ev.elf_bytes(self.data, 0xf1e30, 327 * 16), 16 * i)) for i in range(327)],
                         veh_rows())
        for va, value in ((0xd3834, RAD_TO_DEG), (0xd3944, 180.0), (0xd3730, -180.0), (0xd38d8, 360.0), (0xd3734, -360.0)):
            self.assertEqual(struct.unpack('<f', ev.elf_bytes(self.data, va, 4))[0], value, hex(va))
        # the module's literal is the same float, bit for bit
        literal = re.search(r'#define SPF_RAD_TO_DEG ([0-9.]+)f', MODULE.read_text()).group(1)
        self.assertEqual(struct.pack('<f', float(literal)), ev.elf_bytes(self.data, 0xd3834, 4))

    def test_natives_are_biased_by_0x400000(self):
        # the dispatcher hands fx_native (immediate + 0x400000): the verifier checks the three the module uses
        for site, runtime in ((0x2a6d7, 0x6eeeb50), (0x2b2a1, 0x6eeeb50), (0x6704f, 0x6f60530), (0xa8942, 0x6f5d2e0)):
            m = re.search(r'\$0x([0-9a-f]+), %edi', ins(site))
            self.assertIsNotNone(m, hex(site))
            self.assertEqual(int(m.group(1), 16) + 0x400000, runtime, hex(site))

    def test_keyboard_reopen_and_name_cap(self):
        pins((0x1d0c7, 'leal 0x1(%rax), %ecx'), (0x1d0d0, 'cmpl $0x95, %eax'), (0x1d0d5, 'jg 0x1d0e0'), (0x1d2b9, 'cmpq $0x1f, %rcx'))


# ---------------------------------------------------------------- evidence: the loader ---------------------------------------
@unittest.skipUnless(LOADER.exists(), 'the v0.6 loader ELF is not on this Mac')
class LoaderEvidence(unittest.TestCase):
    """The helper that lists, reads, writes and deletes these files in v0.6: symbols, kind table, formats and limits."""

    @classmethod
    def setUpClass(cls):
        cls.l = Loader()

    def test_symbols(self):
        for name, addr in (('cx_op', 0x1e2a0), ('cx_scan', 0x20e60), ('cx_new', 0x243a0), ('cx_remove', 0x24970),
                           ('cx_cmp', 0x249e0), ('cx_num', 0x24c40), ('cx_text', 0x25220), ('sx_ent', 0x25530),
                           ('tx_scan', 0x1f7a0), ('tx_name', 0x1fb20), ('strcasecmp', 0x3a6b0), ('hwr', 0x1cb00)):
            self.assertIn(name, self.l.symbols.get(addr, []), '%s at 0x%x' % (name, addr))

    def test_kind_table(self):
        # CX_K at 0x462640, 40 bytes per kind: folder, root element, item element, the word of a nameless file, cap 72
        for kind, folder, root, item, word in ((4, 'spooner/maps', 'SpoonerPlacements', 'Placement', 'Map'),
                                               (5, 'spooner/vehicles', 'Vehicle', 'Attachment', 'Build')):
            r = 0x462640 + 40 * kind
            self.assertEqual([self.l.cstr(self.l.ptr(r + o)) for o in (0, 8, 0x10, 0x18)], [folder, root, item, word])
            self.assertEqual(struct.unpack('<I', self.l.raw(r + 0x20, 4))[0], 72)

    def test_folders_and_file_names(self):
        l = self.l
        self.assertEqual(l.cstr(0x49c89f), '/data/leonida/xml/%s')
        self.assertEqual(l.cstr(0x4a90c2), '/data/leonida/xml')
        self.assertEqual((l.cstr(0x4aa2c7), l.cstr(0x49a378), l.cstr(0x49369c)),
                         ('%s/%s/%s_by_%s.xml', '%s/%s/%s_by_%s (%d).xml', 'unknown'))
        self.assertEqual((l.cstr(0x4a5b5f), l.cstr(0x4a9164)), ('.xml', 'not readable'))
        # cx_op creates the folders before it lists; a listing holds at most 0xc8 files; names are 2..99 with " (n)"
        for site, needle in ((0x1e3b4, 'leaq 0x47e4e4(%rip), %rdx'), (0x1e3e1, 'movq 0x46cfb8(%rip), %r14'),
                             (0x1e3e8, 'leaq 0x48acd3(%rip), %rdi'), (0x1e40e, 'callq *%r14'), (0x1e779, 'movl $0xc8, %edx'),
                             (0x24523, 'movabsq $0x6e776f6e6b6e75, %rax'), (0x2452d, 'movq %rax, 0x11f77fc(%rip)'),
                             (0x248b0, 'movl $0x2, %r13d'), (0x248d3, 'cmpl $0x64, %r13d'), (0x2485e, 'leaq 0x485a62(%rip), %rdx'),
                             (0x21073, 'leaq 0x484ae5(%rip), %rsi'), (0x2107d, 'callq 0x3a6b0'), (0x24076, 'movq -0x198(%rbp), %rdi'),
                             (0x235d6, 'movl $0x20, %esi'), (0x23602, 'callq 0x1fb20'), (0x24926, 'testl $0x4b87d80, %eax')):
            self.assertIn(needle, ins(site, LOADER), hex(site))
        self.assertEqual(struct.unpack('<8s', struct.pack('<Q', 0x6e776f6e6b6e75))[0], b'unknown\x00')

    def test_format_strings(self):
        l = self.l
        for va, text in ((0x4a0f2f, '<?xml version="1.0" encoding="UTF-8"?>\n<!-- Leonida Spooner %s (XML_COMMUNITY.md, "Spooner maps and vehicles"). Share it: copy this file into /data/leonida/xml/%s/ -->\n<%s version="1" name="'),
                         (0x4ac6e5, '" author="'), (0x48cfaa, '  <ReferenceCoords><X>%.4f</X><Y>%.4f</Y><Z>%.4f</Z></ReferenceCoords>\n'),
                         (0x49375d, '  <Placement>\n'), (0x49376c, '  </Placement>\n'), (0x4a21e7, '%s<ModelHash>0x%016llX</ModelHash>\n%s<Type>%u</Type>\n'),
                         (0x496d24, '%s<HashName>%.23s</HashName>\n'), (0x491337, '%s<InitialHandle>%d</InitialHandle>\n'),
                         (0x4a7f57, '%s<%s>%s</%s>\n'), (0x4a461a, 'FrozenPos'), (0x49fce9, 'IsVisible'), (0x4a7f24, 'IsInvincible'),
                         (0x4a3473, 'IsCollisionProof'), (0x49b6db, 'true'), (0x48bb76, 'false'), (0x4a0fee, '%s<Scale>%.2f</Scale>\n'),
                         (0x4923c6, '%s<PlayerInvisible>%s</PlayerInvisible>\n%s<PlayerAlpha>%u</PlayerAlpha>\n'),
                         (0x4a1005, '%s<VehicleProperties neon="%u">\n'), (0x49240f, '%s</VehicleProperties>\n'),
                         (0x494714, '<PositionRotation>'), (0x48bb7c, '<%s>%.4f</%s>'), (0x4959b8, '</PositionRotation>\n'),
                         (0x48f58b, '%s<Attachment isAttached="false"/>\n'), (0x4a7f3e, '</%s>\n'),
                         (0x4912cc, '&amp;'), (0x4ad8e9, '&lt;'), (0x49c89a, '&gt;'), (0x498da5, '&quot;'),
                         (0x48e09f, 'map'), (0x497d7b, 'vehicle build')):
            self.assertEqual(l.cstr(va), text, hex(va))
        self.assertEqual([l.cstr(a) for a in (0x48f559, 0x49eb2b, 0x49eb2d, 0x4aa2a9, 0x49a366, 0x4a4624)], ['X', 'Y', 'Z', 'Pitch', 'Roll', 'Yaw'])

    def test_spoonertext_layout(self):
        # sx_text (.text 0x24f10): header with the word and the folder, name and author escaped, then per kind
        l = self.l
        self.assertIn('sx_text', l.symbols[0x24f10])
        self.assertIn('sx_ent', l.symbols[0x25530])
        self.assertIn('tx_name', l.symbols[0x1fb20])
        self.assertEqual([l.cstr(a) for a in (0x4a7f39, 0x49fd33, 0x4a4641, 0x498de4, 0x49fd61, 0x4a3493)],
                         ['    ', '">\n', '  ', '      ', ' name="', '"'])
        for site, needle in ((0x24f47, 'cmpq $0x4, %rcx'), (0x24f60, 'leaq 0x47bfc8(%rip), %rsi'), (0x24ff1, 'leaq 0x4876ed(%rip), %rsi'),
                             (0x25079, 'leaq 0x47acb3(%rip), %rsi'), (0x25089, 'cmpl $0x4, -0x30(%rbp)'), (0x250a7, 'leaq 0x467efc(%rip), %rsi'),
                             (0x250e0, 'leaq 0x46e676(%rip), %r15'), (0x250e7, 'leaq 0x482e4b(%rip), %r12'), (0x250ee, 'leaq 0x46e677(%rip), %r13'),
                             (0x25104, 'cmpl $0x5, -0x30(%rbp)'), (0x2510a, 'leaq 0x47f530(%rip), %rcx'), (0x2511b, 'callq 0x25530'),
                             (0x25120, 'leaq 0x4786ad(%rip), %rsi'), (0x25130, 'leaq 0x46b3c4(%rip), %r15'), (0x2513e, 'leaq 0x46d26e(%rip), %r13'),
                             (0x2517d, 'callq 0x25530'), (0x251ce, 'cmpl $0x47, %ebx'), (0x251d5, 'cmpl $0x5, -0x30(%rbp)'),
                             (0x251db, 'leaq 0x477727(%rip), %rsi'), (0x251ef, 'leaq 0x482d48(%rip), %rsi')):
            self.assertIn(needle, ins(site, LOADER), hex(site))
        for site, va in ((0x24f60, 0x4a0f2f), (0x24ff1, 0x4ac6e5), (0x25079, 0x49fd33), (0x250a7, 0x48cfaa), (0x250e0, 0x49375d),
                         (0x250e7, 0x4a7f39), (0x250ee, 0x49376c), (0x2510a, 0x4a4641), (0x25120, 0x49d7d4), (0x25130, 0x4904fb),
                         (0x2513e, 0x4923b3), (0x251db, 0x49c909), (0x251ef, 0x4a7f3e)):
            self.assertEqual(rip(site, LOADER), va, hex(site))
        self.assertEqual([l.cstr(a) for a in (0x49d7d4, 0x4904fb, 0x4923b3, 0x49c909)],
                         ['  <SpoonerAttachments>\n', '    <Attachment>\n', '    </Attachment>\n', '  </SpoonerAttachments>\n'])

    def test_entry_fields_and_limits(self):
        # sx_ent: the entry byte + 0x3f bits, the attachment byte + 0x42, the type byte + 0x3e, the name at +0x68
        for site, needle in ((0x25611, 'testb $0x1, 0x3f(%rbx)'), (0x2563c, 'testb $0x4, 0x3f(%rbx)'),
                             (0x2566a, 'testb $0x8, 0x3f(%rbx)'), (0x25694, 'testb $0x2, 0x3f(%rbx)'),
                             (0x2590f, 'cmpb $-0x1, 0x42(%rbx)'), (0x2558e, 'cmpb $0x0, 0x68(%r15,%rbx)'),
                             (0x256ba, 'cmpb $0x3, 0x3e(%rbx)'), (0x2575f, 'movzbl 0x41(%rbx), %ecx'), (0x25104, 'cmpl $0x5, -0x30(%rbp)'),
                             (0x2559b, 'leaq 0x471782(%rip), %rsi'), (0x255c3, 'leaq 0x46bd6d(%rip), %rsi')):
            self.assertIn(needle, ins(site, LOADER), hex(site))
        self.assertEqual(struct.unpack('<dd', self.l.raw(0x4e43c0, 16)), (100.0, 0.5))       # scale: raw / 100.0
        self.assertEqual(struct.unpack('<4I', self.l.raw(0x4b1a30, 16)), (0, 32, 8, 32))     # ped, vehicle, object


# ---------------------------------------------------------------- behaviour ---------------------------------------------------
RAD_TO_DEG = 57.295780181884766   # v0.6 .rodata 0xd3834 = 0x42652ee1: the float of 180 / pi


def deg(rad):
    """FUN_00167040: radians times 180 / pi in float arithmetic, wrapped once into -180..180."""
    d = f32(RAD_TO_DEG * f32(rad))
    if d > 180.0:
        d = f32(d + -360.0)
    elif d < -180.0:
        d = f32(d + 360.0)
    return d


class Behaviour(unittest.TestCase):
    lib = None

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.root = pathlib.Path(cls.tmp.name) / 'root'
        cls.root.mkdir()
        os.environ['OL_FS_ROOT'] = str(cls.root)
        cls.lib = load(build(pathlib.Path(cls.tmp.name)))
        cls.defer = C.c_int.in_dll(cls.lib, 'fs_stub_defer')     # the file service answers on a later frame
        cls.fail_text = C.c_char_p.in_dll(cls.lib, 'fs_stub_fail')     # the next request fails with this error text
        cls.deliver = cls.lib.fs_stub_deliver

    def setUp(self):
        shutil.rmtree(self.root / 'data', ignore_errors=True)
        self.deliver()                                                # drop a request a previous test left parked
        self.defer.value = 0
        self.fail_text.value = None
        self.lib.sf_reset()
        self.lib.sf_page(PAGE_MAPS)

    def put(self, folder, name, text):
        path = self.root / folder.lstrip('/') / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def rows(self, page=PAGE_MAPS):
        return [row(self.lib, page, i) for i in range(self.lib.spooner_files_count(page))]

    def objects(self, n, model=MODEL_A, base=100.0):
        """n roster objects; position and rotation come from one scripted answer each, per object"""
        for i in range(n):
            self.lib.sf_object(i + 1, 0x11, 0x100000 + 0x100 * i, 0x200000 + 0x100 * i, model)
            self.lib.sf_script_pos(base + i, -base - i / 3.0, 30.25 + i)
            self.lib.sf_script_rot(0.1 * i, -0.2 * i, 0.3 * i)

    def save(self, name=b'Pier', author=b'Tom', page=PAGE_MAPS, arg=SAVE_MAPS):
        m = self.lib
        self.assertEqual(m.spooner_files_action(page, ACTION, arg), 1)
        m.sf_run(1)
        m.sf_osk_answer(1, name)
        m.sf_run(6)
        m.sf_osk_answer(1, author)
        m.sf_run(10)

    def test_pages_and_titles(self):
        m = self.lib
        self.assertEqual(m.spooner_files_title(PAGE_MAPS), b'Saved maps (XML)')
        self.assertEqual(m.spooner_files_title(PAGE_VEHICLES), b'Saved vehicles (XML)')
        self.assertEqual(m.spooner_files_title(73), b'')
        self.assertEqual((m.spooner_files_count(73), m.spooner_files_count(0)), (0, 0))
        self.assertEqual(m.spooner_files_action(73, ACTION, SAVE_MAPS), 0)      # another page's row is not ours
        self.assertEqual(m.spooner_files_action(PAGE_MAPS, 0x44, SAVE_MAPS), 0)  # another action is not ours
        self.assertEqual(m.sf_wrong(), 0)

    def test_not_listed_shows_the_three_fixed_rows(self):
        m = self.lib
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 3)
        got = self.rows()
        self.assertEqual([r[:5] for r in got], [(1, 0, ACTION, SAVE_MAPS, 'Save all spawned as a map'),
                                                (1, 4, 0, 0, 'Cross on a map'), (1, 0, ACTION, RELOAD_MAPS, 'Reload folder')])
        self.assertEqual((got[1][6], got[1][7], got[1][8]), (['Spawn', 'Delete'], 0, 1))
        buf = C.create_string_buffer(64)
        self.assertEqual(m.spooner_files_item(PAGE_MAPS, 3, C.byref(MenuItem()), buf), 0)   # no fourth row yet
        self.assertEqual(m.spooner_files_map_file(0, buf, 64), 0)
        self.assertEqual(m.sf_fail(), 0)

    def test_missing_folder_is_an_empty_one(self):
        # the v0.6 helper creates the folder before it lists, so a missing folder is empty: three rows, sound 3
        m = self.lib
        m.sf_run(3)
        self.assertEqual((m.spooner_files_count(PAGE_MAPS), m.sf_status(), m.sf_ok(), m.sf_fail()), (3, b'Folder is empty', 1, 0))

    def test_listing_rows_and_order(self):
        m = self.lib
        self.put(DIR_MAPS, 'pier.xml', v06_map('Pier', 'Tom', (1, 2, 3), []))
        self.put(DIR_MAPS, 'QUAY.XML', v06_map('quay', 'Ann', (1, 2, 3), []))
        self.put(DIR_MAPS, 'c.xml', '<?xml version="1.0"?>\n<SpoonerPlacements version="1">\n</SpoonerPlacements>\n')
        self.put(DIR_MAPS, 'notes.txt', 'not a map')
        self.put(DIR_MAPS, 'xml.bak', 'not a map either')
        m.sf_run(8)
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 6)        # three fixed rows and three files: no row left over
        got = self.rows()
        # cx_cmp: name, then author, both case-insensitive; a file without name= is its own stem
        self.assertEqual([(r[3], r[4], r[5]) for r in got[3:6]], [(0x100, 'c', ''), (0x101, 'Pier', 'by Tom'), (0x102, 'quay', 'by Ann')])
        self.assertEqual((got[3][1], got[3][2], got[4][2]), (0, ACTION, ACTION))
        self.assertEqual(m.sf_status(), b'Files: 3')
        buf = C.create_string_buffer(96)
        self.assertEqual(m.spooner_files_map_file(1, buf, 96), 1)
        self.assertEqual(buf.value, b'pier.xml')
        self.assertEqual((m.sf_ok(), m.sf_fail()), (1, 0))

    def test_listing_cap_and_info_row(self):
        m = self.lib
        for i in range(205):
            self.put(DIR_MAPS, 'm%03d.xml' % i, v06_map('m%d' % i, '', (0, 0, 0), []))
        m.sf_run(420)
        got = self.rows()
        self.assertEqual(len(got), 3 + 200 + 1)                      # 200 listed, the limit is 201, so one info row
        self.assertEqual((got[-1][1], got[-1][4], got[-1][5]), (5, 'More files not shown', '1'))
        self.assertEqual(m.spooner_files_map_file(200, C.create_string_buffer(96), 96), 0)

    def test_unreadable_file_is_counted_not_listed(self):
        # a file whose head cannot be read is counted ("bad ones") and gets no row
        m = self.lib
        self.put(DIR_MAPS, 'a.xml', v06_map('a', '', (0, 0, 0), []))
        self.put(DIR_MAPS, 'b.xml', v06_map('b', '', (0, 0, 0), []))
        m.sf_run(1)                                                  # the listing is in; the heads follow
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 3)
        self.fail_text.value = b'open'                               # the first head read fails
        m.sf_run(8)
        self.assertEqual((m.spooner_files_count(PAGE_MAPS), m.sf_status()), (4, b'Files (bad ones: loader.log): 1'))
        self.assertEqual(self.rows()[3][4], 'b')

    def test_reload_and_enter_list_again(self):
        m = self.lib
        self.put(DIR_MAPS, 'a.xml', v06_map('a', '', (0, 0, 0), []))
        m.sf_run(6)
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 4)
        self.put(DIR_MAPS, 'b.xml', v06_map('b', '', (0, 0, 0), []))
        m.sf_run(6)
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 4)        # a listed folder is left alone
        self.assertEqual(m.spooner_files_action(PAGE_MAPS, ACTION, RELOAD_MAPS), 1)
        self.assertEqual(m.sf_ok(), 2)                               # reload answers with sound 3 at once
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 3)
        m.sf_run(8)
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 5)
        self.assertEqual(m.spooner_files_enter(PAGE_MAPS), 1)
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 3)
        m.sf_run(8)
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 5)

    def test_helper_refusal_is_not_retried(self):
        m = self.lib
        self.fail_text.value = b'frame'
        m.sf_run(6)
        self.assertEqual((m.sf_status(), m.sf_fail(), m.spooner_files_count(PAGE_MAPS)), (b"Needs the loader's helper (folder)", 1, 3))
        m.sf_run(6)
        self.assertEqual((m.sf_fail(), m.spooner_files_count(PAGE_MAPS)), (1, 3))   # no second request until Reload
        self.assertEqual(m.spooner_files_action(PAGE_MAPS, ACTION, RELOAD_MAPS), 1)
        m.sf_run(4)
        self.assertEqual((m.sf_status(), m.spooner_files_count(PAGE_MAPS)), (b'Folder is empty', 3))

    def test_timeout(self):
        # more than 300 frames after the request: sound 6 and the kind does not count as listed; the file service is
        # still busy with the unanswered request, so nothing new goes out until its answer comes
        m = self.lib
        self.put(DIR_MAPS, 'a.xml', v06_map('a', 'Ann', (0, 0, 0), []))
        self.defer.value = 1
        m.sf_run(300)
        self.assertEqual((m.sf_status(), m.sf_fail()), (b'', 0))
        m.sf_run(2)
        self.assertEqual((m.sf_status(), m.sf_fail(), m.spooner_files_count(PAGE_MAPS)), (b'Folder timeout', 1, 3))
        m.sf_run(50)
        self.assertEqual((m.sf_fail(), m.spooner_files_count(PAGE_MAPS)), (1, 3))
        self.deliver()                                              # the late answer lists the folder
        self.defer.value = 0
        m.sf_run(8)
        self.assertEqual((m.spooner_files_count(PAGE_MAPS), m.sf_status()), (4, b'Files: 1'))

    def test_deferred_answers(self):
        # the file service of the menu answers on a later frame: listing, then one head read per frame
        m = self.lib
        self.put(DIR_MAPS, 'a.xml', v06_map('a', 'Ann', (0, 0, 0), []))
        self.defer.value = 1
        m.sf_run(2)
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 3)
        self.deliver()                                              # the listing
        m.sf_run(1)                                                 # the head read goes out
        self.deliver()                                              # its answer
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 4)
        m.sf_run(1)
        self.assertEqual((m.sf_status(), self.rows()[3][4:6]), (b'Files: 1', ('a', 'by Ann')))
        self.defer.value = 0

    def test_save_guard_nothing_spawned(self):
        m = self.lib
        m.sf_run(3)
        m.sf_animal()
        m.spooner_files_action(PAGE_MAPS, ACTION, SAVE_MAPS)
        m.sf_run(2)
        self.assertEqual((m.sf_status(), m.sf_fail(), m.sf_title(0), m.sf_calls()), (b'Nothing spawned yet', 1, b'', 0))

    def test_save_text_listing_and_spawn_round_trip(self):
        m = self.lib
        m.sf_run(3)
        self.objects(2, base=226.0)
        m.sf_freeze(1)
        self.save()
        self.assertEqual((m.sf_title(0), m.sf_title(1)), (b'Map name', b'Author (your name)'))
        path = self.root / DIR_MAPS.lstrip('/') / 'Pier_by_Tom.xml'
        self.assertTrue(path.exists(), [str(p.relative_to(self.root)) for p in self.root.rglob('*')])
        pos = [(f32(226.0 + i), f32(-226.0 - f32(i / 3.0)), f32(30.25 + i)) for i in range(2)]
        rot = [(deg(0.1 * i), deg(-0.2 * i), deg(0.3 * i)) for i in range(2)]
        expected = v06_map('Pier', 'Tom', (10, 20, 30), [(MODEL_A, '0x%016X' % MODEL_A, pos[i], rot[i], True) for i in range(2)])
        self.assertEqual(path.read_text(), expected)
        self.assertEqual(m.sf_status(), b'Saved: Pier_by_Tom.xml (2 entries)')
        got = self.rows()
        self.assertEqual((got[3][3], got[3][4], got[3][5]), (0x100, 'Pier', 'by Tom'))
        root = ET.fromstring(path.read_text())
        self.assertEqual([p.findtext('ModelHash') for p in root.findall('Placement')], ['0x%016X' % MODEL_A] * 2)
        # the listing survives the save; Cross on the row spawns the file through map_loader.c from the v0.6 folder
        m.sf_script_pos(1.5, 2.5, 3.5); m.sf_script_rot(0.0, 0.0, 0.0)
        m.sf_script_pos(-1.5, -2.5, -3.5); m.sf_script_rot(0.0, 0.0, 0.0)
        self.assertEqual(m.spooner_files_action(PAGE_MAPS, ACTION, 0x100), 1)
        m.sf_run(400)
        self.assertEqual((m.sf_creates(), m.sf_roster(), m.sf_status(), m.sf_fail()), (2, 4, b'Spawned: 2', 0))
        for k in range(2):
            self.assertEqual(m.sf_created_model(k), MODEL_A)
            self.assertEqual([m.sf_created_pos(k, i) for i in range(3)], [f32(float(fmt(v))) for v in pos[k]])
        self.assertNotEqual(m.sf_map_state(), 0)                    # the loader was driven, not skipped
        self.assertEqual(m.sf_wrong(), 0)

    # ---- save: guards, keyboard, file names ----
    def test_save_left_out_at_32(self):
        # at most 32 objects (loader table 0x4b1a30); the rest is left out and said so
        m = self.lib
        m.sf_run(3)
        self.objects(33)
        self.save(name=b'Big')
        self.assertEqual(m.sf_status(), b'Saved: Big_by_Tom.xml (32 entries, 1 left out)')
        text = (self.root / DIR_MAPS.lstrip('/') / 'Big_by_Tom.xml').read_text()
        self.assertEqual((text.count('  <Placement>\n'), text.count('  </Placement>\n')), (32, 32))
        self.assertEqual(m.sf_wrong(), 0)
        self.objects(1, base=300.0)                                 # the 34th object never reaches a native
        self.assertEqual(m.sf_wrong(), 0)

    def test_broken_object_is_left_out(self):
        # a handle the game does not resolve to a model: no entry, no native read for it
        m = self.lib
        m.sf_run(3)
        self.objects(2)
        m.sf_object_broken(77, 0, 0x500000)
        self.save(name=b'Broke')
        self.assertEqual(m.sf_status(), b'Saved: Broke_by_Tom.xml (2 entries)')
        self.assertEqual(m.sf_wrong(), 0)                          # the broken one asked for nothing unscripted
        root = ET.fromstring((self.root / DIR_MAPS.lstrip('/') / 'Broke_by_Tom.xml').read_text())
        self.assertEqual(len(root.findall('Placement')), 2)

    def test_empty_name_and_author(self):
        # v0.6 accepts an empty name (tx_name leaves the slug empty) and writes an empty author as "unknown"
        m = self.lib
        m.sf_run(3)
        self.objects(1)
        self.save(name=b'', author=b'')
        self.assertEqual(m.sf_status(), b'Saved: _by_unknown.xml (1 entry)')
        root = ET.fromstring((self.root / DIR_MAPS.lstrip('/') / '_by_unknown.xml').read_text())
        self.assertEqual((root.get('name'), root.get('author')), ('', 'unknown'))

    def test_keyboard_closed_reopens_up_to_150(self):
        m = self.lib
        m.sf_run(3)
        self.objects(1)
        m.spooner_files_action(PAGE_MAPS, ACTION, SAVE_MAPS)
        m.sf_run(1)
        self.assertEqual((m.spooner_files_osk_busy(), m.sf_title(0)), (1, b'Map name'))
        for _ in range(150):
            m.sf_osk_answer(2, b'')                                # closed without text
            m.sf_run(1)
        self.assertEqual((m.sf_fail(), m.spooner_files_osk_busy()), (0, 1))   # reopened every time
        self.assertEqual((m.sf_osk_opens(), m.sf_title(0)), (151, b'Map name'))
        m.sf_osk_answer(2, b'')
        m.sf_run(1)
        self.assertEqual((m.sf_status(), m.sf_fail(), m.spooner_files_osk_busy()), (b'Keyboard closed: nothing saved', 1, 0))
        self.assertFalse((self.root / DIR_MAPS.lstrip('/')).exists())

    def test_keyboard_cancel_then_answer(self):
        m = self.lib
        m.sf_run(3)
        self.objects(1)
        m.spooner_files_action(PAGE_MAPS, ACTION, SAVE_MAPS)
        m.sf_run(1)
        m.sf_osk_answer(-1, b'')
        m.sf_run(1)
        m.sf_osk_answer(-1, b'')
        m.sf_run(1)
        self.assertEqual(m.sf_title(2), b'Map name')              # the same prompt a third time
        m.sf_osk_answer(1, b'Pier')
        m.sf_run(6)
        m.sf_osk_answer(-1, b'')                                   # the author prompt reopens too
        m.sf_run(1)
        self.assertEqual(m.sf_title(4), b'Author (your name)')
        m.sf_osk_answer(1, b'Tom')
        m.sf_run(10)
        self.assertEqual(m.sf_status(), b'Saved: Pier_by_Tom.xml (1 entry)')

    def test_keyboard_refused(self):
        m = self.lib
        m.sf_run(3)
        self.objects(1)
        m.sf_osk_refuse(1)
        m.spooner_files_action(PAGE_MAPS, ACTION, SAVE_MAPS)
        m.sf_run(1)
        self.assertEqual((m.sf_status(), m.sf_fail(), m.spooner_files_osk_busy()), (b'Keyboard refused', 1, 0))
        m.sf_osk_refuse(0)

    def test_name_is_cut_to_31(self):
        # v0.6 .text 0x1d2b9 copies at most 31 characters; tx_name keeps the printable ones
        m = self.lib
        m.sf_run(3)
        self.objects(1)
        self.save(name=b'a' * 40 + b'/\\:x')
        files = sorted(p.name for p in (self.root / DIR_MAPS.lstrip('/')).iterdir())
        self.assertEqual(files, ['a' * 31 + '_by_Tom.xml'])
        root = ET.fromstring((self.root / DIR_MAPS.lstrip('/') / files[0]).read_text())
        self.assertEqual(root.get('name'), 'a' * 31)

    def test_second_file_with_the_same_name_gets_a_number(self):
        # loader cx_new 0x248b0..0x248d3: "<name>_by_<author>.xml", then " (2)" up to " (99)"
        m = self.lib
        m.sf_run(3)
        self.objects(1)
        self.save(name=b'Pier')
        self.objects(1, base=200.0)
        self.save(name=b'Pier')
        self.assertEqual(m.sf_status(), b'Saved: Pier_by_Tom (2).xml (2 entries)')
        self.assertEqual(sorted(p.name for p in (self.root / DIR_MAPS.lstrip('/')).iterdir()), ['Pier_by_Tom (2).xml', 'Pier_by_Tom.xml'])

    def test_escaping_and_number_format(self):
        # attributes escape & < > "; numbers print like %.4f, also at an exact tie and in the last decimal place
        m = self.lib
        m.sf_run(3)
        values = [(0.03125, 0.09375, -0.0), (123456.789, -0.00005, 1e6 + 0.03), (0.5, -1.5, 2.5)]
        for i, v in enumerate(values):
            m.sf_object(i + 1, 0x11, 0x100000 + 0x100 * i, 0x200000 + 0x100 * i, MODEL_A)
            m.sf_script_pos(*v)
            m.sf_script_rot(0.03125, -0.09375, 3.1415927)
        self.save(name=b'Pier & <deck> "q"')
        path = self.root / DIR_MAPS.lstrip('/') / 'Pier & <deck> "q"_by_Tom.xml'
        self.assertTrue(path.exists())
        root = ET.fromstring(path.read_text())
        self.assertEqual(root.get('name'), 'Pier & <deck> "q"')
        for i, v in enumerate(values):
            pr = root.findall('Placement')[i].find('PositionRotation')
            self.assertEqual([pr.findtext(a) for a in ('X', 'Y', 'Z')], [fmt(x) for x in v], i)
            self.assertEqual([pr.findtext(a) for a in ('Pitch', 'Roll', 'Yaw')], [fmt(deg(0.03125)), fmt(deg(-0.09375)), fmt(deg(3.1415927))], i)
        self.assertEqual(fmt(deg(3.1415927)), '180.0000')          # the float product is exactly 180: no wrap
        self.assertEqual(fmt(deg(3.2)), fmt(f32(f32(RAD_TO_DEG * f32(3.2)) - 360.0)))   # above 180: one wrap
        self.assertEqual(fmt(deg(-3.2)), '176.6535')              # below -180: one wrap the other way
        self.assertEqual(fmt(deg(6.3)), fmt(f32(f32(RAD_TO_DEG * f32(6.3)) - 360.0)))

    # ---- action guard and the request token ----
    def test_name_hook(self):
        # HashName is the hex hash unless a hook resolves the model; 23 characters at most (loader .text 0x2559b)
        m = self.lib
        m.spooner_files_set_name_hook.argtypes = [HOOK]
        names = {MODEL_A: C.create_string_buffer(b'RT197_1'), MODEL_B: C.create_string_buffer(b'x' * 40)}

        @HOOK
        def hook(model):
            buf = names.get(model)           # any other model: 0, so the hex form
            return C.addressof(buf) if buf is not None else None
        m.spooner_files_set_name_hook(hook)
        m.sf_run(3)
        self.objects(1)
        m.sf_object(5, 0, 0x900000, 0xa00000, MODEL_B)
        m.sf_script_pos(1, 2, 3); m.sf_script_rot(0, 0, 0)
        self.save(name=b'Named')
        text = (self.root / DIR_MAPS.lstrip('/') / 'Named_by_Tom.xml').read_text()
        self.assertEqual(text.count('<HashName>RT197_1</HashName>'), 1)
        self.assertEqual(text.count('<HashName>%s</HashName>' % ('x' * 23)), 1)
        m.spooner_files_set_name_hook(HOOK())

    def test_action_guard(self):
        m = self.lib
        m.spooner_files_action(PAGE_MAPS, ACTION, 0x100)           # before any listing: refused
        self.assertEqual(m.sf_fail(), 1)
        self.put(DIR_MAPS, 'a.xml', v06_map('a', '', (0, 0, 0), []))
        m.sf_run(6)
        self.assertEqual(m.spooner_files_count(PAGE_MAPS), 4)
        m.spooner_files_action(PAGE_MAPS, ACTION, 0x101)           # index 1 with one file: refused
        self.assertEqual(m.sf_fail(), 2)
        m.spooner_files_action(PAGE_MAPS, ACTION, 0x100)           # Spawn goes into the one-slot queue
        self.assertEqual(m.sf_fail(), 2)
        m.spooner_files_action(PAGE_MAPS, ACTION, 0x100)           # the queue is taken: refused
        self.assertEqual(m.sf_fail(), 3)
        m.sf_run(2)
        self.assertEqual((m.spooner_files_map_active(), m.sf_status()), (1, b'Spawn: loading'))
        m.spooner_files_action(PAGE_MAPS, ACTION, 0x100)           # a load is running: refused (.text 0xac1ec)
        self.assertEqual(m.sf_fail(), 4)
        m.sf_run(30)
        self.assertEqual((m.spooner_files_map_active(), m.sf_status(), m.sf_fail()), (0, b'Spawn failed: no_placements', 5))
        m.sf_page(73)
        m.spooner_files_action(PAGE_MAPS, ACTION, 0x100)           # another page is open: not ours any more
        self.assertEqual(m.sf_fail(), 5)
        m.sf_page(PAGE_MAPS)

    def test_delete_is_refused_and_explained(self):
        m = self.lib
        self.put(DIR_MAPS, 'a.xml', v06_map('a', '', (0, 0, 0), []))
        m.sf_run(6)
        m.sf_cross(1)
        self.assertEqual(m.spooner_files_action(PAGE_MAPS, ACTION, 0x100), 1)   # Delete passes the guard (v0.6 .text 0xac1e0)
        m.sf_run(2)
        self.assertEqual((m.sf_status(), m.sf_fail()), (b'Delete needs an unlink request in the file service', 1))
        self.assertTrue((self.root / DIR_MAPS.lstrip('/') / 'a.xml').exists())
        m.sf_cross(0)

    # ---- Saved vehicles (XML) ----
    def car(self, model=VEHICLE_MODEL):
        """the player sits in a car the game answers with; the menu asks the native twice (guard and entry)"""
        m = self.lib
        m.sf_car(9, 8, 0x300000, 0x400000, model)
        m.sf_script_car(9, 8)
        m.sf_script_car(9, 8)

    def test_vehicles_page(self):
        m = self.lib
        m.sf_page(PAGE_VEHICLES)
        m.sf_run(4)
        self.assertEqual([r[:5] for r in self.rows(PAGE_VEHICLES)],
                         [(1, 0, ACTION, SAVE_VEHICLES, 'Save my car + attachments'), (1, 4, 0, 0, 'Cross on a build'),
                          (1, 0, ACTION, RELOAD_VEHICLES, 'Reload folder')])
        self.assertEqual((m.sf_status(), m.sf_ok()), (b'Folder is empty', 1))
        self.put(DIR_VEHICLES, 'wheels.xml', v06_build('Wheels', 'Tom', VEHICLE_MODEL, '0x%016X' % VEHICLE_MODEL))
        self.put(DIR_MAPS, 'not-here.xml', v06_map('x', '', (0, 0, 0), []))
        m.spooner_files_action(PAGE_VEHICLES, ACTION, RELOAD_VEHICLES)
        m.sf_run(8)
        self.assertEqual([(r[3], r[4], r[5]) for r in self.rows(PAGE_VEHICLES)[3:]], [(0x100, 'Wheels', 'by Tom')])
        self.assertEqual(m.spooner_files_map_file(0, C.create_string_buffer(64), 64), 0)   # only the maps page hands out files

    def test_build_needs_a_known_car(self):
        m = self.lib
        m.sf_page(PAGE_VEHICLES)
        m.sf_run(3)
        m.spooner_files_action(PAGE_VEHICLES, ACTION, SAVE_VEHICLES)
        m.sf_run(1)
        self.assertEqual((m.sf_status(), m.sf_fail(), m.sf_title(0)), (b'Get in a car first', 1, b''))
        self.car(MODEL_A)                                          # a model outside kVeh: FUN_001a863c answers -1
        m.spooner_files_action(PAGE_VEHICLES, ACTION, SAVE_VEHICLES)
        m.sf_run(1)
        self.assertEqual((m.sf_status(), m.sf_fail(), m.sf_title(1)), (b'Get in a car first', 2, b''))

    def test_build_text_and_spawn(self):
        m = self.lib
        m.sf_page(PAGE_VEHICLES)
        m.sf_run(3)
        self.car()
        self.save(name=b'Wheels', page=PAGE_VEHICLES, arg=SAVE_VEHICLES)
        self.assertEqual((m.sf_title(0), m.sf_title(1)), (b'Build name', b'Author (your name)'))
        path = self.root / DIR_VEHICLES.lstrip('/') / 'Wheels_by_Tom.xml'
        self.assertEqual(path.read_text(), v06_build('Wheels', 'Tom', VEHICLE_MODEL, '0x%016X' % VEHICLE_MODEL))
        self.assertEqual(m.sf_status(), b'Saved: Wheels_by_Tom.xml (1 entry)')
        self.assertEqual((self.rows(PAGE_VEHICLES)[3][4:6]), ('Wheels', 'by Tom'))
        # Cross on the build: the head is read and the model of the car comes back; the spawner is not wired here
        self.assertEqual(m.spooner_files_action(PAGE_VEHICLES, ACTION, 0x100), 1)
        m.sf_run(40)
        self.assertEqual((m.spooner_files_build_model(), m.sf_status(), m.sf_creates()), (VEHICLE_MODEL, b'Build car: 0x%016X' % VEHICLE_MODEL, 0))
        self.assertEqual(m.sf_wrong(), 0)


def v06_build(name, author, model, hash_name):
    """The vehicle build as the v0.6 loader's sx_text (.text 0x24f10) and sx_ent spell it: the car with indent "  ",
    then the (here empty) SpoonerAttachments block."""
    i = '  '
    out = ('<?xml version="1.0" encoding="UTF-8"?>\n'
           '<!-- Leonida Spooner vehicle build (XML_COMMUNITY.md, "Spooner maps and vehicles"). Share it: copy this file '
           'into /data/leonida/xml/spooner/vehicles/ -->\n')
    out += '<Vehicle version="1" name="%s" author="%s">\n' % (esc(name), esc(author))
    out += i + '<ModelHash>0x%016X</ModelHash>\n' % model
    out += i + '<Type>2</Type>\n' + i + '<HashName>%s</HashName>\n' % hash_name + i + '<InitialHandle>1</InitialHandle>\n'
    for tag, on in (('FrozenPos', False), ('IsVisible', True), ('IsInvincible', False), ('IsCollisionProof', False)):
        out += i + '<%s>%s</%s>\n' % (tag, 'true' if on else 'false', tag)
    out += i + '<PlayerInvisible>false</PlayerInvisible>\n' + i + '<PlayerAlpha>0</PlayerAlpha>\n'
    out += i + '<VehicleProperties neon="0">\n' + i + '</VehicleProperties>\n'
    out += i + '<Attachment isAttached="false"/>\n'
    out += '  <SpoonerAttachments>\n  </SpoonerAttachments>\n</Vehicle>\n'
    return out


# ---------------------------------------------------------------- gates -------------------------------------------------------
class Gates(unittest.TestCase):
    """The delivery gate of the port process: the verifier and the PS5 cross-compile."""

    def test_verifier_gate(self):
        out = subprocess.run([sys.executable, str(REPO / 'tools/v06_port.py'), '--verify', str(MODULE), '--elf', str(ELF)],
                             capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stderr[-2000:])
        self.assertEqual(json.loads(out.stdout[out.stdout.index('{'):])['mismatches'], [])

    def test_verifier_catches_a_wrong_native(self):
        with tempfile.TemporaryDirectory() as tmp:
            wrong = pathlib.Path(tmp) / 'spooner_files.c'
            text = MODULE.read_text()
            self.assertIn('0x6f60530u', text)
            wrong.write_text(text.replace('0x6f60530u', '0x6f60534u'))
            out = subprocess.run([sys.executable, str(REPO / 'tools/v06_port.py'), '--verify', str(wrong), '--elf', str(ELF)],
                                 capture_output=True, text=True)
            self.assertNotEqual(json.loads(out.stdout[out.stdout.index('{'):])['mismatches'], [])

    def test_cross_compile_is_clean(self):
        with tempfile.TemporaryDirectory() as tmp:
            obj = pathlib.Path(tmp) / 'spooner_files.o'
            cmd = [CLANG, '-I', str(SRC), '-target', 'x86_64-pc-freebsd12-elf', '-ffreestanding', '-fno-builtin', '-nostdlib',
                   '-fPIC', '-O2', '-std=gnu17', '-mavx2', '-mfma', '-mbmi', '-mbmi2', '-Wall', '-Wextra', '-DOL_TICK_RPC',
                   '-DOL_VO_RELAY', '-c', str(MODULE), '-o', str(obj)]
            out = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual((out.returncode, out.stderr), (0, ''), out.stderr[-2000:])
            nm = subprocess.run([str(pathlib.Path(CLANG).with_name('llvm-nm')), '-u', str(obj)], capture_output=True, text=True, check=True).stdout
            undefined = {line.split()[-1] for line in nm.splitlines() if line.strip()}
        # everything the module needs from the rest of the menu or the game side, and nothing from a C library
        self.assertEqual(undefined, {'fx_call', 'fx_coords', 'fx_native', 'fx_player', 'fx_read64', 'fx_sound_fail', 'fx_sound_ok',
                                     'fx_vec3', 'g_frame', 'g_page', 'g_rev', 'g_spoonerFreeze', 'kVeh',
                                     'map_load_begin_dir', 'map_load_status', 'ol_fs_busy', 'ol_fs_list', 'ol_fs_read',
                                     'ol_fs_write', 'ol_osk_open', 'ol_osk_poll', 'spooner_effects_count',
                                     'spooner_effects_entry'})


if __name__ == '__main__':
    unittest.main()
