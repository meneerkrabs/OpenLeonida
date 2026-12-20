#!/bin/sh
set -eu
cd "$(dirname "$0")"
CC=${CC:-cc}
"$CC" -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -I ../VISE/sdk/include -I include \
  src/ps5_vise_host.c tests/host_test.c -o build_host_test
./build_host_test
