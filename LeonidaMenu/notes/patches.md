# VI-Patches Menu, Overlay Menu, Mission Replay (v0.6 p192, p227, p215)

Source modules: `src/patches_menu.c`, `src/patches_sites.h`, `src/patches_effects.c`,
`tables/menu_patches.c`.  Evidence used, all read from the files on this Mac:

* v0.6 menu ELF `leonida06-menu.elf` (rows: `tools/v06_row_metadata.py --page 192 --page 227`,
  disassembly around 0x4728d..0x47871, 0x9f705..0xa15b0, 0x12af0..0x12c32, 0x50730..0x51f30);
* v0.6 loader `LeonidaLoader_v0.6.elf` (`~/Downloads/LeonidaMenu_v0.6`, not stripped: symbols
  `code_patch`, `cf_set`, `game_fixes`, `helper_poll`, `vp_boot`, `vp_early`, `g_vpSaved`, and the
  site tables `CF_*` / `VP_*` in `.data.rel.ro` 0x461200..0x462640);
* v0.6 `CONFIG.md` / `README.txt` / `CHANGELOG.txt` shipped next to the loader;
* eboot 01.002.001 (`~/.local/share/gta6-ship/out/game/eboot.elf`): the original bytes of every
  site below were read back at the address before any byte was put in a source file.

## Rows

* p192 VI-Patches Menu: 18 static records 0xcd080..0xcd4c0, every row `action = 0` (plain globals
  read by the per-frame code), choice lists static in `.data.rel.ro`.
* p227 Overlay Menu: 6 records 0xd03b0..0xd04f0, same shape.
* p215 Mission Replay: no static records (page table entry 0xbf170 is zero).  `FUN_001a55be`
  returns 10 for page 0xd7 (`81 ff d7 00 00 00 74 45 ... 6a 0a 58 c3`); `FUN_001a09f705` builds
  the rows (vaddr, Ghidra address + 0x100000):

| row | code | row record written |
|---|---|---|
| 0..5 | 0xa0737 | type 1, page 0xd8, arg `(row + 1) % 6`, label = `0xd1e10[arg]` (Other missions, Chapter 1..5), hash 0x2dfb2f6a |
| 6 | 0xa0ad2 -> 0xa0af0 | type 5 "Replayed", text "none" (0xe2bfb) or the replayed mission's name, hash 0x1f05e3a1 |
| 7 | 0xa1218 -> 0xa1585 | type 5 "Status", text = `*0x118ed8` = "Nothing changed" |
| 8 | 0xa102a | type 0, action 0x48, arg 2, "Restore", hash 0xc9bcb24a |
| 9 | 0xa105b | type 5 "Back up your save first", text "the game autosaves", hash 0x8b2c8eaf |

  Page 0xd8 (the chapter list) is filled at run time from a table at 0xf9380: 0x6f entries of
  0x18 bytes, byte +0xe = chapter, name as a hash only (no strings), status bytes at 0x13eaf0 /
  0x13edf0.  Page 0xd9 (8 rows) is the mission detail page.  Neither is ported; p216 is
  `OL_PATCHES_MISSION_LIST_PAGE` with one placeholder info row.  In the v0.6 tree p215 hangs
  under Misc (p33 row 6), not under VI-Patches.

## Where v0.6 persists the (restart) rows, and who applies them

The menu communicates through the block at 0x9200000810 (base loaded at 0x471f1):

* Once, when `[block+0x2c] != 0` (0x47283), decode the loader seed at `[block+0x3c]`
  (0x920000084c); 0x472a3..0x472cc decodes the resolution/preset/ultrawide pairs and 0x473af
  extracts **two** FPS bits (BEXTR 0x216). Set the loaded byte at 0x18a1a4 (0x47299).
* Every frame 0x47703..0x47871 encodes the request to `[block+0x30]` (0x9200000840).

The port provides that encoder/decoder and publishes `g_patchesMask`. It does not write the file
or apply restart requests.

Loader side (`LeonidaLoader_v0.6.elf`, vaddrs):

* `main` 0x7852..0x787a reads `%x`, masks it with `0x01ffffff`, and stores `g_vpSaved` (0xe50020).
  At 0x9e32..0x9e56 it seeds both 0x9200000840 and 0x920000084c.
