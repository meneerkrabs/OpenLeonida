#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
sdk=tools/romp/sdk-integratie
pm=compat/pandamart/native
out=$(mktemp -d "${TMPDIR:-/tmp}/pm-native.XXXXXX")
trap 'rm -rf "$out"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "$@" \
    -I"$sdk/include" -I"$sdk/vendor/VISE/sdk/include" \
    "$pm/test.c" "$pm/player.c" "$sdk/src/ps5_vise_host.c" \
    "$sdk/src/ps5_vise_backend_openleonida.c" -o "$out/test"
"$out/test"

# Check the linked metadata against the canonical TSV, not a local fixture.
python3 "$sdk/tools/gen_native_table.py" --tsv tools/romp/sdk-native-table/data/native_table.tsv \
    --out "$sdk/src/ol_native_table_data.c" --check
for mode in default spy; do
    flag=-UPM_SHOP_HOST_TEST
    if [ "$mode" = spy ]; then flag=-DPM_SHOP_HOST_TEST=1; fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "$@" "$flag" \
        -I"$sdk/include" -I"$sdk/vendor/VISE/sdk/include" \
        "$pm/test_shop.c" "$pm/shop.c" "$pm/player.c" "$sdk/src/ps5_vise_host.c" \
        "$sdk/src/ps5_vise_backend_openleonida.c" "$sdk/src/ol_native_table_data.c" -o "$out/$mode"
    "$out/$mode"
done
