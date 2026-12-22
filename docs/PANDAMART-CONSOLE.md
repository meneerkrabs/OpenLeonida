# PandaMart on PS5: console evidence

`source: ps5_console` · 2026-12-22 · `PPSA38500`

## WP4b: Remote Play on the opt-in build

**The test shop bought and sold a cat. The status row was not reliable.**
The test balance went from $3,000 to $1,500 and back to $3,000. All nine GTA
save images matched before and after. Three `memory limit` errors left the
screen showing `saving` or the wrong item. Do not rely on a stale quote.

This was the embedded [WP4b shop](../compat/pandamart/menu/shop.luau), not
`shop.luauc` from the earlier test below. No restart or deployment during
this run. The latest loader banner had pid 408, `mdsl code/rows/source 96 932 1`
and, before input, `vise ticks/code 3154 37 0`. Local SHA-256 of the staged pair:

```text
48b83bf18912b2af21e6cd058f8392ec234da747cd097e273764f4e68fedc6cd  LeonidaMenu/LeonidaMenu.elf
a6532ab2ef10d3ca0326bfb92d4d363f33bf4291ab12e86e68941f4c1f1ecba6  LeonidaLoader/LeonidaLoader.elf
```

`/data/leonida/pandamart/` was missing (`opendir_errno_2`). We created it,
installed the [price fixture](../compat/pandamart/tests/pandamart.ini) as
`pandamart.ini` with create-only semantics and verified all 121,874 bytes
by readback. There was no `test-state.bin`. The file service read the INI
in eight chunks on each open. Wait for the quote, not just `loading`.

### Route and focus

Remote Play supplied all input. `menu_state` below is `open/page/sel/depth`,
with zero-based rows. Each tap was 100 ms unless noted. Both menus are called
**Main Menu** on screen; the plugin loader is in the second one.

| Input | Bridge state | Selected row or result |
| --- | --- | --- |
| Initial, then Circle | `1/0/9/0` → `0/0/9/0` | Close the already-open menu |
| L3 + Square (130 ms) | `1/0/0/0` | Debug Menu |
| Up | `1/0/20/0` | Menu DSL (wrap to last, action 254) |
| Cross | `1/512/0/1` | Animations Menu |
| Down (2,000 ms), then Down | `1/512/9/1` → `1/512/10/1` | Player Model Menu → Plugin Loader Menu |
| Cross | `1/569/0/2` | Lua/Luau Plugins Menu |
| Cross | `1/546/0/3` | Refresh list |
| Up | `1/546/5/3` | PandaMart (test), status `Closed` |
| Cross | `1/546/5/3` | Status `loading`, then the cat quote |

Confirm the highlight rather than assuming a hold will always advance nine
rows. `menu_page(546)` returned seven rows: row 5 is action 10, row 6 is
read-only type 5 and skipped by Up. The screen counted six selectable rows.
The [focus check](../LeonidaMenu/src/mdsl_actions.c) requires the open menu
on that action. Calling `menu_run(546,5)` from elsewhere is not navigation.

The shop did not push another page. The highlight stayed on the action while
Down/Up changed the item and Left/Right selected buy/sell. Circle cancelled
without popping the page (`1/546/5/3`). After reopening and cancelling again,
Down moved the ordinary selection to `1/546/0/3`. Four separate Circle taps
returned through the two parent pages and the native root, ending at `0/0/20/0`.

### Loader evidence

Selected lines from `/data/leonida_loader.log`, byte range `[3901302, 3931414)`,
read back continuously and verified against the same range. The first columns
are **host readback time** (CET, UTC+01:00) and input, not timestamps written
by the loader. All `vise log` lines in this interval are included.