* `helper_poll` uses 0x920000083c as a **base**. 0xfd8e / 0xfdb4 read base+4 (request), while
  0xfe4a / 0xfe6d read base+0 (ready). The same request, masked with `0x01ffffff`, must remain
  stable for 0x5dc ms (0xfee4) to call `vp_save` at 0xfefb, then 0xff00..0xff0d publishes the
  saved mask to base+0x10. `vp_save` formats `%08x\n` (0x17c03, format string at 0x4a2040),
  then calls `cfg_save` at 0x17c2b with `/data/leonida/config/vipatch.cfg` (path at 0x496b78).
  `cfg_save` stages `%s.tmp`. The crash guard is `/data/leonida/config/vipatch.applying`.
* `helper_poll` masks out bits 14..21 for live application (`and 0xffc03fff`, 0xff6a..0xff6f)
  then compares with `g_cfHave` and calls `cf_set` (0x10020..0x10149). `cf_set` walks table
  `CF` (0x461200, 22 records of 0x30 bytes) and uses `code_patch` to check and swap bytes.
* `vp_early` (0xb460, called at 0x78b4 and 0x83ce) handles the previous crash marker; after
  consecutive quick exits it drops saved patch bits, retaining the weather choice. `vp_boot`
  (0xb940) intersects its argument with `g_vpSaved`, skips `g_vpBooted`, and calls `cf_set(i, 1)`
  at 0xb9e4. `main` at 0x832d..0x833d selects mask 0x7ff on the first pass, 0x1fc7ff on the
  later pass, including resolution bits 14..15, Pro preset 16..17, ultrawide 18..19, logos 20.
  No clothing (21) has its own boot call at 0x8c2e..0x8c33. It enables the hotkey code, not an
  immediate change to the ped.

## The v0.6 loader's patch table

Dumped with its relocations into `notes/v06-loader-vipatch-sites.txt` (expect/patch bytes per
site).  Summary (runtime addresses):

| name | sites | note |
|---|---|---|
| no depth of field | 0x44252bb (1) | same as visual.c |
| no vignette | 0xe722b0, 0xe724ce (1 byte each: 85 -> 81) | visual.c writes the 6-byte jmp form instead |
| no dark edges | 0x68b746a (4), 0x68b7481 (8) | same two instructions as visual.c |
| no lens flare | 0xe72ff4, 0xe7300a, 0xe727e9 | same as visual.c |
| no bloom | cave 0x936bf00 (0x5a), 0xe727e9 (the lens-flare block), 0xe732bb (4) | the `call` at 0xe732ba is retargeted into the cave |
| no motion blur | 0x3cec0e8 (12), 0x3cec232 (5) | ported live, see below |
| close game fix | 0x69743b2 (1: 20 -> 01) | README: loader must run before story mode loads |
| uncensored | 0x887b8a4 (8) | ported live |
| freecam | cave 0x936b000 (0x3b1), hooks 0x880f873, 0xe79b4c | plus the v0.6 camera loop |
| mandy / vicky replaces lucia | caves 0x9369700, 0x936ac00, 0x9369b80; hooks 0x153c28c, 0x707c29c | |
| weather fix / classic | caves 0x936a400; hooks 0x18e7406.., 0x191bf25 | |
| 40 fps | 0x4373e5d, 0x44d2bce (ff -> 03) | ported live; 60 FPS and Unlock FPS have no table |
| 1080p / 720p | 0x66eadc0 (21 bytes, render scale 0.5 / 0.333) | restart |
| ps5 preset with TAA / PSSR | 44 / 22 rip-displacement retargets | restart |
| ultrawide 21:9 / 32:9 | cave 0x936a220; hooks 0x1d6c03c, 0xe7a30c | restart |
| skip intro logos | 0x4877f43, 0x4877f50 | restart |
| no clothing | caves 0x9369580, 0x9369800, 0x936a000, 0x936a39e, 0x936ae00; hooks 0x6038f59, 0x707c1fb | noclothing.c is the open port |

## Live patches in this module (patches_effects.c)

The three rows whose sites are small in-place byte swaps and whose intermediate states can be
made coherent are written by the menu itself, like visual.c:

* **No Motion Blur**: `call 0x3ced9f0` + `vmovss [rip+..],xmm0` at 0x3cec232 (one aligned
  8-byte word 0x3cec230: the VI-Patch bytes `c5 f8 57 c0 90` go in with one store) and at
  0x3cec0ef (the opcode is the last byte of the word 0x3cec0e8 behind a 7-byte `seta`; no byte
  order turns `e8 xx xx xx xx` into `c5 f8 57 c0 90` through valid code, so the 4-byte
  displacement is swapped with one aligned dword store and the call goes to 0x5c3bcf, the
  eboot's own `vxorps xmm0,xmm0,xmm0 ; ret` getter, rel32 0xfc8d7adb; same effect: 0.0f is
  stored).  v0.6's `code_patch` accepts a transient bogus call here (highest word first); this
  module does not.
