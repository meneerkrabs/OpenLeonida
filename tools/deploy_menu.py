#!/usr/bin/env python3
"""Zet een nieuwe OpenLeonida-loader op de PS5, of herstel de vorige.

Elke stap volgt de volgorde die op 2026-12-12 op de console is uitgewerkt (zie
skill gta6-ps5-openleonida, references/deploy-en-herstel.md):

  1. bestaande loader back-uppen
  2. de bewaker pauzeren met .off (anders stuurt hij tijdens de wissel)
  3. de nieuwe loader uploaden en de hash op de console teruglezen
  4. het spel herstarten en de oude payload stoppen (er kan er maar een lopen)
  5. de nieuwe loader sturen
  6. wachten tot menu_status met een nonce antwoordt
  7. de bewaker weer aanzetten

Zonder --apply gebeurt alleen het leeswerk: verbinding, huidige loader, hash, menu-status.
Gebruik: python3 tools/deploy_menu.py --elf <loader.elf> [--manifest <build-manifest.json>] [--console 192.168.1.50] [--apply]
"""
import argparse
import os
import hashlib
import json
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

ENGINE = "http://127.0.0.1:19113/mcp"
LOADER_PATH = "/data/ps5_autoloader/openleonida-loader.elf"
WATCHER_OFF = "/data/ps5_autoloader/openleonida-watch.off"
WATCHER_LOG = "/data/ps5_autoloader/openleonida-watch.log"
GAME = "PPSA38500"
NONCE = "a" * 32


def rpc(method, params, timeout=120):
    body = json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": params}).encode()
    req = urllib.request.Request(ENGINE, data=body, headers={
        "Content-Type": "application/json",
        "Accept": "application/json, text/event-stream",
    })
    with urllib.request.urlopen(req, timeout=timeout) as f:
        return json.load(f)


def call(name, console=None, tout=300, **args):
    arguments = dict(args)
    if console:
        arguments["console"] = console
    r = rpc("tools/call", {"name": name, "arguments": arguments}, tout)
    res = r["result"]
    if res.get("structuredContent"):
        return res["structuredContent"]
    text = [c["text"] for c in res.get("content", []) if c.get("type") == "text"]
    return {"text": text[0] if text else ""}


def verify_release(elf, manifest=None):
    """Controleer loader + menu + header tegen het manifest van dezelfde build."""
    elf = Path(elf).resolve()
    manifest = Path(manifest).resolve() if manifest else elf.parent.parent / "build-manifest.json"
    root = manifest.parent
    p = subprocess.run([
        sys.executable, str(Path(__file__).with_name("check_loader_blob.py")),
        "--loader", str(elf),
        "--menu", str(root / "LeonidaMenu" / "LeonidaMenu.elf"),
        "--header", str(root / "LeonidaLoader" / "build" / "menu_syms.h"),
        "--verify-manifest", str(manifest),
    ], capture_output=True, text=True)
    return p.returncode == 0, (p.stdout + p.stderr).strip()


BRIDGE = "/data/openleonida-menu-rpc/"