```text
17:10:28  navigation  mdsl seq/code/op 2 99 1
17:10:28  navigation  mdsl seq/code/op 3 99 1
17:10:39  Cross       mdsl seq/code/op 4 99 10
17:10:39  Cross       vise log 2 PandaMart | loading
17:10:55  wait        vise log 3 PandaMart | buy cat $1500 | $3000
17:11:13  Down        vise log 4 PandaMart | buy dog $3000 | $3000
17:11:26  Up          vise log 5 PandaMart | buy cat $1500 | $3000
17:11:38  Cross       fs write /data/leonida/pandamart/test-state.bin -> {"ok":true,"len":20,"total":20}
17:11:38  Cross       vise ticks/code 3851 81 0
17:11:38  Cross       vise arena cur/peak/size 562048 578400 589824
17:11:38  Cross       vise log 6 PandaMart | saving
17:11:38  Cross       vise log 7 @builtin/pandamart: memory limit
17:12:19  Right       vise log 8 @builtin/pandamart: memory limit
17:12:37  Down        vise log 9 PandaMart | sell dog $3000 | $1500
17:12:49  Left        vise log 10 PandaMart | buy dog $3000 | $1500
17:13:06  Right       vise log 11 PandaMart | sell dog $3000 | $1500
17:13:18  Up          vise log 12 @builtin/pandamart: memory limit
17:13:54  Cross       fs write /data/leonida/pandamart/test-state.bin -> {"ok":true,"len":20,"total":20}
17:13:54  Cross       vise log 13 PandaMart | saving
17:13:54  Cross       vise log 14 PandaMart | sell cat $1500 | $3000
17:14:09  Circle      vise log 15 PandaMart | cancelled
17:14:34  Cross       mdsl seq/code/op 5 99 10
17:14:34  Cross       vise log 16 PandaMart | loading
17:14:40  wait        fs read /data/leonida/pandamart/test-state.bin -> {"ok":true,"len":20,"total":20}
17:14:40  wait        vise log 17 PandaMart | buy cat $1500 | $3000
17:14:57  Circle      vise log 18 PandaMart | cancelled
```

### What the writes prove

- **Buy:** after the quoted cat purchase, the first 20-byte write read back
  as `PM01` + little-endian words `(1501, 0, 0, 0)`. The [test format](PANDAMART-PORT.md)
  stores price plus one, not the balance. No `owned` line appeared. The next
  successful quote (dog, log 9) showed the remaining $1,500.
- **Sell:** Right had selected sell despite log 8. Left and Right on dog gave
  logs 10 and 11. Up from dog produced log 12, but the screen still said
  `sell dog $3000 | $1500`. In this isolated test only the cat was owned.
  One Cross sold the **cat**, not the displayed dog. The second write read
  back as `PM01` + `(0, 0, 0, 0)` and log 14 showed $3,000. Reopening read
  those 20 bytes and quoted the cat at the original balance. The INI was
  unchanged. This tests empty inventory on reopen, not a restart with stock.
- **Status defect on this build:** ticks continued (`vise ticks/code 4767 81 0`
  at the last read), but a changing selection could outlive a failed status update.
  The [manager](../tools/romp/vise-luau/menu-link/src-vise/vise_script_manager.c)
  records code `0x51` on allocator denial. The log does not identify which
  allocation failed. The [subsequent fix and reproduction](PANDAMART-PORT.md#owned-quotes-under-memory-pressure)
  are host-only. A new console run still needs to confirm `owned` after the buy,
  matching quotes through mode and item changes, and the final balance after sale.
  Ordinary menu navigation also affected the in-game TV volume outside
  shop focus (returned to mute). This is not a general input-isolation test
  or evidence of [real money, inventory or phone integration](PANDAMART-WP5.md).

### GTA saves, separate from the test inventory

For each profile with `PPSA38500` saves we listed every `sdimg_*` and compared
filename, byte length and console `files_hash(algo="blake3")`. The two
pre-input inventories (17:08:02 and 17:08:03 CET) matched the pre-Remote Play
baseline, the pre-shop check, both trade checks and the post-exit inventories
(17:16:09 and 17:16:11). No added, missing or different images. These are
point-in-time comparisons, not a claim about intervening writes.

| Profile | Images | Bytes | Before vs after | SHA-256 of matching manifest |
| --- | ---: | ---: | --- | --- |
| A | 5 | 48,234,496 | 5/5 identical | `d7dbe57e67c19fd346a7a0f7ea80e09ae9d67c134f3a5c60a0ed4fa7b1043106` |
| B | 4 | 39,845,888 | 4/4 identical | `7faacb0dd8e8ebb9c5cd493e7944e81180a47dce54c8291fb9826cdf830add26` |

Manifest: UTF-8 lines `filename\tdecimal_size\tlowercase_blake3\n` sorted by
filename, with literal tabs and LF. Profile IDs and individual hashes omitted.

## Earlier standalone Luau script (930 rows)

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
