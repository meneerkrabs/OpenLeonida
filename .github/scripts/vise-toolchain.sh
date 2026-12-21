#!/usr/bin/env bash
# Source from the checkout root. The reference loader records the compiler and
# linker versions, so distro builds of LLVM with the same major do not match.
set -euo pipefail
vise="$PWD/tools/romp/vise-luau"
pushd "$RUNNER_TEMP" >/dev/null

# Pinned x86_64 Linux bottles from Homebrew/core, pulled anonymously.
bottle() {
    local name=$1 package=$2 sha=$3 token
    if [[ ! -f $name.tar.gz ]]; then
        token=$(curl -fsSL --retry 3 "https://ghcr.io/token?service=ghcr.io&scope=repository:homebrew/core/$package:pull" | jq -er .token)
        curl -fsSL --retry 3 -H "Authorization: Bearer $token" -o "$name.tar.gz" \
            "https://ghcr.io/v2/homebrew/core/$package/blobs/sha256:$sha"
    fi
    echo "$sha  $name.tar.gz" | sha256sum -c -
    mkdir "$name"
    tar -xzf "$name.tar.gz" --strip-components=2 -C "$name"
}
bottle llvm22 llvm/22 bb067a2202b8ef52070a4e6ac6f725d27f859fa3c0f445eb915cffbddd4dbb84
bottle lld22  lld/22  709cf16903169b503ee1f13bf04282d455bdcce704e97246e00fe49d75c92664
bottle llvm23 llvm    0973e9902d24b8b2433efd686f845e24eed0c0e808a985639a81b37c702cd980
bottle lld23  lld     37a397b55da97b91faf37642677338a8e32870aa460182135ea66ff04da7163c
bottle z3     z3      910d6637017f0fcef428944738466811290a242d34932b4253c2b2d222482b1f
bottle libedit libedit 4d9a605075987c2f832b9caa24b1a5b56dee88ae662cb6a4efee375fce1d8dcf

# Relocate only the host tools, not the output ELF files.
export LD_LIBRARY_PATH="$PWD/llvm22/lib:$PWD/llvm23/lib:$PWD/lld22/lib:$PWD/lld23/lib:$PWD/z3/lib:$PWD/libedit/lib"
tools=(llvm{22,23}/bin/{clang,llvm-config,llvm-ar,llvm-nm} lld{22,23}/bin/lld)
chmod u+w "${tools[@]}"
patchelf --set-interpreter /lib64/ld-linux-x86-64.so.2 "${tools[@]}"
ln -s "$PWD/lld23/bin/ld.lld" llvm22/bin/ld.lld
ln -s "$PWD/lld23/bin/ld.lld" llvm23/bin/ld.lld
export LLVM_BIN="$PWD/llvm22/bin" LLVM_AR="$PWD/llvm22/bin/llvm-ar" LLVM_CXX_INC="$PWD/llvm22/include/c++/v1"
export PS5_PAYLOAD_SDK="$PWD/ps5-payload-sdk" PS5_BRON_SDK="$PWD/sdk-src"

# Use LLVM 22's libc++ headers, not a second copy from the release.
curl -fsSL --retry 3 -o sdk.zip https://github.com/ps5-payload-dev/sdk/releases/download/v0.50/ps5-payload-sdk.zip
echo '2993a69e52fea04a32bf1753318fc60b3f918ab635bdf946870e7d1849557bb2  sdk.zip' | sha256sum -c -
unzip -q sdk.zip -x '*/target/include/c++/*'

# The reference used the post-v0.50 CRT, libc and deck plugin with clang 23.1.3.
curl -fsSL --retry 3 -o sdk-src.tar.gz https://codeload.github.com/ps5-payload-dev/sdk/tar.gz/6dfb63e80473652badecb1bbe56897a884fd0733
echo '13162abb942c5b08e70b7b08f621f7c783f4c08283c738af61bb568435da32a6  sdk-src.tar.gz' | sha256sum -c -
mkdir sdk-src
tar -xzf sdk-src.tar.gz --strip-components=1 -C sdk-src
ln -s "$PWD/llvm23/bin/clang" sdk-src/host/bin/clang
for part in crt libc; do
    make -s -C "sdk-src/$part" LLVM_CONFIG="$PWD/llvm23/bin/llvm-config" DESTDIR="$PS5_PAYLOAD_SDK" install
done

# Reconstruct the unpatched Makefile so build.sh applies both VISE hunks.
mkdir LeonidaMenu
cp "$vise/menu-link/Makefile.vise-luau" LeonidaMenu/Makefile
git apply --reverse --include=LeonidaMenu/Makefile < "$vise/menu-link/patches/menu-vise.patch"
export LIVING_MENU_MAKEFILE="$PWD/LeonidaMenu/Makefile" WORK="$PWD/work"
export MAKEFLAGS="CLANG=$LLVM_BIN/clang LD=$PWD/lld22/bin/ld.lld"
popd >/dev/null
