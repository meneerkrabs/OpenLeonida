#!/usr/bin/env bash
# Same freestanding ABI flags as tools/rust-probe; library only, no menu link.
set -euo pipefail
cd "$(dirname "$0")"
export RUSTFLAGS="-C panic=abort -C relocation-model=pic -C no-redzone=yes"
cargo build --locked --offline --release --lib --target x86_64-unknown-none
