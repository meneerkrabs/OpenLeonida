# Script output on the PS5

`source: ps5_console` · 2026-12-22 · `PPSA38500`

The menu and loader from main `b73d510` (pins `25d3dac6…` / `df5551fb…`) were
deployed to the console through the usual loader path (phase A restart, then
the payload). Only `example.luauc` was present in `/data/leonida/scripts`.
A fresh game session ran (loader `pid 338`, `menu installed: L3 + Square`).

`/data/leonida_loader.log`, from the new `loader build` line:

```text
loader build Dec 21 2026 12:43:46, pid 338, flags: BRIDGE NOPATCH LOCKHOOK
menu installed: L3 + Square
vise ticks/code 0 53 0
vise log 1 deck-plugin loaded
vise ticks/code 1 37 0
vise log 2 1
vise ticks/code 3 37 0
vise ticks/code 6 37 0
vise log 3 2
vise log 4 3
vise log 5 4
vise log 6 5
vise log 7 6
vise ticks/code 9 37 0
mdsl code/rows/source 96 930 1
vise log 8 7
...
vise log 19 18
```

The script's own counter appears after the shared host sequence: `vise log 2 1`
through `vise log 19 18` (one line per tick, the rest of the run continues the
same way), while `vise ticks/code` keeps rising with code `37`. This is the
expected script result on the PS5 build: the loader samples the CTRL log ring
and logs new lines while `example.luauc` increments its counter.

Saves: both profiles copied and BLAKE3-verified before the restart; after the
restart three images of the active profile differed (the known set
`sdimg_SAVEDATA00`, `sdimg_SAVEDATAPlayer`, `sdimg_sce_sdmemory`), the other
profile was unchanged. No live save was restored.
