#!/usr/bin/env python3
"""Zet de actuele broncode in de privé-repo meneerkrabs/OpenLeonida en push naar main.

Waarom dit bestaat: subagents en de nachtbatches schrijven hun voortgang lokaal weg
(in ~/projects/openleonida-mcp en ~/projects/openleonida-port). De repo liep daardoor
uren achter. Dit script draait als cron-taak zonder LLM en werkt alleen bij:

  * een schone checkout van ~/projects/OpenLeonida op main
  * alleen broncode, tests, tools en mcp (geen ELF's, dumps, logs, bewijs)
  * paden gesaneerd: /Users/sander -> /path/to/home (zoals de bestaande snapshot)

Exitcodes: 0 = niets te doen of gepusht, 1 = overgeslagen/geweigerd, 2 = fout.
"""
from __future__ import annotations

import datetime as dt
import os
import shutil
import subprocess as sp
import sys
from pathlib import Path

HOME = Path.home()
DEST = HOME / "projects" / "OpenLeonida"
SOURCES = [HOME / "projects" / "openleonida-mcp", HOME / "projects" / "openleonida-port"]
# alleen deze mappen/patronen worden gesynchroniseerd
SCOPE = ["LeonidaMenu/src", "LeonidaMenu/tests", "LeonidaLoader/source", "mcp", "tools"]
SKIP_SUFFIX = {".elf", ".bin", ".o", ".d", ".pyc", ".log", ".jsonl", ".jpg", ".png", ".pkg", ".rpf", ".zip"}
SKIP_PARTS = {"build", "__pycache__", "evidence", "rollback", "controles", "rondes", "raw", ".git"}
MAX_FILES = 4000


def git(*args: str, cwd: Path = DEST, env: dict | None = None) -> str:
    cmd = [
        "git",
        "-c", "core.hooksPath=/dev/null",
        "-c", "credential.helper=",
        "-c", "credential.helper=!/opt/homebrew/bin/gh auth git-credential",
        *args,
    ]
    return sp.check_output(cmd, cwd=cwd, env=env, stderr=sp.PIPE, timeout=120, text=True).strip()


def sanitise(text: str) -> str:
    return text.replace(str(HOME), "/path/to/home")


def wanted(rel: Path) -> bool:
    if rel.parts[:2] == ("tools", "romp"):
        return False
    if any(part in SKIP_PARTS for part in rel.parts):
        return False
    if rel.suffix.lower() in SKIP_SUFFIX:
        return False
    return True


def collect() -> dict[Path, Path]:
    """rel-pad in de repo -> bronbestand (nieuwste bron wint)."""
    found: dict[Path, Path] = {}
    for src in SOURCES:
        if not src.is_dir():
            continue
        for sub in SCOPE:
            root = src / sub
            if not root.is_dir():
                continue
            for path in root.rglob("*"):
                if not path.is_file():
                    continue
                rel = path.relative_to(src)
                if not wanted(rel):
                    continue
                prev = found.get(rel)
                if prev is None or path.stat().st_mtime > prev.stat().st_mtime:
                    found[rel] = path
                if len(found) > MAX_FILES:
                    raise SystemExit("2 te veel bestanden, stop")
    return found


def main() -> int:
    if not (DEST / ".git").is_dir():
        print("1 geen checkout van OpenLeonida")
        return 1
    if git("branch", "--show-current") != "main":
        print("1 checkout staat niet op main")
        return 1
    dirty = git("status", "--porcelain", "--untracked-files=all")
    if dirty:
        print("1 checkout heeft lokale wijzigingen, niet aangeraakt:")
        print(dirty[:500])
        return 1

    written: list[str] = []
    for rel, src in sorted(collect().items()):
        target = DEST / rel
        data = src.read_text(encoding="utf-8", errors="replace")
        data = sanitise(data)
        if target.exists() and target.read_text(encoding="utf-8", errors="replace") == data:
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(data, encoding="utf-8")
        written.append(str(rel))

    if not written:
        print("0 niets gewijzigd")
        return 0

    stamp = dt.datetime.now().strftime("%d-%m %H:%M")
    summary = ", ".join(sorted({w.split("/")[0] + "/" + w.split("/")[-1] for w in written})[:8])
    git("add", "-A")
    git("commit", "-m", f"Voortgang subagents en batches {stamp}", "-m",
        f"{len(written)} bestand(en): {summary}")
    try:
        git("push", "origin", "HEAD:main")
    except sp.CalledProcessError:
        # iemand anders pushte intussen: een keer rebasen en opnieuw proberen
        git("fetch", "origin", "main")
        git("rebase", "origin/main")
        git("push", "origin", "HEAD:main")
    head = git("rev-parse", "--short", "HEAD")
    print(f"0 gepusht {head} ({len(written)} bestand(en))")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except sp.CalledProcessError as exc:  # type: ignore[attr-defined]
        print(f"2 git faalde: {exc}")
        sys.exit(2)
