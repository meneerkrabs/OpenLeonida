#!/usr/bin/env python3
"""Minimale GDB-remote-client voor ps5debug (poort 744).

ps5debug is een GDB-stub: geen loader, maar wel volledige lees- en schrijftoegang
tot het geheugen van een proces. Daarmee kun je precies nagaan wat een loader
doet of nalaat, zonder de PS5Upload-helper.

Wat dit script doet:
    probe     handshake, packets en threadlijst opvragen
    threads   de threadlijst van het aangekoppelde proces
    read A N  N bytes vanaf adres A (hex) uitlezen
    magic A   een qword op A lezen en als CTRL-magic vergelijken

Gebruik:
    python3 tools/ps5dbg.py --host 192.168.178.73 probe
    python3 tools/ps5dbg.py read 0x9200000000 32

Het protocol is het standaard remote-serial-protocol: `$<data>#<checksum>`.
"""
from __future__ import annotations

import argparse
import socket
import sys

CTRL_MAGIC = 0x4F4C4D454E553031  # "OLMENU01": zie LeonidaLoader/source/main.c


class Gdb:
    def __init__(self, host: str, port: int = 744, timeout: float = 8.0):
        self.s = socket.create_connection((host, port), timeout=timeout)
        self.s.settimeout(timeout)
        self.buf = b""

    def close(self) -> None:
        self.s.close()

    def _recv_packet(self) -> str:
        while True:
            chunk = self.s.recv(4096)
            if not chunk:
                raise ConnectionError("ps5debug sloot de verbinding")
            self.buf += chunk
            start = self.buf.find(b"$")
            if start < 0:
                continue
            end = self.buf.find(b"#", start)
            if end < 0 or len(self.buf) < end + 3:
                continue
            data = self.buf[start + 1:end]
            self.buf = self.buf[end + 3:]
            self.s.sendall(b"+")
            return data.decode("latin-1")

    def cmd(self, payload: str) -> str:
        raw = payload.encode("latin-1")
        checksum = sum(raw) & 0xFF
        self.s.sendall(b"$" + raw + b"#" + f"{checksum:02x}".encode())
        return self._recv_packet()


def probe(g: Gdb) -> int:
    print("qSupported:", g.cmd("qSupported")[:160])
    print("why stop  :", g.cmd("?")[:80])
    print("threads   :", g.cmd("qfThreadInfo")[:200])
    print("features  :", g.cmd("qXfer:features:read:target.xml:0,ff")[:120])
    return 0


def threads(g: Gdb) -> int:
    out = g.cmd("qfThreadInfo")
    ids = out[1:].split(",") if out.startswith("m") else []
    while out.startswith("m") or out.startswith("l"):
        if not out.startswith("m"):
            break
        out = g.cmd("qsThreadInfo")
        if out.startswith("m"):
            ids += out[1:].split(",")
    print(f"{len(ids)} threads:", ", ".join(ids[:24]))
    return 0


def read(g: Gdb, addr: int, count: int) -> int:
    data = b""
    while len(data) < count:
        chunk = min(0x400, count - len(data))
        out = g.cmd(f"m{addr + len(data):x},{chunk:x}")
        if out.startswith("E"):
            print(f"2 leesfout: {out}")
            return 2
        data += bytes.fromhex(out)
    for i in range(0, len(data), 16):
        row = data[i:i + 16]
        print(f"{addr + i:012x}  {row.hex(' '):<47}  {''.join(chr(b) if 32 <= b < 127 else '.' for b in row)}")
    return 0


def magic(g: Gdb, addr: int) -> int:
    out = g.cmd(f"m{addr:x},8")
    if out.startswith("E"):
        print(f"2 leesfout: {out}")
        return 2
    value = int.from_bytes(bytes.fromhex(out), "little")
    print(f"qword op 0x{addr:x} = 0x{value:016x}  ({'CTRL_MAGIC' if value == CTRL_MAGIC else 'geen menu-magic'})")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="192.168.178.73")
    ap.add_argument("--port", type=int, default=744)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("probe")
    sub.add_parser("threads")
    r = sub.add_parser("read")
    r.add_argument("addr")
    r.add_argument("count", type=lambda v: int(v, 0))
    mg = sub.add_parser("magic")
    mg.add_argument("addr")
    a = ap.parse_args()
    g = Gdb(a.host, a.port)
    try:
        if a.cmd == "probe":
            return probe(g)
        if a.cmd == "threads":
            return threads(g)
        if a.cmd == "read":
            return read(g, int(a.addr, 0), a.count)
        return magic(g, int(a.addr, 0))
    except OSError as exc:
        print(f"2 ps5debug niet bereikbaar: {exc}")
        return 2
    finally:
        g.close()


if __name__ == "__main__":
    sys.exit(main())
