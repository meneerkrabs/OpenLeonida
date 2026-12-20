"""Kopieer alleen de menubronnen. Pas patches uitsluitend op de bouwkopie toe."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys

os.chdir(Path(__file__).resolve().parents[1])
os.environ["TMPDIR"] = str(Path.cwd() / "build/tmp")
src = Path(sys.argv[1]).resolve()
files = [src / item for item in ("Makefile", "menu.ld", "check.sh", "SNAPSHOT.txt") if (src / item).is_file()]
files += sorted(p for p in (src / "src").rglob("*") if p.is_file())
patches = sorted(Path("patches").glob("*.patch"))

def fingerprint(paths, base):
    digest = hashlib.sha256()
    for path in paths:
        digest.update(str(path.relative_to(base)).encode() + b"\0" + hashlib.sha256(path.read_bytes()).digest())
    return digest.hexdigest()


def snapshot(dest):
    paths = [dest / p.relative_to(src) for p in files if p.parent == src]
    paths += sorted(p for p in (dest / "src").rglob("*") if p.is_file())
    return fingerprint(paths, dest)


for dest, changes in [(Path("build/menu-baseline"), []), (Path("build/menu-src"), patches)]:
    source_hash = fingerprint(files, src) + fingerprint(changes, Path("patches"))
    stamp = dest / ".snapshot"
    if stamp.exists() and all((dest / p.relative_to(src)).is_file() for p in files):
        if stamp.read_text() == source_hash + snapshot(dest):
            continue
    if (dest / "src").is_dir():
        shutil.rmtree(dest / "src")
    for path in files:
        target = dest / path.relative_to(src)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, target)
    for path in changes:
        subprocess.run(["patch", "-s", "-p1", "-i", str(path.resolve())], cwd=dest, check=True)
    stamp.write_text(source_hash + snapshot(dest))
