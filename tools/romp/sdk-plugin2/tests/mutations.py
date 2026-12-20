"""Mutanten tellen alleen bij een gefaalde orakelcontrole of de bedoelde linkfout."""
import os
from pathlib import Path
import re
import shutil
import subprocess

os.chdir(Path(__file__).resolve().parents[1])
os.environ["TMPDIR"] = str(Path.cwd() / "build/tmp")
table = "ol_native_table_data.c"
adapter = "ps5_vise_backend_openleonida.c"
glue = "ol_vise_glue.c"
first, second = [line for line in (Path("src") / table).read_text().splitlines()
                 if line.startswith("    { 0x")][:2]
address = re.search(r", (0x[0-9a-f]+)ull", first)[1]
mutations = [
    ("handler", table, first, first.replace(address, hex(int(address, 16) + 1))),
    ("sortering", table, first + "\n" + second, second + "\n" + first),
    ("lookup", adapter, "lo = 0, hi = table->count", "lo = 1, hi = table->count"),
    ("slots", glue, "bits(x), bits(y)", "bits(y), bits(x)"),
    ("transport", adapter, "if (result < 0)", "if (result < 0) result = 1;\n    if (result < 0)"),
    ("deny", glue, "return hash == UINT64_C(0x5CE1AA79C886F927) || hash == UINT64_C(0xAEF704E212175383);",
     "(void)hash; return 0;"),
    ("vector", glue, "slots[2] | (slots[3] << 32)", "slots[3] | (slots[2] << 32)"),
    ("memmove", "ol_freestanding_libc.c", "void *memmove(", "void *removed_memmove("),
]
multi_mutations = [
    ("volgorde", glue, "for (unsigned i = 0; i < OL_PLUGIN_COUNT; ++i)",
     "for (unsigned i = OL_PLUGIN_COUNT; i-- > 0;)"),
    ("masker", glue, " & ~config->plugin_disable", ""),
    ("shutdown", glue, "vise_halfhp_init, vise_halfhp_shutdown", "vise_halfhp_init, vise_plugin_shutdown"),
    ("afmelden", "halfhp_plugin.cpp", "(void)g.host.unregister_tick(g.tick);", "(void)g.tick;"),
]
multi_names = {m[0] for m in multi_mutations}
mutations.extend(multi_mutations)
caught = 0
for name, filename, old, new in mutations:
    directory = Path("build/mut") / name
    directory.mkdir(exist_ok=True)
    for folder in ("include", "src", "vendor", "tests", "tools", "data", "patches"):
        shutil.copytree(folder, directory / folder, dirs_exist_ok=True, copy_function=shutil.copyfile)
    shutil.copyfile("Makefile.integration", directory / "Makefile.integration")
    target = directory / "src" / filename
    text = target.read_text()
    if text.count(old) != 1:
        raise SystemExit(f"{name}: mutatiepunt niet uniek")
    target.write_text(text.replace(old, new))
    link = name == "memmove"
    goal = "ps5-linkcheck" if link else "multi-only" if name in multi_names else "integration-only"
    env = os.environ.copy()
    env["MENU_SRC"] = os.path.relpath(env.get("MENU_SRC", "../menu-orig"), directory)
    env["TMPDIR"] = str(directory.resolve() / "build/tmp")
    (directory / "build/tmp").mkdir(parents=True, exist_ok=True)
    result = subprocess.run(["make", "-s", "-f", "Makefile.integration", goal,
                             "MENU_SRC=" + env["MENU_SRC"]], cwd=directory, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    (directory / "result.log").write_text(result.stdout)
    if link:
        expected = "undefined symbol: memmove" in result.stdout
    elif name in multi_names:
        match = re.search(r"MULTI CHECKS: (\d+)/(\d+)", result.stdout)
        expected = match and int(match[1]) < int(match[2]) and "MULTI FAIL" in result.stdout
    else:
        match = re.search(r"INTEGRATION CHECKS: (\d+)/(\d+)", result.stdout)
        expected = match and int(match[1]) < int(match[2]) and "FAIL line" in result.stdout
    if result.returncode and expected:
        caught += 1
        print(f"{name}: gedetecteerd")
    else:
        print(f"{name}: NIET aangetoond, zie {directory}/result.log")
print(f"MUTATIONS: caught {caught}/{len(mutations)}")
raise SystemExit(caught != len(mutations))
