#!/usr/bin/env python3
"""Read the row metadata of the Leonida v0.6 menu image straight from its ELF.

The JSON dump the area tables were ported from only carries type/action/arg/label.
The image holds the rest. A v0.6 row is a 0x40-byte record; the first 0x38 bytes
are exactly the open MenuItem of LeonidaMenu/src/types.h, followed by a hash:

    +0x00 u8  type      0 action, 1 subpage, 2 toggle, 3 slider, 4 choice, 5 info, 6 header
    +0x01 u8  page      target page of a type-1 row
    +0x02 u8  action
    +0x03 u8  flags     on sliders: number of decimals shown (0, 1 or 2)
    +0x04 i32 arg
    +0x08 ptr label     (relocated)
    +0x10 ptr value     int32 slot behind a toggle/slider/choice (relocated, .data/.bss)
    +0x18 i32 min
    +0x1c i32 max       choice rows: count - 1
    +0x20 i32 step
    +0x24 u32 reserved  always 0 in v0.6
    +0x28 ptr names     choice rows: array of max+1 char* (relocated)
    +0x30 ptr text      info rows: char* (relocated)
    +0x38 u64 hash      label hash of some subpage rows, not part of MenuItem

The image is a shared object linked at 0 whose only relocations are RELR
(.relr.dyn): a word is a pointer if and only if its address is in the RELR set,
and since the link base is 0 the stored word is the target vaddr. Everything
after .text sits 0x1000 further in the file than in memory, so every pointer is
translated through the program headers, never used as a file offset.

Page table: 255 entries {u64 rows, u64 count} at vaddr 0xbe400, index = page id.

Usage:
    python3 tools/v06_row_metadata.py [--elf PATH] [--out parity/v06/row-metadata.json]
    python3 tools/v06_row_metadata.py --page 206          # print one page
"""
import argparse
import json
import os
import struct
import sys

DEFAULT_ELF = os.environ.get("LEONIDA_V06_ELF", os.path.expanduser("~/.hermes/cache/scratch/rea-parity/leonida06-menu.elf"))
DEFAULT_OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "parity", "v06", "row-metadata.json")

PAGE_TABLE_VADDR = 0xBE400
PAGE_COUNT = 255
ROW_SIZE = 0x40
KIND_NAMES = {0: "action", 1: "subpage", 2: "toggle", 3: "slider", 4: "choice", 5: "info", 6: "header"}
MAX_CHOICES = 4096

PT_LOAD = 1
SHT_RELR = 19


class Image:
    """The mapped view of an ELF64 little-endian shared object with RELR relocations."""

    def __init__(self, data):
        if data[:6] != b"\x7fELF\x02\x01":
            raise ValueError("not a little-endian ELF64 file")
        self.data = data
        e_phoff, e_shoff = struct.unpack_from("<QQ", data, 0x20)
        e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHHHH", data, 0x36)
        self.loads = []  # (vaddr, offset, filesz, memsz)
        for i in range(e_phnum):
            p_type, _flags, p_offset, p_vaddr, _paddr, p_filesz, p_memsz, _align = struct.unpack_from(
                "<IIQQQQQQ", data, e_phoff + i * e_phentsize)
            if p_type == PT_LOAD:
                self.loads.append((p_vaddr, p_offset, p_filesz, p_memsz))
        self.sections = []  # (name, type, addr, offset, size)
        raw = []
        for i in range(e_shnum):
            sh_name, sh_type, _fl, sh_addr, sh_offset, sh_size = struct.unpack_from(
                "<IIQQQQ", data, e_shoff + i * e_shentsize)
            raw.append((sh_name, sh_type, sh_addr, sh_offset, sh_size))
        if raw:
            stroff = raw[e_shstrndx][3]
            for sh_name, sh_type, sh_addr, sh_offset, sh_size in raw:
                end = data.index(b"\0", stroff + sh_name)
                self.sections.append((data[stroff + sh_name:end].decode("ascii"), sh_type, sh_addr, sh_offset, sh_size))
        self.relocated = set()
        for _name, sh_type, _addr, sh_offset, sh_size in self.sections:
            if sh_type == SHT_RELR:
                self.relocated |= decode_relr(data[sh_offset:sh_offset + sh_size])

    @classmethod
    def from_chunks(cls, chunks, relocated):
        """An image made of loose byte runs {vaddr: bytes} plus the set of relocated addresses.
        For tests and hex-dump excerpts: no ELF header, no sections."""
        self = cls.__new__(cls)
        self.data = b""
        self.loads = []
        self.sections = []
        for vaddr, blob in sorted(chunks.items()):
            self.loads.append((vaddr, len(self.data), len(blob), len(blob)))
            self.data += bytes(blob) + b"\0"
        self.relocated = set(relocated)
        return self

    def offset(self, vaddr):
        """File offset of a vaddr, or None when it is not file backed (.bss, unmapped)."""
        for p_vaddr, p_offset, p_filesz, _memsz in self.loads:
            if p_vaddr <= vaddr < p_vaddr + p_filesz:
                return vaddr - p_vaddr + p_offset
        return None

    def section_of(self, vaddr):
        for name, _type, addr, _offset, size in self.sections:
            if name and addr and addr <= vaddr < addr + size:
                return name
        return None

    def read(self, vaddr, size):
        off = self.offset(vaddr)
        if off is None or self.offset(vaddr + size - 1) is None:
            return None
        return self.data[off:off + size]

    def pointer(self, vaddr):
        """The pointer stored at vaddr, or None when that word carries no relocation."""
        if vaddr not in self.relocated:
            return None
        raw = self.read(vaddr, 8)
        return None if raw is None else struct.unpack("<Q", raw)[0]

    def cstring(self, vaddr):
        off = self.offset(vaddr)
        if off is None:
            return None
        limit = next(o + f for v, o, f, _m in self.loads if v <= vaddr < v + f)
        end = self.data.find(b"\0", off, limit)
        if end < 0:
            return None  # runs off the mapped bytes: not a string
        return self.data[off:end].decode("utf-8", "replace")


