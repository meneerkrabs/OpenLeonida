#!/usr/bin/env python3
"""Fingerprint explicitly selected local build files; never execute them."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import zlib


ROLES = ("menu", "loader")
CHUNK_SIZE = 1024 * 1024
MAX_SIZE = 128 * CHUNK_SIZE


def signature(info):
    return (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def fingerprint(path):
    before = path.stat()
    if not stat.S_ISREG(before.st_mode):
        raise OSError("not a regular file")
    if before.st_size == 0:
        raise OSError("empty artifact")
    if before.st_size > MAX_SIZE:
        raise OSError("artifact exceeds the 128 MiB limit")

    sha = hashlib.sha256()
    crc = size = 0
    # Nonblocking open also avoids hanging if the path becomes a FIFO after stat().
    with open(path, "rb", buffering=0,
              opener=lambda name, flags: os.open(name, flags | getattr(os, "O_NONBLOCK", 0))) as artifact:
        opened = os.fstat(artifact.fileno())
        if not stat.S_ISREG(opened.st_mode) or signature(before) != signature(opened):
            raise OSError("artifact changed before reading")
        while size < before.st_size:
            chunk = artifact.read(min(CHUNK_SIZE, before.st_size - size))
            if not chunk:
                break
            sha.update(chunk)
            crc = zlib.crc32(chunk, crc)
            size += len(chunk)
        if size != before.st_size or signature(before) != signature(path.stat()):
            raise OSError("artifact changed while reading")
    return {"name": path.name, "bytes": size, "sha256": sha.hexdigest(),
            "crc32": f"{crc:08x}"}


def references(parser, args, role):
    sha = getattr(args, f"{role}_expected_sha256")
    file_stat = getattr(args, f"{role}_file_stat")
    if getattr(args, role) is None and (sha is not None or file_stat is not None):
        parser.error(f"{role} references require --{role}")
    result = {}
    if sha is not None:
        if not re.fullmatch(r"[0-9a-fA-F]{64}", sha):
            parser.error(f"--{role}-expected-sha256: invalid SHA-256 (want 64 hex digits)")
        result["sha256"] = sha.lower()
    if file_stat is not None:
        size_text, crc_text = file_stat
        if not re.fullmatch(r"[0-9]{1,20}", size_text):
            parser.error(f"--{role}-file-stat: invalid byte count (want unsigned decimal)")
        if re.fullmatch(r"0[xX][0-9a-fA-F]{1,8}", crc_text):
            crc = int(crc_text, 16)
        elif re.fullmatch(r"[0-9]{1,10}", crc_text) and int(crc_text) <= 0xffffffff:
            crc = int(crc_text)
        else:
            parser.error(f"--{role}-file-stat: invalid CRC32 (want uint32 decimal or 0x hex)")
        result.update(bytes=int(size_text), crc32=f"{crc:08x}")
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(
        description=__doc__, allow_abbrev=False,
        epilog="Only nonempty regular files up to 128 MiB are accepted. "
               "Labels are supplied by the caller; checks do not prove role, provenance, or on-device execution. "
               "On mismatch or file error, exit 1 without a manifest; on invalid arguments, exit 2.",
    )
    for role in ROLES:
        parser.add_argument(f"--{role}", type=Path, help=f"local {role} artifact")
        parser.add_argument(f"--{role}-expected-sha256", metavar="HEX", help="full SHA-256 reference")
        parser.add_argument(f"--{role}-file-stat", nargs=2, metavar=("BYTES", "CRC32"),
                            help="file-stat reference: decimal bytes, CRC32 as decimal or 0x hex")
    args = parser.parse_args(argv)
    expected = {role: references(parser, args, role) for role in ROLES}
    if not (args.menu or args.loader):
        parser.error("provide --menu and/or --loader")
    artifacts = {}
    errors = []
    labels = {"bytes": "byte count", "sha256": "SHA-256", "crc32": "CRC32"}
    for role in ROLES:
        path = getattr(args, role)
        if path is None:
            continue
        try:
            actual = artifacts[role] = fingerprint(path)
        except OSError as exc:
            errors.append(f"{role}: {exc}")
            continue
        for key, value in expected[role].items():
            if actual[key] != value:
                errors.append(f"{role}: {labels[key]} mismatch (expected {value}, got {actual[key]})")
    if len(artifacts) == 2 and artifacts["menu"]["sha256"] == artifacts["loader"]["sha256"]:
        errors.append("menu and loader have identical bytes; supply distinct artifacts")
    if errors:
        parser.exit(1, "\n".join(errors) + "\n")
    manifest = {"scope": "local-artifact-bytes", "schema_version": 1,
                "artifacts": artifacts}
    print(json.dumps(manifest, sort_keys=True, ensure_ascii=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
