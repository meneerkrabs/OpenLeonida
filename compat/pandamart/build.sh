#!/usr/bin/env bash
# Build the core and its bounded C ABI. One LTO unit keeps unused stdio,
# formatting and host-facing APIs out of the freestanding link.
set -euo pipefail
cd "$(dirname "$0")"
export RUSTFLAGS="-C panic=abort -C relocation-model=pic -C no-redzone=yes"
# Keep the indexed catalog within the existing rounded menu image.
export CARGO_PROFILE_RELEASE_LTO=fat CARGO_PROFILE_RELEASE_OPT_LEVEL=s
cargo build --locked --offline --release --lib --example menu_core --target x86_64-unknown-none --target-dir target
objdump=${LLVM_OBJDUMP:-${LLVM_BIN:+$LLVM_BIN/}llvm-objdump}
if [[ ! -x $objdump && -x /opt/homebrew/opt/llvm@22/bin/llvm-objdump ]]; then
    objdump=/opt/homebrew/opt/llvm@22/bin/llvm-objdump
fi
"$objdump" -d --no-show-raw-insn target/x86_64-unknown-none/release/examples/libmenu_core.a | python3 menu/frames.py
