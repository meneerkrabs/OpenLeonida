#!/usr/bin/env bash
# Offline only. See docs/RUST-FEASIBILITY.md for prerequisites and the two targets.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
vise=$root/tools/romp/vise-luau
if [[ $# -gt 1 || ($# -eq 1 && $1 != --menu) ]]; then
    echo "usage: $0 [--menu]" >&2; exit 2
fi
target=${TARGET:-x86_64-unknown-none}
case $target in
    x86_64-unknown-none|x86_64-unknown-freebsd) ;;
    *) echo "unsupported TARGET: $target" >&2; exit 2 ;;
esac
if [[ -z ${LLVM_BIN:-} && -d /opt/homebrew/opt/llvm@22/bin ]]; then
    LLVM_BIN=/opt/homebrew/opt/llvm@22/bin
fi
if [[ -n ${LLVM_BIN:-} ]]; then export PATH="$LLVM_BIN:$PATH"; fi
if [[ -z ${LLD:-} && -x /opt/homebrew/opt/lld@22/bin/ld.lld ]]; then
    LLD=/opt/homebrew/opt/lld@22/bin/ld.lld
fi
lld=${LLD:-ld.lld}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/rust-probe.XXXXXXXX")
trap 'if [[ ${KEEP:-0} == 1 ]]; then echo "Artifacts: $tmp"; else rm -rf "$tmp"; fi' EXIT

rustc -vV
clang --version
"$lld" --version
flags=(--edition=2024 --crate-type=lib -O -C panic=abort)
rustc "${flags[@]}" --emit=obj "$here/probe.rs" -o "$tmp/host.o"
cc -std=c17 -O2 -DHOST_TEST "$here/entry.c" "$tmp/host.o" -o "$tmp/host"
"$tmp/host"
echo "Host C -> Rust: OK. Cross-compiling for $target"
rustc "${flags[@]}" --target "$target" -C relocation-model=pic -C no-redzone=yes \
    --emit="obj=$tmp/probe.o,asm=$tmp/probe.s" "$here/probe.rs"
clang -target x86_64-pc-freebsd12-elf -ffreestanding -fno-builtin -nostdlib -fPIC \
    -O2 -std=gnu17 -mno-red-zone -c "$here/entry.c" -o "$tmp/entry.o"
# menu.ld exports memcpy/memset. Only the tiny caller lacks those definitions.
"$lld" -shared -Bsymbolic --no-undefined --undefined-version -z max-page-size=0x4000 \
    --build-id=none -T "$root/LeonidaMenu/menu.ld" -o "$tmp/mini.elf" "$tmp/probe.o" "$tmp/entry.o"
llvm-objdump -dr "$tmp/mini.elf"
python3 "$here/check.py" "$tmp/probe.o" "$tmp/mini.elf"
python3 "$vise/build/check_no_ctors.py" "$tmp/mini.elf"
if (( $# == 0 )); then exit 0; fi

# Reconstruct the same unpatched input as .github/scripts/vise-toolchain.sh.
export WORK=$tmp/work LEONIDA_ROOT=$root LIVING_MENU_MAKEFILE=$tmp/LeonidaMenu/Makefile
export PS5_PAYLOAD_SDK=${PS5_PAYLOAD_SDK:-$HOME/ps5-payload-sdk-install}
export LLVM_CONFIG=${LLVM_CONFIG:-${LLVM_BIN:-/opt/homebrew/opt/llvm@22/bin}/llvm-config}
mkdir "$tmp/LeonidaMenu"
cp "$vise/menu-link/Makefile.vise-luau" "$LIVING_MENU_MAKEFILE"
(cd "$tmp" && git apply --reverse --include=LeonidaMenu/Makefile < "$vise/menu-link/patches/menu-vise.patch")
# Require the stock build (including BOTH pins) to pass before changing anything.
MAKEFLAGS="${MAKEFLAGS:-} -s" bash "$vise/build/build.sh"
menu=$WORK/LeonidaMenu/LeonidaMenu.elf
loader=$WORK/LeonidaLoader/LeonidaLoader.elf
mv "$menu" "$tmp/reference.elf"
mv "$loader" "$tmp/reference-loader.elf"
cp "$tmp/probe.o" "$WORK/LeonidaMenu/"
# Extend just the scratch link, without editing the Makefile or calling Rust on tick.
printf '%s\n' 'OBJECTS += probe.o' 'LeonidaMenu.elf: probe.o' |
    SOURCE_DATE_EPOCH=1797857020 make -s -C "$WORK/LeonidaMenu" -f Makefile -f - \
        PADTICK=1 TICKDIV=10 VISE=1 PS5SDK="$PS5_PAYLOAD_SDK"
python3 "$here/check.py" --menu "$tmp/reference.elf" "$menu"
prospero=$PS5_PAYLOAD_SDK/bin/prospero-clang
if [[ ! -x $prospero ]]; then prospero=$PS5_PAYLOAD_SDK/host/bin/prospero-clang; fi
# -B regenerates menu_syms.h even on filesystems with coarse timestamps.
SOURCE_DATE_EPOCH=1797857026 make -s -B -C "$WORK/LeonidaLoader" NOPATCH=1 LOCKHOOK=1 \
    CC="$prospero -Wl,--build-id=0x6de7b0b8ad1f1df3a3f7fdd66858ca0a" \
    MENU_ELF="$menu" LEONIDA_SRC="$WORK/LeonidaMenu/src"
python3 "$vise/build/check_no_ctors.py" "$menu" "$loader"
python3 "$root/tools/check_loader_blob.py" --menu "$menu" --loader "$loader"
shasum -a 256 "$menu" "$loader"
