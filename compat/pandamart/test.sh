#!/usr/bin/env bash
# Always run the x86-64 binary, including on Apple Silicon with Rosetta.
set -euo pipefail
cd "$(dirname "$0")"
case $(uname -s) in
    Darwin) host=x86_64-apple-darwin ;;
    Linux)  host=x86_64-unknown-linux-gnu ;;
    *) echo "Use cargo test on this host" >&2; exit 2 ;;
esac
cargo test --locked --offline --target "$host"
cargo test --locked --offline --target "$host" --manifest-path ship/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path wallet/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path app/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path vehicles/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path yachts/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path lot/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path homes/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path furnish/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path living/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path businesses/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path empire/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path island/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path bribes/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path guards/Cargo.toml
cargo test --locked --offline --target "$host" --manifest-path services/Cargo.toml
