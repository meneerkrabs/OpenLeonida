#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d "${TMPDIR:-/tmp}/vodka-api.XXXXXX")
trap 'rm -rf "$out"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -pthread "$@" \
    -Icompat/vodka -ILeonidaMenu/src tests/vodka_api/fake_mod.c \
    tests/vodka_api/test.c compat/vodka/host.c LeonidaMenu/src/native_call.c \
    -o "$out/test"
"$out/test"
