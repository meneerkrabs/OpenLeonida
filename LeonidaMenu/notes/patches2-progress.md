# patches2 progress
- patches_extra2.c/.h: 11 rows, slots/bits/site tables/inert gate; compiled clean (-Wall -Wextra).
- tests/test_patches_extra2.py: 3 tests OK; v06_port --verify: 0 mismatches.
- All 11 rows: loader_consumes=1 (inert). No fx_* calls: v0.6 makes no dispatcher calls for these rows.
