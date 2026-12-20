"""Controleer de twee ELF's en bewaar de LLVM-uitvoer per SDK."""
from collections import Counter
import os
from pathlib import Path
import re
import subprocess
import sys

os.chdir(Path(__file__).resolve().parents[1])
os.environ["TMPDIR"] = str(Path.cwd() / "build/tmp")
root = Path("build/ps5")
llvm = Path(os.environ.get("LLVM_BIN", "/opt/homebrew/opt/llvm@22/bin"))
sdk, objdir, target, link_rc = sys.argv[1:]
out = root / ("audit-" + sdk)
out.mkdir(exist_ok=True)
memory = ("memset", "memcpy", "memcmp", "memmove", "bcmp")
abi = ("vise_plugin_init", "vise_plugin_shutdown", "vise_halfhp_init", "vise_halfhp_shutdown")


def require(ok, message):
    if not ok:
        raise SystemExit(f"FOUT: {message}")


def run(tool, *args):
    return subprocess.check_output([llvm / ("llvm-" + tool), *args], text=True)


def save(name, data):
    (out / name).write_text(data)
    return data


def read_symbols(path, dynamic=False):
    raw = run("readelf", "--dyn-syms" if dynamic else "--symbols", "-W", path)
    if not dynamic and "Symbol table '.symtab'" in raw:
        raw = raw.split("Symbol table '.symtab'", 1)[1]
    rows = []
    for line in raw.splitlines():
        parts = line.split()
        if len(parts) >= 8 and parts[0].endswith(":") and parts[0][:-1].isdigit():
            rows.append(dict(value=parts[1], size=int(parts[2]), type=parts[3],
                             bind=parts[4], visibility=parts[5], index=parts[6],
                             name=parts[7].split("@", 1)[0]))
    return rows


def defined(rows, name):
    return [s for s in rows if s["name"] == name and s["index"] != "UND"]


def strong(name, files):
    data = save(name + ".defined", run("nm", "-A", "-g", "--defined-only", *files))
    counts = Counter(line.split()[-1] for line in data.splitlines()
                     if line and line.split()[-2] not in ("W", "w", "V", "v", "u"))
    duplicates = [sym for sym, n in counts.items() if n > 1]
    require(not duplicates, f"{name} dubbele symbolen {duplicates}")
    print(f"{name}: {len(counts)} sterke globale symbolen, 0 dubbel")
    return counts


def elf(path, name):
    hdr = save(name + ".headers", run("readelf", "-h", "-l", "-d", path))
    require(re.search(r"Class:\s+ELF64", hdr) and re.search(r"Type:\s+DYN", hdr)
            and re.search(r"Machine:.*X86-64", hdr), f"{path} onjuist ELF-type")
    require(not re.search(r"\b(NEEDED|INTERP)\b", hdr), f"{path} dynamische afhankelijkheid")
    entry = int(re.search(r"Entry point address:\s+(0x[0-9a-fA-F]+)", hdr)[1], 16)
    syms = save(name + ".nm", run("nm", "--defined-only", path))
    require([int(row.split()[0], 16) for row in syms.splitlines()
             if row.endswith(" menu_entry")] == [entry], f"{path} onjuist entrypoint")
    require(not save(name + ".undefined", run("nm", "--undefined-only", path)).strip(),
            f"{path} ongedefinieerde symbolen")
    strong(name, [path])
    rel = save(name + ".rel", run("readelf", "-rW", path))
    types = Counter(re.findall(r"\bR_\w+", rel))
    require(sum(types.values()) == sum(map(int, re.findall(r"contains (\d+) entr", rel))),
            f"{path} onbekende relocatie")
    print(f"{name}: {path.stat().st_size} bytes, entry=menu_entry {entry:#x}, {dict(types)}")
    sections = save(name + ".size", run("size", "-A", path))
    return set(types), syms, sections.splitlines()[1:]


def libc_check(path, syms):
    dis = save("libc.asm", run("objdump", "-d", "--disassemble-symbols=" + ",".join(memory), path))
    for symbol in memory:
        require(sum(line.endswith(" " + symbol) for line in syms.splitlines()) == 1,
                f"{symbol} niet precies eenmaal gedefinieerd")
        block = re.search(rf"^[0-9a-f]+ <{symbol}>:\n(.*?)(?=^[0-9a-f]+ <|\Z)", dis, re.M | re.S)
        require(block and block[1].strip(), f"geen disassemblage van {symbol}")
        require(not re.search(rf"\b(callq?|jmpq?)\s+.*<{symbol}>", block[1]),
                f"zelfrecursie in {symbol}")
    print("memset memcpy memcmp memmove bcmp: elk 1 definitie, geen directe zelfaanroep")


