"""Vergelijk compilerstempels, bytes en ongedefinieerde namen per object."""
from pathlib import Path
import os
import subprocess

os.chdir(Path(__file__).resolve().parents[1])
os.environ["TMPDIR"] = str(Path.cwd() / "build/tmp")
root = Path("build/ps5")


def imports(sdk):
    result = {}
    audit = root / ("audit-" + sdk)
    for line in (audit / "sdk.undefined").read_text().splitlines():
        obj, symbol = line.split()[0], line.split()[-1]
        result.setdefault(Path(obj.rstrip(":")).name, []).append(symbol)
    return result


left = imports("installed")
right = imports("bronboom")
lines = []
for obj in sorted((root / "obj").glob("*.o")):
    second = root / "obj_bronboom" / obj.name
    rc = subprocess.run(["cmp", "-s", obj, second]).returncode
    if rc not in (0, 1):
        raise SystemExit("cmp mislukt")
    a, b = sorted(left.get(obj.name, [])), sorted(right.get(obj.name, []))
    lines.append(f"{obj.name}: {obj.stat().st_size}/{second.stat().st_size} B, "
                 f"cmp={rc}, nm -u {'gelijk' if a == b else 'verschilt'}: {a} / {b}")
report = "\n".join(lines) + "\n"
(root / "sdk-vergelijking.txt").write_text(report)
print(report, end="")
