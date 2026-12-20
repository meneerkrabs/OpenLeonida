#!/bin/sh
# Use the installed SDK headers with the compiler version of the 26176-byte build.
set -eu
cd "$(dirname "$0")"
sdk=${PS5_PAYLOAD_SDK:-$HOME/ps5-payload-sdk-install}
llvm=/opt/homebrew/opt/llvm@23/bin
stage="$PWD/build/sdk23"
mkdir -p "$stage/bin"
cp "$sdk/bin/prospero-clang" "$sdk/bin/prospero-llvm-config" "$stage/bin/"
ln -sfn "$sdk/target" "$stage/target"
for tool in clang llvm-config; do
    ln -sfn "$llvm/$tool" "$stage/bin/$tool"
done
export PS5_PAYLOAD_SDK="$stage" LLVM_CONFIG="$llvm/llvm-config"
./build_ps5.sh
obj=build/ps5/deck_plugin.o
shasum -a256 "$obj"
"$llvm/llvm-readelf" -p .comment "$obj"
"$llvm/llvm-readelf" -Ws "$obj" | grep -E 'deck_(sample|probe|place|plugin_)'
test "$(wc -c <"$obj")" -eq 26176