require(link_rc == "0", "PS5 link-rc ontbreekt of is ongelijk aan nul")
objects = sorted((root / objdir).glob("*.o"))
menu = sorted((root / "menu-obj").rglob("*.o"))
expected = {"ps5_vise_host.o", "ps5_vise_backend_openleonida.o", "deck_plugin.o",
            "halfhp_plugin.o", "ol_vise_glue.o", "ol_native_table_data.o",
            "ol_freestanding_libc.o", "ol_freestanding_halfhp.o"}
require({p.name for p in objects} == expected and menu, "onvolledige objectset")
report = ["Twee statische VISE plugins", "", "Globale symbolen per SDK-object", ""]
object_rows = {}
for obj in objects:
    header = run("readelf", "-h", obj)
    require("ELF64" in header and "X86-64" in header and re.search(r"Type:\s+REL\b", header),
            f"{obj} geen regulier ELF64 x86-64 object")
    comment = save(obj.name + ".comment", run("readelf", "-p", ".comment", obj))
    print(obj.name, obj.stat().st_size, comment.splitlines()[-1])
    rows = read_symbols(obj)
    object_rows[obj] = rows
    report.append(str(obj))
    for sym in rows:
        if sym["index"] != "UND" and sym["bind"] in ("GLOBAL", "WEAK"):
            report.append(f"  D {sym['name']} {sym['bind']} {sym['visibility']} size={sym['size']} address=0x{sym['value']}")
    refs = sorted({sym["name"] for sym in rows if sym["index"] == "UND" and sym["name"]})
    report.append("  U " + (", ".join(refs) if refs else "(geen)"))
    if obj.name == "halfhp_plugin.o":
        allowed_halfhp = {"getenv", "lround", "lroundf", "snprintf", "strtof",
                          "memcpy", "memset", "memmove", "memcmp", "bcmp"}
        require(set(refs) <= allowed_halfhp, f"halfhp-object onverwachte imports {set(refs)-allowed_halfhp}")
        require(not re.search(r"__cxa|__gxx|std::", run("nm", "-C", "-u", obj)),
                "halfhp C++ runtime-import")
        sections = run("readelf", "-SW", obj)
        require(not re.search(r"\.(?:init_array|fini_array|ctors)(?:\s|\.)", sections),
                "halfhp object bevat init/fini-sectie")
    report.append("")
require(all(path.read_bytes()[:4] == b"BC\xc0\xde" for path in menu), "menu-object zonder LLVM-bitcode")
print(f"{len(menu)} LTO-menuobjecten, {len(objects)} SDK-objecten")
report.append("Menu-objecten (LLVM-bitcode, llvm-nm en IR-zichtbaarheid). "
              "Geen codegrootte per definitie vóór LTO.")
menu_defined = run("nm", "-A", "-g", "--defined-only", *menu).splitlines()
menu_undefined = run("nm", "-A", "-u", *menu).splitlines()
for obj in menu:
    report.append(str(obj))
    prefix = str(obj) + ":"
    # Bitcode heeft nog geen ELF-symboolgroottes. Lees zichtbaarheid uit de IR.
    ir = run("dis", "-o", "-", obj)
    visibility = {}
    for line in ir.splitlines():
        if line.startswith("define "):
            attrs, _, symbol = line.partition("@")
            symbol = symbol.partition("(")[0]
        elif line.startswith("@"):
            symbol, _, attrs = line[1:].partition(" = ")
            attrs = attrs.split(" global ", 1)[0].split(" constant ", 1)[0]
        else:
            continue
        visibility[symbol.strip('"')] = next((v.upper() for v in ("hidden", "protected")
                                              if v in attrs.split()), "DEFAULT")
    for line in menu_defined:
        if line.startswith(prefix):
            kind, symbol = line.split()[-2:]
            report.append(f"  D {symbol} {kind} {visibility.get(symbol, 'onbekend')} size=n.v.t.(LTO)")
    report.extend("  U " + line.split()[-1] for line in menu_undefined
                  if line.startswith(prefix))
    report.append("")
all_defs = strong("objects", objects + menu)
for sym in (*memory, *abi, "ps5_vise_host_init",
            "ol_action_native", "ol_vise_tick"):
    require(all_defs[sym] == 1, f"ontbrekende definitie {sym}")
for name in abi:
    require(not any(line.split()[-1] == name for line in menu_defined if line.strip()),
            f"{name} ook in menu-bitcode gedefinieerd")
    owners = [p for p in objects if defined(object_rows[p], name)]
    require(len(owners) == 1 and len(defined(object_rows[owners[0]], name)) == 1,
            f"{name} niet precies een objectdefinitie")
    obj_sym = defined(object_rows[owners[0]], name)[0]
    require(obj_sym["visibility"] == "DEFAULT" and obj_sym["bind"] == "GLOBAL"
            and obj_sym["type"] == "FUNC",
            f"{name} objectzichtbaarheid")