def decode_relr(blob):
    """Addresses named by a SHT_RELR section: an even entry is an address, an odd one a 63-bit bitmap."""
    out = set()
    where = 0
    for (entry,) in struct.iter_unpack("<Q", blob):
        if entry & 1 == 0:
            out.add(entry)
            where = entry + 8
        else:
            bits = entry >> 1
            i = 0
            while bits:
                if bits & 1:
                    out.add(where + i * 8)
                bits >>= 1
                i += 1
            where += 63 * 8
    return out


def parse_row(image, vaddr):
    """One 0x40-byte row record at vaddr as a dict (see the module docstring for the layout)."""
    rec = image.read(vaddr, ROW_SIZE)
    if rec is None:
        raise ValueError("row at 0x%x is not file backed" % vaddr)
    kind, page, action, flags, arg = struct.unpack_from("<BBBBi", rec, 0)
    vmin, vmax, step, reserved = struct.unpack_from("<iiiI", rec, 0x18)
    label_ptr = image.pointer(vaddr + 0x08)
    value_ptr = image.pointer(vaddr + 0x10)
    names_ptr = image.pointer(vaddr + 0x28)
    text_ptr = image.pointer(vaddr + 0x30)
    row = {
        "struct": "0x%x" % vaddr,
        "kind": kind,
        "kind_name": KIND_NAMES.get(kind, "?"),
        "target_page": page,
        "action": action,
        "flags": flags,
        "arg": arg,
        "label": image.cstring(label_ptr) if label_ptr is not None else None,
        "value": None if value_ptr is None else "0x%x" % value_ptr,
        "value_section": None if value_ptr is None else image.section_of(value_ptr),
        "min": vmin,
        "max": vmax,
        "step": step,
        "reserved": reserved,
        "hash": "0x%x" % struct.unpack_from("<Q", rec, 0x38)[0],
        "choices": None,
        "choices_status": None,
        "text": None,
    }
    if value_ptr is not None and image.offset(value_ptr) is not None:
        row["value_initial"] = struct.unpack("<i", image.read(value_ptr, 4))[0]
    if text_ptr is not None:
        row["text_ptr"] = "0x%x" % text_ptr
        row["text_section"] = image.section_of(text_ptr)
        row["text"] = image.cstring(text_ptr)
    if kind == 4:
        row.update(read_choices(image, names_ptr, vmax))
    return row


