"""Kleine fixtures met een andere kolomvolgorde en ongeldige invoer."""
import os
from pathlib import Path
import subprocess
import sys

os.chdir(Path(__file__).resolve().parents[1])
os.environ["TMPDIR"] = str(Path.cwd() / "build/tmp")
work = Path("build/generator")
work.mkdir(parents=True, exist_ok=True)
tsv = work / "test.tsv"
out = work / "table.c"
prefix = "ps5_handler\tnaam\tjoaat-hash\n"
rows = "0x1\ta\t0xa\n\tb\t0x3\n0\tc\t0x4\n0x2\td\t0x2\n"


def run(ok, *args):
    proc = subprocess.run([sys.executable, "tools/gen_native_table.py", "--tsv", tsv,
                           "--out", out, *args], capture_output=True, text=True)
    if (proc.returncode == 0) != ok:
        raise SystemExit(f"onverwachte exit {proc.returncode}: {proc.stderr}")


tsv.write_text(prefix + rows)
run(True)
run(True, "--check")
entries = [line for line in out.read_text().splitlines() if line.startswith("    {")]
if entries != ["    { 0x0000000000000002ull, 0x2ull },", "    { 0x000000000000000Aull, 0x1ull },"]:
    raise SystemExit("fout in formaat, selectie of sortering")
out.write_text("handmatig\n")
run(False, "--check")
for extra in ("0x1\te\t0x03", "0xG\te\t0x20", "0x1\te\t-1", "0x10000000000000000\te\t0x5"):
    tsv.write_text(prefix + rows + extra + "\n")
    run(False)
if out.read_text() != "handmatig\n":
    raise SystemExit("bestaande tabel overschreven")
print("GENERATOR OK")