* **Uncensored**: `mov ecx,edi ; or ecx,0x1000` -> `movzx ecx,dil ; or ch,0x10 ; nop`, two
  aligned dword stores, low one first (intermediate `movzx ecx,dil ; or ecx,0x1000`).
* **FPS = 40 FPS**: imm8 0xff -> 0x03 at 0x4373e5d and 0x44d2bce, one byte each.

Gates: `g_args->game_base + offset` only; the loader must unlock the four 16 KiB pages
0x3cec000, 0x8878000, 0x4370000, 0x44d0000 and write `LEONIDA_PATCHES_MAGIC` to ControlBlock
+0x110; a site that holds neither byte set is left alone and the row is put back with the
denied sound.  Not run on a console yet.

## Rows left as requests (what is missing)

* No Bloom: the 0x5a-byte cave at 0x936bf00 (blob in the loader at .rodata 0x5204441) that the
  retargeted `call` at 0xe732ba needs; plus the shared 0xe727e9 block.
* First person: every third tick v0.6 calls `PLAYER_PED_ID` (0x12b1d, zero slots) and
  `GET_VEHICLE_PED_IS_IN` (0x12b42, slots `[ped0, ped1, 0]`, tsv line 5942); `0x153630` is true
  when both results are nonzero. Every tenth tick (remainder 3), 0x12bb1 probes 0x6f1d160
  with zero slots; if its low result bit and the in-vehicle guard are clear, 0x12c04 calls
  0x6f1c8b0 (0 slots). If its low result bit is set, 0x6c241 calls 0x6f189b0 with one slot,
  `1` when enabling or `0` from 0x12c26 on the off path if the initial probe was false.
  The debug string at 0xe5994 says `first person on (was %d)`. Not ported: `shapes.json` infers
  **one** slot for 0x6f1d160 and the zero-slot semantics must be checked before invoking it.
* Freecam, Lucia replaced by, Weather fix, Resolution, PS5 Pro preset, Ultrawide, Skip intro
  logos, Close game fix and No clothing need loader integration (see the table and boot masks).
* FPS: the two VP_fps40 sites in CF are only the loader side for mode 1. The menu's separate
  live FPS consumer is 0x47df6..0x47f34, gated by bit 1 of `[block+0x24]` at 0x47dde.
  0x47ea8 writes byte 0xebbbb08 on mode change (1 -> 3; 3 -> 0xff; 2 -> the saved value).
  0x47f07 writes four dwords via 0xd4040: runtime addresses 0xe086f00, 0xe7be220,
  0xafab49c, 0xafab4a0. Table 0x115b10 is `[0,0,0,0]`, `[40,25000,0x39aec33e,0x39aec33e]`,
  `[0,0,0x39aec33e,0x39aec33e]`, `[60,16666,0x39aec33e,0x39aec33e]`. Zero entries restore
  saved words (0x47ef2..0x47efc); 0x47f26 restores the byte on exit. The game fields, capability
  gate and output-mode behavior are not independently validated; these writes are not ported.
  The 40 FPS boot/code sites alone are partial, not full v0.6 FPS behavior.
* Overlay: timing is calculated in the **menu**, not supplied as values by the loader. At
  0x50eef..0x50f5e it rounds a frame counter delta (0x11a348) divided by elapsed microseconds,
  with a 500000 us window minimum, to FPS and tenths of a millisecond. 0x51e5c..0x51e7d
  formats tenths. The draw object is `[0x9200000800] + 0xe800` (0x50765..0x50967, magic
  0x31564f4c58464748). 0x51edd..0x51ef1 converts to Fahrenheit (`C * 9 / 5 + 32`). Need an
  independent render-tick source and an always-on text channel in the open port, and verified
  CPU/GPU/fan inputs.
* Mission Replay: action 0x48 indexes jump table 0xd56c0 at 0x47, target 0xabedc. 0xabf2b
  writes arg to pending 0x13ee60. The tick at 0x3b31 reads and clears it; arg 2 branches at
  0x3b72 to 0x3bac, conditionally calling restore code at 0x3bc8 -> 0x62fda. The mission data,
  status reads and exact save mutation/restore prerequisites are not ported.
