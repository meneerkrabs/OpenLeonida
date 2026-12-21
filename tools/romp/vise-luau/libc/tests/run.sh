#!/bin/sh
# Hosttest: x86-64 (Rosetta) zodat long double = 80-bit x87 en setjmp-asm echt draait.
set -e; cd "$(dirname "$0")/.."; mkdir -p build logs
CC=${CC:-clang}; A="-arch x86_64 -std=gnu11 -Wall -Wextra -Wno-unused-function -Wno-misleading-indentation"
for v in plain asan; do
  S=""; [ $v = asan ] && S="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
  $CC $A -O1 -g $S -DOL_TEST_RENAME -DOL_LIBC_ARENA_SIZE=262144 -ffreestanding -fno-builtin -Isrc -c src/ol_freestanding_luau_libc.c -o build/shim_$v.o
  $CC $A -O1 -g $S -Isrc tests/test_libc.c build/shim_$v.o -lm -o build/test_$v
  echo "== $v"; arch -x86_64 ./build/test_$v
done
# O2 variant
$CC $A -O2 -DOL_TEST_RENAME -DOL_LIBC_ARENA_SIZE=262144 -ffreestanding -fno-builtin -Isrc -c src/ol_freestanding_luau_libc.c -o build/shim_o2.o
$CC $A -O2 -Isrc tests/test_libc.c build/shim_o2.o -lm -o build/test_o2; echo "== O2"; arch -x86_64 ./build/test_o2
