"""Check x86_64 Rust FFI frame reservations in llvm-objdump -d output."""
import re
import sys

frames = {}
name = None
for line in sys.stdin:
    header = re.match(r"^[0-9a-f]+ <(.+)>:", line)
    if header:
        name = header[1]
        frames[name] = 0
    change = re.search(r"subq\s+\$(0x[0-9a-f]+|[0-9]+), %rsp", line)
    if name and change:
        frames[name] += int(change[1], 0)
for name in ("pm_load", "pm_execute"):
    if not frames.get(name):
        sys.exit(f"missing frame: {name}")
    print(f"{name}: {frames[name]} bytes reserved (not call-chain depth)")
    if frames[name] > 2048:
        sys.exit(f"oversized FFI frame: {name}")