def read_choices(image, names_ptr, vmax):
    """The max+1 strings of a choice row. choices_status tells where the list lives:
    'static'  every slot is a relocated pointer to a file-backed string in a read-only section;
    'dynamic' the array or a slot is not initialised in the file (filled at run time);
    'none'    the row has no names pointer."""
    if names_ptr is None:
        return {"choices": None, "choices_status": "none", "choices_evidence": "names field carries no relocation"}
    out = {"names": "0x%x" % names_ptr, "names_section": image.section_of(names_ptr)}
    count = vmax + 1
    if count <= 0 or count > MAX_CHOICES:
        out.update(choices=None, choices_status="dynamic", choices_evidence="max %d is not a static count" % vmax)
        return out
    if image.offset(names_ptr) is None:
        out.update(choices=None, choices_status="dynamic",
                   choices_evidence="names array at 0x%x is in %s (no file bytes)" % (names_ptr, out["names_section"]))
        return out
    strings = []
    for i in range(count):
        slot = names_ptr + i * 8
        target = image.pointer(slot)
        text = None if target is None else image.cstring(target)
        if text is None:
            out.update(choices=None, choices_status="dynamic",
                       choices_evidence="slot %d at 0x%x holds no relocated string pointer" % (i, slot))
            return out
        strings.append(text)
    out.update(choices=strings, choices_status="static")
    if out["names_section"] not in (".data.rel.ro", ".rodata"):
        out["choices_evidence"] = "array is in writable %s: v0.6 may rewrite it at run time" % out["names_section"]
    return out


def read_pages(image):
    """{page id: [rows]} for every page of the static page table (dynamic pages have no rows pointer)."""
    pages = {}
    for page in range(PAGE_COUNT):
        entry = PAGE_TABLE_VADDR + page * 16
        rows_ptr = image.pointer(entry)
        if rows_ptr is None:
            continue
        count = struct.unpack("<Q", image.read(entry + 8, 8))[0]
        if count > 4096:
            raise ValueError("page %d: implausible row count %d" % (page, count))
        pages[page] = [dict(parse_row(image, rows_ptr + i * ROW_SIZE), row=i) for i in range(count)]
    return pages


def build(elf_path):
    with open(elf_path, "rb") as fh:
        image = Image(fh.read())
    pages = read_pages(image)
    kinds = {}
    status = {}
    for rows in pages.values():
        for row in rows:
            kinds[row["kind_name"]] = kinds.get(row["kind_name"], 0) + 1
            if row["kind"] == 4:
                status[row["choices_status"]] = status.get(row["choices_status"], 0) + 1
    return {
        "source": os.path.basename(elf_path),
        "row_size": ROW_SIZE,
        "page_table": "0x%x" % PAGE_TABLE_VADDR,
        "relocations": len(image.relocated),
        "summary": {"pages": len(pages), "rows": sum(len(r) for r in pages.values()),
                    "kinds": kinds, "choice_lists": status},
        "pages": {str(page): rows for page, rows in sorted(pages.items())},
    }


def describe(row):
    extra = ""
    if row["kind"] == 3:
        extra = " min=%d max=%d step=%d decimals=%d" % (row["min"], row["max"], row["step"], row["flags"])
    elif row["kind"] == 4:
        if row["choices_status"] == "static":
            extra = " max=%d %s" % (row["max"], json.dumps(row["choices"], ensure_ascii=False))
        else:
            extra = " max=%d %s: %s" % (row["max"], row["choices_status"], row.get("choices_evidence"))
    elif row["kind"] == 5:
        extra = " text=%r (%s)" % (row["text"], row.get("text_section"))
    return "%3d %s %-7s act=%d arg=%d %r%s" % (
        row["row"], row["struct"], row["kind_name"], row["action"], row["arg"], row["label"], extra)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Read the row metadata of the Leonida v0.6 menu image from its ELF.")
    ap.add_argument("--elf", default=DEFAULT_ELF)
    ap.add_argument("--out", default=DEFAULT_OUT, help="JSON to write ('-' = do not write)")
    ap.add_argument("--page", type=int, action="append", help="print the rows of this v0.6 page (repeatable)")
    args = ap.parse_args(argv)
    doc = build(args.elf)
    if args.out != "-":
        with open(args.out, "w", encoding="utf-8") as fh:
            json.dump(doc, fh, indent=1, ensure_ascii=False)
            fh.write("\n")
    for page in args.page or []:
        rows = doc["pages"].get(str(page))
        print("page %d: %s" % (page, "dynamic (no static rows)" if rows is None else "%d rows" % len(rows)))
        for row in rows or []:
            print(describe(row))
    print(json.dumps(doc["summary"], sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
