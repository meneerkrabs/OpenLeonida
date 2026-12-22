# PandaMart on the PS5: first console evidence (Luau shop)

`source: ps5_console` · 2026-12-22 · `PPSA38500`

The standalone shop script `tests/scripts/shop.luau` was compiled with
`luau-compile --binary -O0 -g0` (35,243 bytes, first byte 14) and written to
`/data/leonida/scripts/shop.luauc` (with `example.luauc` moved to
`example.luauc.off`). The menu/loader pair from main `1642cf5`
(menu `ec598438…`, loader `81a05d81…`, heap 576 KiB) was deployed through the
usual loader path.

Loader log from the new `loader build` (pid 395):

```text
vise ticks/code 0 53 0
vise log 1 deck-plugin loaded
vise ticks/code 1 37 0
vise log 2 price $1500 bal=$3000 cat
vise ticks/code 3 37 0
mdsl code/rows/source 96 930 1
...
```

The shop chunk loaded and ran inside the VISE Luau VM on the console: its own
status line (`price $1500 bal=$3000 cat`, truncated to the 48-byte log slot)
appeared and `vise ticks/code` kept rising with code `37`.

Before this, `shop.luauc` failed to load: `vise arena cur/peak/size 135312
515936 524288` followed by `vise log 2 shop.luauc disabled: memory limit`.
Raising `LIBC_HEAP_SIZE` from 512 KiB to 576 KiB (`0x90000`, image
`0x2b4000` + heap = `0x344000`) fixed it (PR #33).

Saves: both profiles were BLAKE3-verified before the restart; after it the
known three images of the active profile differed, the other profile was
unchanged.

## Still open for a full PandaMart

- pad input on the console (the menu glue does not yet provide the VISE
  `vise.input` provider, so the script's pad controls do nothing there yet);
- MDSL/script registration and display inside the menu;
- persistence of the test inventory / config through the file service;
- game integration (real money/inventory/phone, ground query) per
  `docs/PANDAMART-WP5.md`.
