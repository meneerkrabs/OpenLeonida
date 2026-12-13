#!/usr/bin/env python3
"""Stuur een payload naar elfldr op de console, zonder de PS5Upload-engine.

elfldr luistert op poort 9021 en laadt een payload zodra de schrijfkant sluit
(EOF). Dat is hetzelfde protocol dat tools/leonida-watch/leonida-watch.c op de
console gebruikt; dit script doet het vanaf de Mac.

Gebruik:
    python3 tools/send_loader.py --dry-run
    python3 tools/send_loader.py --host 192.168.178.73

Let op: de loader weigert zelf als er al een loader de lock houdt
(/data/leonida/loader.lock) en hij vervangt geen menu die al in het spel zit
(CTRL_MAGIC). Draai dus pas als het spel vers start.
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import socket
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_ELF = ROOT / "LeonidaLoader" / "LeonidaLoader.elf"


def send(host: str, port: int, data: bytes, chunk: int = 64 * 1024) -> int:
    s = socket.create_connection((host, port), timeout=15)
    try:
        s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        sent = 0
        while sent < len(data):
            sent += s.send(data[sent:sent + chunk])
        s.shutdown(socket.SHUT_WR)  # EOF: hier wacht elfldr op
        try:                        # elfldr antwoordt soms met een korte regel
            s.settimeout(5)
            reply = s.recv(256)
        except socket.timeout:
            reply = b""
        if reply:
            sys.stderr.write("elfldr: " + reply.decode("utf-8", "replace").strip() + "\n")
        return sent
    finally:
        s.close()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="192.168.178.73")
    ap.add_argument("--port", type=int, default=9021)
    ap.add_argument("--elf", type=pathlib.Path, default=DEFAULT_ELF)
    ap.add_argument("--dry-run", action="store_true", help="alleen tonen wat er verstuurd zou worden")
    a = ap.parse_args()
    if not a.elf.is_file():
        print(f"2 payload ontbreekt: {a.elf}")
        return 2
    data = a.elf.read_bytes()
    print(f"payload {a.elf.name}  {len(data)} byte  sha256 {hashlib.sha256(data).hexdigest()[:16]}")
    print(f"doel    {a.host}:{a.port}")
    if a.dry_run:
        print("proefstand: niets verstuurd")
        return 0
    t0 = time.time()
    try:
        n = send(a.host, a.port, data)
    except OSError as exc:
        print(f"2 verzenden mislukt: {exc}")
        return 2
    print(f"0 {n} byte verstuurd in {time.time() - t0:.1f} s, EOF gegeven")
    return 0


if __name__ == "__main__":
    sys.exit(main())