require("main" not in all_defs, "testobject in menu")
for name, files in [("sdk", objects), ("menu", menu)]:
    refs = save(name + ".undefined", run("nm", "-A", "-u", *files))
    if name == "sdk":
        missing = {row.split()[-1] for row in refs.splitlines() if row} - set(all_defs)
        require(not missing, f"ontbrekende SDK-imports {missing}")
    else:
        require(re.search(r"hooks\.o:.*\bU ol_vise_tick$", refs, re.M), "tick ontbreekt in hooks.o")
    save(name + ".objects", "\n".join(str(p) for p in files) + "\n")

base = root / "LeonidaMenu_baseline.elf"
vise = root / target
allowed, _, sizes = elf(base, "baseline")
types, symbols, _ = elf(vise, "vise")
require(types <= {"R_X86_64_RELATIVE"}, f"niet-toegestane relocaties {types-{'R_X86_64_RELATIVE'}}")
require(allowed <= {"R_X86_64_RELATIVE"}, f"baseline-relocaties {allowed}")
final_symbols = read_symbols(vise)
dyn_symbols = read_symbols(vise, dynamic=True)
report.extend(["Eind-ELF ABI", ""])
for name in abi:
    final = defined(final_symbols, name)
    dynamic = defined(dyn_symbols, name)
    require(len(final) == 1 and len(dynamic) == 1, f"{name} ontbreekt of dubbel in ELF/dynsym")
    require(all(s["visibility"] == "DEFAULT" and s["bind"] == "GLOBAL"
                and s["type"] == "FUNC" for s in (final[0], dynamic[0])),
            f"{name} is niet default-zichtbaar")
    require((final[0]["value"], final[0]["size"]) == (dynamic[0]["value"], dynamic[0]["size"]),
            f"{name} verschilt tussen .symtab en .dynsym")
    report.append(f"{name} address=0x{final[0]['value']} size={final[0]['size']} visibility=DEFAULT")
report.extend(["", "Volledige .dynsym-exportlijst", ""])
report.extend(f"{s['name']} address=0x{s['value']} size={s['size']} visibility={s['visibility']}"
              for s in dyn_symbols if s["index"] != "UND" and s["name"])
report.extend(["", "Relocaties"])
relocations = save("vise.relocount", run("readelf", "-rW", vise))
counts = Counter(re.findall(r"\bR_\w+", relocations))
report.extend(f"{name} {count}" for name, count in sorted(counts.items()))
size_rows = run("size", "-A", vise).splitlines()
section = {parts[0]: int(parts[1]) for row in size_rows
           if (parts := row.split()) and len(parts) >= 2 and parts[0] in (".text", ".data", ".bss")}
base_size_rows = run("size", "-A", base).splitlines()
base_text = next(int(parts[1]) for row in base_size_rows
                 if (parts := row.split()) and len(parts) >= 2 and parts[0] == ".text")
require(set(section) == {".text", ".data", ".bss"}, "ontbrekende sectie in llvm-size")
report.extend(["", "Secties (llvm-size -A)"])
report.extend(f"{name} {section.get(name, 0)}" for name in (".text", ".data", ".bss"))
report.extend(["", f"ELF bestandsgrootte {vise.stat().st_size}",
               f"Delta baseline {vise.stat().st_size-base.stat().st_size:+d}",
               f".text delta baseline {section.get('.text', 0)-base_text:+d}",
               f"Delta eerdere enkelvoudige-plugin-ELF {vise.stat().st_size-2567320:+d}",
               f".text delta eerdere enkelvoudige-plugin-ELF {section.get('.text', 0)-592834:+d}"])
libc_check(vise, symbols)
print(f"Delta t.o.v. baseline: {vise.stat().st_size-base.stat().st_size:+d} bytes")
without = Path("build/menu-src/LeonidaMenu.elf")
if without.exists() and without.stat().st_mtime >= Path("build/menu-src/.snapshot").stat().st_mtime:
    actual = save("nodefine.size", run("size", "-A", without)).splitlines()[1:]
    require(sizes == actual, "sectieverschil zonder OL_VISE_RUNTIME")
    print("Zonder define: gelijke llvm-size -A")

reference = Path("../menu-orig-ref/LeonidaMenu.elf")
if reference.exists():
    old = save("reference.size", run("size", "-A", reference))
    def section_sizes(rows):
        return {r.split()[0]: int(r.split()[1]) for r in rows if r.startswith(".")}
    before = section_sizes(old.splitlines()[1:])
    after = section_sizes(sizes)
    print("Sectieverschillen snapshot-ELF -> baseline (bytes):",
          {k: (before.get(k), after.get(k)) for k in sorted(before.keys() | after.keys())
           if before.get(k) != after.get(k)})
(root / "symbolen-twee-plugins.txt").write_text("\n".join(report) + "\n")