def menu_status(console):
    """De menu hangt aan de loader-bestandsbrug, niet aan de engine, en eist een nonce.

    Zonder nonce antwoordt de menu "Invalid challenge or menu not active", wat niet te
    onderscheiden is van een dode menu. Daarom gaat er altijd een nonce mee.
    """
    rid = int.from_bytes(hashlib.sha256(str(time.time()).encode()).digest()[:4], "little")
    q = json.dumps({"jsonrpc": "2.0", "id": rid, "method": "tools/call",
                    "params": {"name": "menu_status", "arguments": {"nonce": NONCE}}})
    try:
        call("files_write", console, path=BRIDGE + "request", text=q)
        for _ in range(40):
            time.sleep(0.25)
            try:
                raw = call("files_read", console, path=BRIDGE + "response", max_bytes=4096).get("text", "")
            except Exception:
                continue
            try:
                r = json.loads(raw)
            except ValueError:
                continue
            if isinstance(r, dict) and r.get("id") == rid:
                res = r.get("result") or {}
                return ((res.get("content") or [{}])[0].get("text") or "leeg")
    except Exception as e:
        return f"geen antwoord: {type(e).__name__} {e}"[:90]
    return "geen antwoord: geen respons binnen 10 s"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--elf", help="loader-ELF op deze Mac")
    ap.add_argument("--manifest", help="build-manifest.json van dezelfde build; standaard naast het ELF-paar")
    ap.add_argument("--console", default="192.168.178.73")
    ap.add_argument("--apply", action="store_true", help="ook echt uitvoeren")
    ap.add_argument("--rollback", help="zet deze loader op de console terug in plaats van een nieuwe")
    ap.add_argument("--restart-game", action="store_true",
                    help="het spel eerst stoppen en opnieuw starten; standaard blijft het spel draaien")
    ap.add_argument("--grace-close", action="store_true",
                    help="bij --restart-game: eerst netjes sluiten via de titel-stop van de engine")
    a = ap.parse_args()
    if a.elf and not a.rollback:
        ok, detail = verify_release(a.elf, a.manifest)
        print("releasecontrole:", detail.splitlines()[-1] if detail else "ok", file=sys.stderr)
        if not ok:
            print("paarcontrole geweigerd: deploy gestopt vóór consoleactie", file=sys.stderr)
            return 2
    if a.apply and (Path.home() / '.config/openleonida/maintenance-hold').exists():
        ap.error('maintenance-hold: installatie geblokkeerd tijdens stabiliteitscontrole')
    c = a.console

    print("engine:", call("engine_status").get("text", "")[:120])
    cur = call("files_stat", c, path=LOADER_PATH)
    print("loader nu:", cur.get("size"), "bytes, mtime", cur.get("mtime"))
    print("menu nu:", menu_status(c)[:100])

    if not a.apply:
        if a.elf:
            local = open(a.elf, "rb").read()
            print("nieuw:", len(local), "bytes, blake3", hashlib.blake2b(local, digest_size=32).hexdigest()[:16])
        print("\nproefstand: niets uitgevoerd. Voeg --apply toe om te deployen.")
        return 0

    stamp = time.strftime("%Y%m%d-%H%M%S")
    backup = f"{LOADER_PATH}.bak-{stamp}"

    print("1. back-up naar", backup)
    print("  ", call("files_copy", c, wait_s=120, overwrite=False, **{"from": LOADER_PATH, "to": backup}).get("ok"))

    print("2. bewaker pauzeren")
    call("files_write", c, path=WATCHER_OFF, text=f"deploy {stamp}\n")

    source = a.rollback or a.elf
    if not source:
        print("geen --elf en geen --rollback: stop")
        return 2
    if a.rollback:
        print("3. rollback: console-kopie terugzetten:", a.rollback)
        print("  ", call("files_copy", c, wait_s=180, overwrite=True,
                         **{"from": a.rollback, "to": LOADER_PATH}).get("ok"))
    else:
        print("3. uploaden:", source)
        job = call("upload_file", c, tout=900, src=source, dest=LOADER_PATH)
        if not job.get("job_id"):
            print("   upload gaf geen job_id:", job)
            return 2
        call("jobs_wait", c, tout=900, job_id=job["job_id"], timeout_s=600)

    # De upload is een achtergrondjob: meteen statsen geeft nog de oude grootte.
    want = os.path.getsize(a.rollback or source)
    after = call("files_stat", c, path=LOADER_PATH)
    for _ in range(30):
        if after.get("size") == want:
            break
        time.sleep(5)
        after = call("files_stat", c, path=LOADER_PATH)
    print("   op de console:", after.get("size"), "bytes (verwacht", want, ")")
    remote_hash = call("files_hash", c, path=LOADER_PATH).get("hash")
    if a.elf:
        local = open(a.elf, "rb").read()
        print("   console-hash:", (remote_hash or "")[:16], "| lokaal sha256:", hashlib.sha256(local).hexdigest()[:16],
              "(de engine hasht met blake3; vergelijk de grootte)")

    # Het spel blijft standaard draaien. Een titel hard stoppen zet het foutscherm van de console
    # aan (SceCdlgApp) en dan start het spel daarna niet meer door: dat is op 12/13-2026 precies
    # misgegaan. Alleen de menu-payload wordt weggehaald, want die houdt het ene injectieslot bezet.
    procs = call("processes_list", c).get("processes", [])
    game_up = any(p.get("comm") == "eboot.bin" for p in procs)
    crash = any(p.get("comm") == "SceCdlgApp" for p in procs)
    if crash:
        print("   LET OP: het foutscherm van de console staat open (SceCdlgApp).")
        print("   Dat venster moet op de console weg (één keer OK), anders start het spel niet door.")
    print("4. menu-payload vrijmaken")
    if a.restart_game:
        if a.grace_close:
            print("  netjes sluiten:", call("games_stop", c, title_id=GAME).get("stopped"))
        else:
            print("  stop:", call("games_stop", c, title_id=GAME).get("stopped"))
        time.sleep(8)
    for p in call("processes_list", c).get("processes", []):
        if p.get("comm") == "payload.elf" and (p.get("memory_mib") or 0) > 5:
            print("   oude payload stoppen:", p["pid"], call("processes_kill", c, pid=p["pid"]).get("ok"))
    if a.restart_game or not game_up:
        print("  start:", call("games_launch", c, title_id=GAME).get("ok"))
        print("   wachten tot het spel in de wereld staat (de loader haakt daar pas aan)")
        time.sleep(60)
    else:
        print("   het spel draait al; geen herstart nodig")

    print("5. loader sturen")
    print("  ", call("payloads_send", c, tout=600, port=9021,
                      path=source if not a.rollback else backup).get("status"))

    print("6. wachten op de menu (nonce verplicht)")
    # Ongeveer drie minuten na een spelstart komt de menu pas op: de loader probeert
    # opnieuw tot het spel in de wereld staat. Korter wachten leest als "menu kapot".
    ready = False
    for i in range(14):
        time.sleep(20)
        st = menu_status(c)
        print(f"   {20 * (i + 1):3d}s {st[:90]}")
        if "menu_ready=true" in st:
            ready = True
            break

    print("7. bewaker weer aan")
    call("files_delete", c, path=WATCHER_OFF)

    if not ready:
        print("\nDe menu kwam niet op. Zet de back-up terug met --rollback", backup)
        print("en lees", WATCHER_LOG, "voor `loader gone after`-regels.")
        return 1
    print("\nmenu draait")
    return 0


if __name__ == "__main__":
    sys.exit(main())
