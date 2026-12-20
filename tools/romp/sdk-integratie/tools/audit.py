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
sdk, objdir, target = sys.argv[1:]
out = root / ("audit-" + sdk)
out.mkdir(exist_ok=True)
memory = ("memset", "memcpy", "memcmp", "memmove", "bcmp")


def require(ok, message):
    if not ok:
        raise SystemExit(f"FOUT: {message}")


def run(tool, *args):
    return subprocess.check_output([llvm / ("llvm-" + tool), *args], text=True)


def save(name, data):
    (out / name).write_text(data)
    return data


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


objects = sorted((root / objdir).glob("*.o"))
menu = sorted((root / "menu-obj").rglob("*.o"))
require(len(objects) == 6 and menu, "onvolledige objectset")
for obj in objects:
    header = run("readelf", "-h", obj)
    require("ELF64" in header and "X86-64" in header and re.search(r"Type:\s+REL\b", header),
            f"{obj} geen regulier ELF64 x86-64 object")
    comment = save(obj.name + ".comment", run("readelf", "-p", ".comment", obj))
    print(obj.name, obj.stat().st_size, comment.splitlines()[-1])
require(all(path.read_bytes()[:4] == b"BC\xc0\xde" for path in menu), "menu-object zonder LLVM-bitcode")
print(f"{len(menu)} LTO-menuobjecten, {len(objects)} SDK-objecten")
all_defs = strong("objects", objects + menu)
for sym in (*memory, "vise_plugin_init", "vise_plugin_shutdown", "ps5_vise_host_init",
            "ol_action_native", "ol_vise_tick"):
    require(all_defs[sym] == 1, f"ontbrekende definitie {sym}")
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
require(types <= allowed, f"nieuwe relocaties {types - allowed}")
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
