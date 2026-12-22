# PandaMart on PS5: console evidence

`source: ps5_console` · 2026-12-22 · `PPSA38500`

## WP5b console probes

**No money was written.** On 22 December 2026 the menu read zero twice
while the HUD showed **$1,853 / $0 / $0**. Zero does not identify which
account the native reads. It cannot fund a one-unit debit, and the two
shape tests did not complete successfully. We stopped at the read gate.
No purchase, forced save, restore, reboot or autoload change.

This was the raw menu RPC on `6075d1b`, not a call through the disabled
[WP5b-1 wrappers](PANDAMART-WP5.md#wp5b-1-managed-shop-probes-host-only).
A clean `PANDAMART=1` build matched the [6faa994 pair and embedded
menu](#6faa994-the-shop-installed-during-startup) byte for byte. Remote
Play was active before launch. The one delivery during loading reported
3,067,192 bytes sent. Times are **host readbacks, CET**, not frame times
inside GTA. Game PID 173, loader PID 180. Excerpts from the new log:

```text
21:52:22  IMAGE 0x18000 T 0x4000 ext 0x8000 heap 0x310000 ctrl 0x9200000000
21:52:36  warn: dbg_protect page failed off/len/total 180224 16384 3702784
21:52:36  warn: image protect failed
21:52:51  menu installed: L3 + Square
21:53:06  mdsl code/rows/source 96 932 1
```

The first `menu_status` reads returned HTTP 404 on `FS_READ` of the
response file (`fs_read_stat_failed`). A later challenge returned tick
178. `menu_state` changed from `0/0/0/0` to `1/0/0/0` (open/page/row/depth)
after L3 + Square. This was the native Main Menu, not the shop. The new
[host transport test](../mcp/test_rpc_transport.py) reproduces the startup
error: poll for that response under the same deadline, never repeat the
request write. Recovery after a lost write acknowledgement is limited to
the nonce-checked status challenge. These host changes were not part of
the live run.

### Ped, HUD and inventory

`native_call(handler, args)` returned four 64-bit lanes. Below, `P` expands
to the **two** original lanes in order, `I` to **one** zero-extended ID.
All `@` values are decimal offsets in the menu's own scratch buffer, not
addresses read from GTA. Hashes name the table rows; the RPC used the
handlers. The [client trace](ps5/wp5b/native-calls.tsv) lists all 86 native replies,
including the 36 player reads and 30 inventory ID reads. It excludes
file I/O, status challenges and menu navigation.

| Probe | Hash / PS5 handler | Slots | Observation |
| --- | --- | --- | --- |
| `PLAYER_PED_ID` | `0x6471F11FF69D8A77` / `0x707c1d0` | `[]` | 21:54:06.421: `P = 0xa70c5bcd4b7d4d17, 0x000200036b2ae68a`. Same pair on reacquisition. |
| `GET_ENTITY_COORDS` | `0x6C660BB25792A0F9` / `0x6f5d2e0` | `[P,1]` | 21:54:11.441: `0xc5acc313c5130be1, 0xff54ffb740ce5892`. Packed XY and low Z: `(-2352.7424, -5528.3843, 6.4483)` in the apartment by the TV. |
| `GET_PED_MONEY` | `0x45784518C096EBA4` / `0x7035a50` | `[P]` | 21:54:16.555 and 21:54:52.450: `[0,0,0,0]` both times. |
| `_INVENTORY_GET_INVENTORY_ID_FROM_PED` | `0x5C09919CEC2DCB5D` / `0x6fe1040` | `[P]` | 21:54:34.840, 21:54:58.475 and 21:55:03.629: `0xffffffffc0000003`. `I = 0xc0000003`. |
| `_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID` | `0x0368842118780FA2` / `0x6fe8950` | `[I,item,0]` | Cash key `0x7c407083` → `0`, v7 control `0x207709b7` → `0`, top item `0x48c58e62` → `1`. |
| `INVENTORY_GET_GUID_FROM_ITEMID` | `0xE7A37576779202C1` / `0x6fec3f0` | `[I,@16,item,slot,@112]` | A zero key and `0x48c58e62,0xa1212100` returned `1` and the same top GUID `G` on three reads. |
| `_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_GUID` | `0xFDC7DDEE3681F2DC` / `0x6fe4470` | `[I,@16,0]` | 22:00:07.186: `G` → `1`, independently of the item-key count. |
| `INVENTORY_GET_INVENTORY_ITEM` | `0x3B546F7668FF1710` / `0x6fe48d0` | `[I,@16,@112,0]` | 21:58:31.827: `G` → `1`, matching top item, slot and count 1. **Rejected** by the WP5b record check: parent words 5–8 still `ffffffff`. |
| `_INVENTORY_GET_INVENTORY_ITEM_CHILD` | `0xD4C7C4BB3265B7A0` / `0x6feae50` | `[I,@16,0,@112]` | 22:00:41.194: `G` → `1`. Child `C`, item `0x7b3e590a`, parent `G`, slot `0x28e5e6dc`, count 1. |
| `SET_PED_MONEY` | `0x797B3E4A563769F1` / `0x7036a10` | `[P,amount]` | **Not sent.** Neither `M−1` nor a compensating write was valid. No HUD or save result for a setter. |

| Native menu, 21:53:58 | HUD, 21:54:17.702 | HUD, 21:54:53.597 |
| --- | --- | --- |
| ![Debug Menu selected](ps5/wp5b/root.webp) | ![First HUD: $1,853, $0, $0](ps5/wp5b/hud-1.webp) | ![Second HUD: same three amounts](ps5/wp5b/hud-2.webp) |

The table uses the WP5b count names; the SDK calls them `GET_ITEM_QUANTITY`
by item ID or GUID. The nonzero HUD line has the purple **b** icon. The lower two show a green
note and a house. A zero item count and a zero ped value do not establish
spendable cash, BuckMe access or currency units. None is the `$3000` PM01
fixture.

The original host check rejected the high word of `I` before traversal.
The diagnostic required the exact repeated sign extension above, then
passed the unsigned low word as in v7. The [host fix](../compat/pandamart/native/shop.c)
accepts canonical zero or sign extension only. Zero, all ones and unrelated
high bits still stop the query. No production feature was enabled.

`@16` held 16 words (GUID then 12 zeros); `@112` reserved 64 output words.
Both had four `ffffffff` guards on each side. The [v7 top lookup](https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src/shop.rs#L3356)
uses four zero words as a **search seed**, not a valid WP5b owner. This
separate diagnostic did not relax the wrapper. The key, padding and guards
survived each query; the scratch range was cleared and checked afterwards.
We reacquired the ped and inventory around queries, but RPCs span ticks.
This does not establish GUID lifetime or a consistent transaction snapshot.
No full-data pointer was requested or dereferenced.

The child lookup also worked **without** the zero seed: using `G` as
parent, item `0x7b3e590a` and slot `0x28e5e6dc` resolved `C`. A separate
item read of `C` matched the child query on GUID, parent, ID, slot and count.
Selected trace lines (words are hexadecimal; the serials are observations,
not reusable constants):

```text
G = 80000000 00000000 f993f256 8cc857e0
C = 80000000 00000000 f993f256 8cc857e2
22:00:41.194  child(G,0)                    -> 1  C 7b3e590a G 28e5e6dc  count=1
22:01:14.911  find(G,7b3e590a,28e5e6dc)    -> 1  C
22:01:47.759  item(C)                       -> 1  C 7b3e590a G 28e5e6dc  count=1
```

### Downward LOS: no usable samples

[Apartment view](ps5/wp5b/apartment.webp). The player coordinates were
unchanged before each ray. `XY = 0xc5acc313c5130be1`. Both calls used
`START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE` (`0x5CE1AA79C886F927` /
`0x70d06f0`) with `[XY,topZ,XY,bottomZ,17,0,0,0]`, immediately followed
on the client by `GET_SHAPE_TEST_RESULT` (`0xAEF704E212175383` /
`0x70cf0a0`) with `[ray,@16,@80,@144,@208,0]`.

| Intended segment | Top / bottom float bits | Start reply → result reply | Handle | State / hit |
| --- | --- | --- | --- | --- |
| Across the floor, Z 6.7983 to 3.4483 | `0x40d98bc5` / `0x405cb124` | 21:56:45.401 → 21:56:48.035 | `0x2d90e` | `0` / `0xffffffff` |
| Short air control, Z 7.4483 to 7.0983 | `0x40ee5892` / `0x40e3255f` | 21:57:25.201 → 21:57:27.787 | `0x5e12` | `0` / `0xffffffff` |

Each output had eight 32-bit words and four guard words on either side.
All bytes remained `ff`, including hit, point and normal. These are **not
misses**: a miss needs state 2 and hit 0. The relay split the calls over
seconds, not one script tick. Handle expiry is possible, not established.
Repeat both calls inside a single tick with the same guards before testing
other surfaces. This says nothing about water, walkability or placement.

### Exit and save comparison

Circle [closed the menu](ps5/wp5b/closed.webp) (`0/0/0/0`, read twice).
The TV volume still read Mute before closing. After [Close Game](ps5/wp5b/close.webp),
we waited for `bridge: game gone, stopping` (22:03:59 readback), checked
[Home](ps5/wp5b/home.webp) and verified both PIDs were gone. The continuous
loader interval `[4258674,4294466)` matched a second read. Remote Play
session 13 ended; no session remained. The helper still reported 13.1.9.

We compared names, lengths and BLAKE3 for all nine images across two
profiles. Both pre-launch passes matched the copies read **from each
backup destination**, the live recheck and a second backup check after
exit. No image was added, removed or resized. The INI and empty PM01
inventory were unchanged.

| Comparison | Identical | Differences, all on profile A |
| --- | ---: | --- |
| Pre-launch → during loading, before delivery | 8/9 | `sdimg_SAVEDATA00` |
| Pre-launch → stable apartment HUD, before probes | 7/9 | `sdimg_SAVEDATA00`, `sdimg_SAVEDATAPlayer` |
| HUD → after probes → menu closed → before leaving GTA | **9/9** | None |
| HUD → after exit and stream stop | 8/9 | `sdimg_sce_sdmemory` |
| Pre-launch → final | 6/9 | All three above |

These snapshots do not identify the contents or cause of a write. No game
balance was changed by the operator and there was no reason to overwrite
newer game data with the backups.

<details>
<summary>SHA-256 of the per-profile BLAKE3 manifests</summary>

[Manifest format](#gta-saves-separate-from-the-test-inventory). Times are
one representative readback per state. Profile B matched throughout.

```text
A 21:51:39  23f5b4299af9ec28541f11a820b0338ae751a9f4fae5a93cfb9aa0cd9c09c6b5  before launch / backups
A 21:52:20  f3a8dbd94d99d35e62a71391572964740b75d97427a0d3c1a60a4a9eb3c4c66b  loading
A 21:53:10  866696b0f07124a250cbb4f8d5b077f5249c925045cc4b349da1c2671ee17c13  HUD through 22:02:46
A 22:04:14  a8ee7223f5cd40edb3286deb736f3d80cd7646306e0214f6863a625ddfa433e8  after exit
B all       7faacb0dd8e8ebb9c5cd493e7944e81180a47dce54c8291fb9826cdf830add26
```

</details>

### What blocks the cruise ship

1. Start with a read-only, single-script-tick adapter for
   [`Effect::ReadPlayer` and `Effect::Sound`](../compat/pandamart/ship/src/native.rs).
   `NativeTable` only checks metadata. Verify heading and water separately,
   plus a completed ray, before using a sample. A ray alone is not water
   depth. Later validate model streaming, task ownership, hidden boat,
   hull, contact plates, crew and cleanup with independent readbacks.
2. Implement the [wallet provider](../compat/pandamart/wallet/src/adapter.rs)
   separately. Pin owner, profile, generation and spendable BuckMe/cash
   split. Require verified before/after balances and a durable order receipt.
   Reconcile uncertain outcomes before doing anything else. Never debit
   again via `Ship::buy` or infer payment from a ped setter.
3. Connect the quote to one idempotent deed order and the [ship core](PANDAMART-SHIP-CORE.md).
   Verify the deed and pose after reload independently of spawn or boarding.
   Neither feature is currently wired to the live menu.

## 6faa994: the shop installed during startup

**The same pair failed after the apartment HUD appeared and installed on a
fresh launch during loading.** Both runs returned `ctrl 0x9200000000`.
The successful run reached `heap 0x310000`, the 932-row menu and live VISE
ticks. The test shop bought and sold a cat, showed the correct item after
switching, and quoted `cruise_ship $15000000` as `insufficient`. Circle
cancelled a group deletion. Neither a PS5 reboot nor an autoload change
was needed.

### Two deliveries, one per game process

22 December 2026. All times are **host readbacks in CET**, not the PS5
clock or the fixed build timestamp. Only the second process supplied menu
or shop evidence.

| Sent | Game / loader PID | Loader log bytes | Result |
| --- | --- | --- | --- |
| 21:24:47 | 147 / 156 | `[4220241, 4220545)` | At the apartment: `IMAGE 0x0`, `heap 0x0`, `alloc failed`. No menu input. |
| 21:27:36 | 160 / 167 | `[4220545, 4258674)` | During startup: `IMAGE 0x18000`, `heap 0x310000`. Two protection warnings, then [installation](ps5/pm-6faa994/installed.webp) and `mdsl code/rows/source 96 932 1`. |

This was not the [previous control-page failure](#post-restart-retest-0505f4c-installed-6d22234-stopped-at-ctrl-0x0).
`heap 0x0` follows from the missing image address; it is not a second
allocation failure. Two observations cannot separate timing from launch
order or prove that the size reduction fixed allocation.

<details>
<summary>Reproducible build and local checks</summary>

Two clean source trees at `6faa994ccd064402c4c723a0b1c8667a611ebd5a` with
`PANDAMART=1` and separate `WORK` directories produced byte-identical
[builds](../tools/romp/vise-luau/build/build.sh). Local SHA-256:

```text
720b3b33444776db985f13539a2be87e64a88b4c81f0ddb8be2bb2dfcabf4eb0  LeonidaMenu.elf    2911872 bytes
36485a12e46d69b9a42441db12f7e9dc3d95dbe96e888657d429450a25380ddc  LeonidaLoader.elf  3067192 bytes
e4e1e7da70947b66f10974fe45731eacb6f5a016b841e89f2d0632eaa6a19bd3  menu.bin             29174 bytes
```

Both pins and loader blob comparisons passed. The menu contained one
932-row fallback and the 1,179-byte built-in script. PT_LOAD end `0x2f5430`
rounds to `0x2f8000`, or `0x388000` with the 576 KiB heap. The transport
reported 3,067,192 bytes sent each time, not an on-device hash.

On the host, the MDSL suite and both native database comparisons passed.
Removing only the two extension rows restored the original definition.
All 14 [UI tests](UI-UX-REVIEW.md#verification) passed. The shop fixture
passed normally and with ASan/UBSan, with zero new allocation requests over
4,936 catalogue changes and in the owned-quote loop.

</details>

### What the controller showed

L3 + Square opened the native root. For the screenshots, we changed **Button
hints** (`177/2`) from 0 to 1 via the menu bridge and read it back. We
restored and verified 0 before closing. Both roots say **Main Menu**. The
left title field distinguishes them. Both have a dark title strip, a blue
selection, right chevrons and a counter. Only the native root offers R3 Find.

| 21:29:04 · native 1/21 | 21:29:29 · Menu DSL 1/21 | 21:29:58 · plugin loader 11/21 |
| --- | --- | --- |
| ![Debug Menu selected with R3 Find](ps5/pm-6faa994/root.webp) | ![Animations Menu selected, no R3 hint](ps5/pm-6faa994/dsl.webp) | ![Plugin Loader Menu highlighted with chevron](ps5/pm-6faa994/plugin.webp) |

Remote Play supplied the inputs. `page/row` below is zero-based, unlike the
on-screen counter. Up wrapped to [Menu DSL](ps5/pm-6faa994/menu-dsl.webp)
(`0/20`). Cross opened `512/0`. Down held for 2 seconds reached `512/9`;
one tap reached `512/10`. Cross opened [Plugin Loader Menu](ps5/pm-6faa994/loader.webp)
(`569/0`), then Cross opened **Lua/Luau Plugins Menu** (`546/0`). Up skipped
the status row and selected [PandaMart (test)](ps5/pm-6faa994/focus.webp)
(`546/5`, **6/6**). Cross gave the shop focus without changing page or depth.

### Cat trade and quote freshness

We waited through [loading](ps5/pm-6faa994/loading.webp), eight INI reads
and the initial `PM01` read before pressing Cross. These are **test dollars**
and a separate 20-byte inventory, not GTA money or inventory.

| Frame | Input | On-screen quote | Inventory readback |
| --- | --- | --- | --- |
| [21:31:25](ps5/pm-6faa994/cat.webp) | Wait | `buy cat $1500` · `$3000` | `(0, 0, 0, 0)` |
| [21:31:54](ps5/pm-6faa994/owned.webp) | Cross | `buy cat $1500` · `$1500` · `owned` | `(1501, 0, 0, 0)` |
| [21:32:08](ps5/pm-6faa994/sell-cat.webp) | Right | `sell cat $1500` · `$1500` · `owned` | |
| [21:32:10](ps5/pm-6faa994/sell-dog.webp) | Down | `sell dog $3000` · `$1500`; heading `test 2/4` · `insufficient` | |
| [21:32:12](ps5/pm-6faa994/back-cat.webp) | Up | `sell cat $1500` · `$1500` · `owned` | `(1501, 0, 0, 0)` before sale |
| [21:32:43](ps5/pm-6faa994/sold.webp) | Cross | `sell cat $1500` · `$3000`, no `owned` | `(0, 0, 0, 0)` |

Both writes reported 20 bytes. The four little-endian words after `PM01`
store purchase price plus one, not the balance. The dog quote did not persist
when we returned to the cat. We saw no stale quote in these samples and no
`memory limit` anywhere in the successful interval. The 48-byte log slot
cuts off parts of the quotes; the frames show the prices and `owned`.

| After purchase | After dog → cat | After sale |
| --- | --- | --- |
| ![Owned cat and remaining balance](ps5/pm-6faa994/owned.webp) | ![Sell cat restored before Cross](ps5/pm-6faa994/back-cat.webp) | ![Balance restored to 3000](ps5/pm-6faa994/sold.webp) |

Five separate R1 taps selected [vehicles](ps5/pm-6faa994/vehicles.webp),
[homes](ps5/pm-6faa994/homes.webp), [garages](ps5/pm-6faa994/garages.webp),
[yachts](ps5/pm-6faa994/yachts.webp), then **cruise_ship**. No ship purchase
was attempted. Circle [cancelled shop focus](ps5/pm-6faa994/cancel-shop.webp)
at `546/5`; two more taps [returned to `512/10`](ps5/pm-6faa994/plugin-return.webp).

![21:32:52: cruise_ship 1/7, insufficient, cruise_ship $15000000](ps5/pm-6faa994/cruise-ship.webp)

### Group deletion: cancelled, not confirmed

In **Menu DSL → Bodyguard Menu**, the bridge identified **Delete all
bodyguards** at `518/4` (action 14). One Cross replaced the hints with
`Delete group?   X: Confirm   O: Cancel`. Circle restored the hints without
leaving `518/4` or changing the counter (`4/24`). No second Cross was sent.
No `mdsl seq/code/op` followed the last submenu entry through shutdown.

| 21:35:44 · armed | 21:35:46 · after Circle |
| --- | --- |
| ![Red group-delete prompt](ps5/pm-6faa994/armed.webp) | ![Same selection, normal hints again](ps5/pm-6faa994/cancel-group.webp) |

**Input was not isolated from GTA.** The TV volume prompt overlapped the
long menu and changed between Mute and Very Low. The in-game phone opened
on the first trip to Bodyguard Menu. We backed out, dismissed the phone and
re-entered before arming the prompt. After closing the menu (`open=0`,
`0/20`), we [returned the TV to Mute](ps5/pm-6faa994/tv-muted.webp).

<details>
<summary>Timestamped loader evidence, including all 16 VISE messages</summary>

Selected lines from `/data/leonida_loader.log`. The prefix is when the
host read each batch, not when each event ran. We omitted repeated ticks,
relay traffic and unrelated diagnostics. A continuous reread of both ranges
`[4220241, 4258674)` matched the captures joined in order: 38,433 bytes,
SHA-256 `90b40d98007b8263415e9eb93d86851176e82f422f37e7b24a2ac1aebcb20869`.

```text
21:24:49.518  loader build Dec 21 2026 12:43:46, pid 156, flags: BRIDGE NOPATCH LOCKHOOK
21:24:49.518  pid 147, ps5debug ok
21:24:49.518  IMAGE 0x0 T 0x4000 ext 0x8000 heap 0x0 ctrl 0x9200000000
21:24:49.518  alloc failed
21:27:38.355  loader build Dec 21 2026 12:43:46, pid 167, flags: BRIDGE NOPATCH LOCKHOOK
21:27:38.355  pid 160, ps5debug ok
21:27:38.355  IMAGE 0x18000 T 0x4000 ext 0x8000 heap 0x310000 ctrl 0x9200000000
21:27:47.364  warn: dbg_protect page failed off/len/total 1294336 16384 3702784
21:27:47.364  warn: image protect failed
21:28:06.445  hud 0x10330e62c0
21:28:06.445  menu build: OLM Dec 21 2026 12:43:40, flags 0xa81 (padtick 1, divider 10)
21:28:06.445  menu installed: L3 + Square
21:28:06.445  vise ticks/code 0 66 0
21:28:06.445  vise arena cur/peak/size 415840 432208 589824
21:28:06.445  vise log 1 deck-plugin loaded
21:28:06.445  vise arena cur/peak/size 463808 463808 589824
21:28:06.445  vise ticks/code 7 37 0
21:28:24.489  mdsl code/rows/source 96 932 1
21:28:24.489  vise ticks/code 67 37 0
21:29:06.439  vise ticks/code 207 37 0
21:30:09.893  mdsl seq/code/op 1 99 1
21:30:19.228  mdsl seq/code/op 2 99 1
21:31:18.694  fs read /data/leonida/pandamart/pandamart.ini -> {"ok":true,"len":16128,"total":121874}
21:31:18.694  mdsl seq/code/op 3 99 10
21:31:18.694  vise log 2 PandaMart | loading
21:31:18.694  fs read /data/leonida/pandamart/pandamart.ini -> {"ok":true,"len":16128,"total":121874}
21:31:18.694  fs read /data/leonida/pandamart/pandamart.ini -> {"ok":true,"len":16128,"total":121874}
21:31:18.694  fs read /data/leonida/pandamart/pandamart.ini -> {"ok":true,"len":16128,"total":121874}
21:31:18.694  fs read /data/leonida/pandamart/pandamart.ini -> {"ok":true,"len":16128,"total":121874}
21:31:18.694  fs read /data/leonida/pandamart/pandamart.ini -> {"ok":true,"len":16128,"total":121874}
21:31:18.694  fs read /data/leonida/pandamart/pandamart.ini -> {"ok":true,"len":16128,"total":121874}
21:31:18.694  fs read /data/leonida/pandamart/pandamart.ini -> {"ok":true,"len":8978,"total":121874}
21:31:18.694  fs list /data/leonida/pandamart -> {"ok":true,"len":29,"total":29}
21:31:18.694  fs read /data/leonida/pandamart/test-state.bin -> {"ok":true,"len":20,"total":20}
21:31:18.694  vise log 3 PandaMart | test 1/4 | L1/R1 category | buy cat
21:31:53.758  fs write /data/leonida/pandamart/test-state.bin -> {"ok":true,"len":20,"total":20}
21:31:53.758  vise log 4 PandaMart | saving
21:31:53.758  vise log 5 PandaMart | test 1/4 | L1/R1 category | buy cat
21:32:08.982  vise log 6 PandaMart | test 1/4 | L1/R1 category | sell cat
21:32:10.833  vise log 7 PandaMart | test 2/4 | insufficient | sell dog $
21:32:12.695  vise log 8 PandaMart | test 1/4 | L1/R1 category | sell cat
21:32:42.147  fs write /data/leonida/pandamart/test-state.bin -> {"ok":true,"len":20,"total":20}
21:32:42.147  vise log 9 PandaMart | saving
21:32:42.147  vise log 10 PandaMart | test 1/4 | L1/R1 category | sell cat
21:32:45.575  vise log 11 PandaMart | vehicles 1/148 | insufficient | unso
21:32:47.455  vise log 12 PandaMart | homes 1/21 | insufficient | leonida_
21:32:49.328  vise log 13 PandaMart | garages 1/24 | insufficient | del_ri
21:32:51.181  vise log 14 PandaMart | yachts 1/8 | insufficient | yakuruna
21:32:52.988  vise log 15 PandaMart | cruise_ship 1/7 | insufficient | cru
21:33:09.886  vise log 16 PandaMart | cancelled
21:33:58.549  mdsl seq/code/op 4 99 1
21:35:14.775  mdsl seq/code/op 5 99 1
21:37:31.389  vise ticks/code 1881 37 0
21:38:34.241  vise ticks/code 2073 37 0
21:38:34.241  vise ticks/code 0 0 0
21:38:34.241  bridge: game gone, stopping
```

</details>

### Exit and saves

Both runs ended with the PS5's [Close Game](ps5/pm-6faa994/close.webp),
not a forced stop. At 21:38:34 the bridge logged `game gone, stopping`.
We verified [Home](ps5/pm-6faa994/home.webp) and that neither game nor
loader was running. The 121,874-byte INI matched the fixture and `PM01`
was empty. We stopped our Remote Play stream and rechecked at 21:39:05.

Before each launch, two stable inventories matched independently BLAKE3-hashed
backup directories and a live recheck. Both backup sets still matched their
own baselines at handoff. No image was added, removed, resized or restored.

| Identical by filename, length and BLAKE3 | A | B | Total |
| --- | ---: | ---: | ---: |
| HUD to last in-game check, each run | 5/5 | 4/4 | **9/9** |
| HUD to Home, each run | 4/5 | 4/4 | **8/9** |
| Before launch to Home, each run and first baseline to final Home | 2/5 | 4/4 | **6/9** |

`SAVEDATA00` had changed before both deliveries. `SAVEDATAPlayer` had also
changed before the first delivery and by the HUD on the second run. All nine
images matched the second HUD at the checks before input, before the shop,
after purchase, after sale, after cancellation and before exit. Only
`sce_sdmemory` differed between the final in-game check and Home in each run.
`save_equals_post_restart` was **false**. The pattern is consistent with
startup/autosave and exit writes. Hashes alone cannot prove their cause or
rule out damage. No restore or subsequent load test was performed on the
final images.

<details>
<summary>SHA-256 of the per-profile BLAKE3 manifests</summary>

Profile A, [same manifest format as before](#gta-saves-separate-from-the-test-inventory):

```text
21:22:12  0bd6e8262d3a2a9548b7e3f91d3f8a289c06efa1149e209d0dae13e5d9e02479  before first launch
21:24:47  17ebd3bd8af08f14133597463945cc235d1327ee2a81d8b6773a3853733420d3  HUD before first delivery
21:26:45  eeba2c3df8977369cea66f4b13df440be21a4cc603bcda9ea164f931a9c15183  first exit / next baseline
21:27:36  e20be7cdb18aa061f30b430e9fca666cc7c8dc22f8e62a35357159a1dc9a572a  during loading before second delivery
21:28:08  996c33033b9656d1265936fd70cf45d76d173c68e85250008d479dbb2f0ea6f7  second HUD
21:39:05  23f5b4299af9ec28541f11a820b0338ae751a9f4fae5a93cfb9aa0cd9c09c6b5  final Home
```

Profile B retained `7faacb0dd8e8ebb9c5cd493e7944e81180a47dce54c8291fb9826cdf830add26`.

</details>

## Offline image budget investigation

The loader prints addresses for `IMAGE` and `heap`, not allocation lengths.
For the installed control, `0x310000 - 0x18000 = 0x2f8000` mapped bytes.
For the failed candidate, `0x314000 - 0x18000 = 0x2fc000` mapped bytes.
With the 576 KiB (`0x90000`) heap, the respective allocation requests are
`0x388000` and `0x38c000`. The difference is 16 KiB. These observations do
not prove that image size caused the separate control allocation to fail.

Offline builds of both historical revisions matched their published SHA-256
pins. Section sizes explain the accumulated growth:

| Section | `0505f4c` | `3910fc0` | Change (bytes) |
| --- | ---: | ---: | ---: |
| `.text` | `0xe283a` | `0xe110a` | -5936 |
| `.data.rel.ro` | `0x8ba0` | `0x95d8` | +2616 |
| `.rodata` | `0xc2cf4` | `0xc38fc` | +3080 |
| `.rela.dyn` | `0x2b2c0` | `0x2b410` | +336 |
| `.data` | `0x13950` | `0xbd84` | -31692 |
| `.bss` | `0x6abe0` | `0x75f30` | +45904 |

The PT_LOAD end grew from `0x2f5ce0` to `0x2f9430` (+14,160 bytes).
This crossed one 16 KiB boundary. Browser state moved from the initialized
31,648-byte `browsers` object to BSS buffers including `garage_names` and
`outfit_names` (16,384 bytes each), plus `map_names` and `vehicle_names`
(2,048 bytes each). UI changes and shop catalog changes also accumulated;
the 16-slot native-call change alone does not explain the growth.

The candidate uses lossless block-relative object name offsets only with
`OL_PANDAMART`: 13,407 records save two bytes each, with 53 four-byte block
bases, a net data saving of 26,602 bytes. All hashes and names are retained.
The resulting PT_LOAD end is `0x2f5430`, mapped `0x2f8000`, total allocation
`0x388000`. Section alignment makes the mapped saving 16,384 bytes.

Candidate menu SHA-256:
`720b3b33444776db985f13539a2be87e64a88b4c81f0ddb8be2bb2dfcabf4eb0`.
Candidate loader SHA-256:
`36485a12e46d69b9a42441db12f7e9dc3d95dbe96e888657d429450a25380ddc`.
The release ELF pins remain unchanged. The 932-row blob matches pristine
main byte for byte; the unchanged release pins also preserve the 930-row
blob. All 17 generated loader symbol addresses match the candidate ELF,
and both loader blob checks pass. No separate current-image address-check
script was found in `tools/romp/vise-luau/scripts`.

**Budget gate:** the build now enforces the measured control-equivalent
limits: mapped at most `0x2f8000` and mapped + 576 KiB heap at most
`0x388000`. The installed control and the unchanged standard build
(`0x2c4000` mapped) both fit; the 16 KiB-reduced candidate sits exactly on
the control figure. This is an observation from the one installed control,
not proof of allocator safety.

The allocation sequence in `LeonidaLoader/source/main.c` remains unchanged.
Moving the control allocation first changes the debug server's allocation
history; no offline test establishes that this preserves the successful
control route. A different hint would violate the fixed `CTRL_ADDR` contract
shared by the loader, menu and host tools. The current request is already
one 16 KiB page, so requesting less has no demonstrated page saving and
would no longer reserve the declared control-page extent. No reordered
allocation, alternate hint or smaller request is included. The [subsequent
console run](#6faa994-the-shop-installed-during-startup) tested this pair.

## Post-restart retest: `0505f4c` installed, `6d22234` stopped at `ctrl 0x0`

**The image allocation succeeded on both builds. Only the control installed.**
After file access returned, `0505f4c` reached the embedded 932-row menu. On
three fresh launches of `6d22234`, the loader reported a nonzero image and
heap but no control page. This is different from the [earlier `IMAGE 0x0`
failures](#allocation-control-the-previously-working-pair-also-failed).

The [loader](../LeonidaLoader/source/main.c) prints `alloc failed` if **any**
of `IMAGE`, `T`, `ext` or `ctrl` is zero. Only `ctrl` was zero on the three
candidate runs. The heap offset matched the mapped image in every run. The
log does not say why the separate control-page request failed. The control
ran first, so these results do not isolate build from session order, prove
exhaustion or establish a size limit.

### Console record, 22 December 2026

The first post-reboot inventory matched the nine pre-reboot images. With
GTA closed, we stopped the resident menu loader and watcher before the
control run. No autoload files were changed. Each row represents a separate
GTA process and one delivery. Times are **host readbacks in CET**, not the
PS5 clock or the fixed build stamp.

| Pair | Game / loader PID | Delivery | Loader log byte range | Result |
| --- | --- | --- | --- | --- |
| `0505f4c` | 95 / 104 | Apartment HUD | `[4213626, 4219329)` | Installed despite two warnings; 932 rows, VISE ticks |
| `6d22234` | 108 / 117 | Apartment HUD | `[4219329, 4219633)` | `ctrl 0x0`, no menu |
| `6d22234` | 121 / 130 | Apartment HUD | `[4219633, 4219937)` | Same result after a fresh start |
| `6d22234` | 134 / 141 | During startup | `[4219937, 4220241)` | Same result before gameplay; GTA subsequently reached the apartment |

Selected lines from `/data/leonida_loader.log`. A second continuous read
matched the four captures joined in order (6,615 bytes, SHA-256
`e195cc8c726c734aa5a875dfb9b79724c72a1c6d54ed84a6986c669cbca37fe1`).

```text
20:46:46.747  loader build Dec 21 2026 12:43:46, pid 104, flags: BRIDGE NOPATCH LOCKHOOK
20:46:46.747  pid 95, ps5debug ok
20:46:46.747  IMAGE 0x18000 T 0x4000 ext 0x8000 heap 0x310000 ctrl 0x9200000000
20:46:51.105  warn: dbg_protect page failed off/len/total 688128 16384 3702784
20:46:51.105  warn: image protect failed
20:47:10.321  hud 0x1032668000
20:47:10.321  menu installed: L3 + Square
20:47:10.321  vise log 1 deck-plugin loaded
20:47:19.117  vise arena cur/peak/size 578400 578400 589824
20:47:26.818  mdsl code/rows/source 96 932 1
20:47:26.818  vise ticks/code 57 37 0
20:48:14.774  bridge: game gone, stopping
20:49:54.570  loader build Dec 21 2026 12:43:46, pid 117, flags: BRIDGE NOPATCH LOCKHOOK
20:49:54.570  pid 108, ps5debug ok
20:49:54.570  IMAGE 0x18000 T 0x4000 ext 0x8000 heap 0x314000 ctrl 0x0
20:49:54.570  alloc failed
20:53:14.681  loader build Dec 21 2026 12:43:46, pid 130, flags: BRIDGE NOPATCH LOCKHOOK
20:53:14.681  pid 121, ps5debug ok
20:53:14.681  IMAGE 0x18000 T 0x4000 ext 0x8000 heap 0x314000 ctrl 0x0
20:53:14.681  alloc failed
20:55:46.700  loader build Dec 21 2026 12:43:46, pid 141, flags: BRIDGE NOPATCH LOCKHOOK
20:55:46.700  pid 134, ps5debug ok
20:55:46.700  IMAGE 0x18000 T 0x4000 ext 0x8000 heap 0x314000 ctrl 0x0
20:55:46.700  alloc failed
```

`games_stop` reported `sigkill` for the control. For all three candidate
runs we used **Close Game** on the PS5 and checked for process exit, not
just Home focus. At 20:58 neither GTA nor the loader was running. Remote
Play crops show the game and system UI, **not** a working candidate menu:

| 20:47:27 · control after 932 rows | 20:53:21 · second candidate after failure | 20:58:08 · final Home |
| --- | --- | --- |
| ![Apartment and HUD on the control](ps5/pm-6d22234/control.webp) | ![GTA still running after the loader exited](ps5/pm-6d22234/after-ctrl.webp) | ![Play Game at handoff](ps5/pm-6d22234/home.webp) |

Third candidate: [20:55:42, launching](ps5/pm-6d22234/startup.webp) ·
[20:56:39, Close Game selected](ps5/pm-6d22234/close.webp).

### What remains unverified

No candidate interval contained `menu installed`, MDSL or VISE ticks. We
therefore did not press L3 + Square or navigate to **Menu DSL → Plugin Loader
Menu → Lua/Luau Plugins Menu → PandaMart (test)**. There is no console evidence
for the title strip, chevrons, hints, counter, cat purchase or sale, quote
freshness, five R1 presses to `cruise_ship`, or arming and cancelling a group
deletion. With no VM ticks, the absence of `memory limit` lines tells us
nothing about the status fix.
The INI matched the 121,874-byte fixture throughout the checks, and `PM01`
remained `(0, 0, 0, 0)`.

### Reproducible build and host checks

Two separate `WORK` directories using `PANDAMART=1` and the [pinned build
script](../tools/romp/vise-luau/build/build.sh) at
`6d22234f698b13b704dee198040caeea80a6c833` yielded byte-identical artifacts.
Local SHA-256 and sizes:

```text
146e185da5cbbfa408fb147580d48163981470746a17cbb8d36cb7ab0c03b51e  LeonidaMenu.elf    2928208 bytes
20d12278c18e88756475a8fbe2f791cb5cef43e5424f3e0eef478b746216ea0c  LeonidaLoader.elf  3083576 bytes
e4e1e7da70947b66f10974fe45731eacb6f5a016b841e89f2d0632eaa6a19bd3  menu.bin             29174 bytes
```

Both loaders contained their exact menu. The candidate mapped `0x2fc000`
(`0x38c000` with heap) and contained the 1,179-byte built-in script. The
unchanged `0505f4c` pair matched the pins below. The transport reported
3,116,344 bytes sent for the control and 3,083,576 for each candidate, not
on-device hashes. Neither the build stamp nor 932 rows identifies the pair.

**Host only:** the MDSL tests and both database comparisons passed. Removing
the two shop rows restored the default definition. The [shop test](../compat/pandamart/menu/host.c)
passed normally and with ASan/UBSan, including the owned cat, mode and item
changes, sale, and `cruise_ship 1/7 | insufficient` with `cruise_ship $15000000`.
It recorded zero new allocation requests across 4,936 catalog changes and
the owned-quote loop. All 14 [UI tests](UI-UX-REVIEW.md#verification) passed.

### Save comparison

Before each launch, two stable inventories matched fresh, independently
BLAKE3-hashed copies of **all nine** images and a live recheck. At handoff
all four backup sets still matched their own baselines. No images were
added, removed, resized or restored. Each exit inventory matched the next
pre-launch inventory.

| Compared with Home | A | B | Total identical |
| --- | ---: | ---: | ---: |
| Before each launch vs its own exit, also first baseline vs final Home | 2/5 | 4/4 | **6/9** |
| Apartment HUD vs the same run's exit | 4/5 | 4/4 | **8/9** |

In every run `SAVEDATA00` and `SAVEDATAPlayer` differed by the HUD check.
Both changes preceded delivery in the first three runs. During the early
launch only `SAVEDATA00` had changed before delivery. From HUD to the last
in-game check all nine matched. Only `sce_sdmemory` changed between that
check and Home. `save_equals_post_restart` was **false**. Hash differences
alone do not establish corruption.

SHA-256 of profile A's [BLAKE3 manifests](#gta-saves-separate-from-the-test-inventory):

```text
20:42:22  1ba62b18b263b6c6e3454ec5ad33356b16bd6c5479dfb90557615e468ffae2ad  initial
20:48:29  3981f413fd6f92c755457deb452149a970b504ad4721437140762a3189115b51  control exit
20:51:54  c0e1fbc217e31be636bf29b974bf8c62bc660a2ae5db1947efb63d1c8dde0cd5  candidate 1 exit
20:55:08  d2bcd0c49bfb1f570afb1dde3912781b3970aceb538a3b8f8a0ba3040dcbec07  candidate 2 exit
20:58:07  0bd6e8262d3a2a9548b7e3f91d3f8a289c06efa1149e209d0dae13e5d9e02479  final recheck
```

Profile B retained `7faacb0dd8e8ebb9c5cd493e7944e81180a47dce54c8291fb9826cdf830add26`.

## Full PS5 restart: Remote Play returned, save access did not

**At 19:43 the restart was confirmed, but the allocation retest was still pending.**
GTA was closed before the restart. No loader was sent in that session. The
`alloc failed` entries below predate the restart.

| Host time (CET) | Observation |
| --- | --- |
| 19:38:54–19:38:59 | Two inventories matched. Copied the GTA saves for each profile to a new directory, hashed each copy with BLAKE3 and rechecked the sources. All nine matched by name, size and digest (A: 5/5, B: 4/4). |
| 19:39:12.839 | The engine accepted `power_control` with `action=reboot`, not standby. |
| 19:39:17.932 | Remote Play session 6 ended with `Server shutting down`. |
| 19:39:48.485 | Session 7 connected. A fresh frame at 19:40:01 showed the PS5 Welcome screen. |
| 19:42:45–19:42:55 | After the engine's startup wait, status and loader-log access returned `helper_not_ava1`. One guarded helper start attempt and a save directory read returned the same error. Remote Play still showed Home. |

These were **pre-reboot** backups. The later retest above verified the
post-reboot inventory and new copies before launching `0505f4c` first.

### Offline checks, not console results

Both `PANDAMART=1` pairs matched their revision's SHA-256 pins and contained
exactly the expected menu ELF. `0505f4c` was the unchanged control. The
candidate was rebuilt from `7db46ec`, the main revision at build time.

| Revision | Menu SHA-256 | Loader SHA-256 |
| --- | --- | --- |
| `0505f4c` | `48b83bf18912b2af21e6cd058f8392ec234da747cd097e273764f4e68fedc6cd` | `a6532ab2ef10d3ca0326bfb92d4d363f33bf4291ab12e86e68941f4c1f1ecba6` |
| `7db46ec` | `146e185da5cbbfa408fb147580d48163981470746a17cbb8d36cb7ab0c03b51e` | `20d12278c18e88756475a8fbe2f791cb5cef43e5424f3e0eef478b746216ea0c` |

The [shop fixture](../compat/pandamart/menu/host.c) passed normally and with
ASan/UBSan. It checked the cat trade, selection changes and five R1 presses
leading to `cruise_ship 1/7 | insufficient` and `cruise_ship $15000000`.
The host recorded zero new allocation requests across 4,936 catalog changes
and the owned-quote loop. All 14 [UI tests](UI-UX-REVIEW.md#verification)
passed. On-screen titles, counters, quote freshness, transaction receipts
and cancellation of the group-delete prompt still need a live check.

## Allocation control: the previously working pair also failed

**The `28d8bd8` failure was not caused by an increase in the requested size.**
On 22 December the same `0505f4c` pair that had reached the shop failed on a
fresh launch, as did `c4452ab`. Treat the console session as the blocker.
The log does not distinguish an unavailable region from an invalid allocation
reply or the loss of the game process. No smaller heap or new size limit is
justified by these results.

### Image budget

The [loader](../LeonidaLoader/source/main.c) rounds the largest `PT_LOAD`
`p_vaddr + p_memsz` (including BSS) up to 16 KiB, then requests **one block**
for that image plus `LIBC_HEAP_SIZE` (`0x90000`, 576 KiB since `1642cf5`).
The control page is separate. `heap 0x0` follows from `IMAGE 0x0`; it is not
another failed heap request. `IMAGE 0x0` means none of the three replies
passed the loader's address checks. It is not a recorded out-of-memory code.

| Revision | Variant | Last load end | Mapped | With heap | Local SHA-256 prefixes: menu / loader |
| --- | --- | ---: | ---: | ---: | --- |
| `0505f4c` | PandaMart | `0x2f5ce0` | `0x2f8000` | `0x388000` | `48b83bf1` / `a6532ab2` |
| `28d8bd8` | PandaMart | `0x2f4a90` | `0x2f8000` | `0x388000` | `01b660cf` / `24f25371` |
| `c4452ab` | PandaMart | `0x2f9430` | `0x2fc000` | `0x38c000` | `053e70d0` / `b3122ea6` |
| `7db46ec` | PandaMart, offline only | `0x2f9430` | `0x2fc000` | `0x38c000` | `146e185d` / `20d12278` |
| `c4452ab` | Default, offline only | `0x2c11b0` | `0x2c4000` | `0x354000` | `76199b5f` / `aa91b087` |

All pairs matched the pins at their respective revisions and contained the
exact menu ELF. Both `c4452ab` variants were rebuilt locally. The `1f7aa97`
PandaMart rebuild also matched `c4452ab` byte for byte. The
[opt-in build check](../tools/romp/vise-luau/build/build.sh) has rejected
mapped images `>= 0x300000` since `0505f4c`. The historical
[`0x390000` failure](../tools/romp/vise-luau/BUILD.md) is a data point, not
a measured cutoff. The old and `28d8bd8` requests are both 32 KiB below it;
`c4452ab` is 16 KiB below it. The loader source changed only in comments
between `0505f4c` and `c4452ab`.

### Two fresh launches after the earlier three failures

In the earlier [successful shop session](#wp4b-remote-play-on-the-opt-in-build),
loader PID 408 logged `IMAGE 0x18000 T 0x4000 ext 0x8000 heap 0x310000 ctrl 0x9200000000`
and `menu installed` (log range `[3847545, 3848522)`). The difference
`0x310000 - 0x18000 = 0x2f8000` confirms the old mapped size on the console.

For both new runs Remote Play showed the apartment and game prompts **before**
delivery. No controller input. The transport reported 3,116,344 and 3,083,576
bytes sent respectively, not hashes on the console. Selected lines from
`/data/leonida_loader.log` (host readback time, CET):

```text
19:26:00.042  loader build Dec 21 2026 12:43:46, pid 459, flags: BRIDGE NOPATCH LOCKHOOK
19:26:00.042  pid 450, ps5debug ok
19:26:00.042  IMAGE 0x0 T 0x4000 ext 0x8000 heap 0x0 ctrl 0x0
19:26:00.042  alloc failed
19:27:41.356  loader build Dec 21 2026 12:43:46, pid 472, flags: BRIDGE NOPATCH LOCKHOOK
19:27:41.356  pid 463, ps5debug ok
19:27:41.356  IMAGE 0x0 T 0x4000 ext 0x8000 heap 0x0 ctrl 0x9200000000
19:27:41.356  alloc failed
```

The reread of `[4212986, 4213585)` matched the two captures joined at offset
`4213281` (599 bytes, SHA-256 `22ddb0ebe7bc6dc19762ce469bf40e4d35222ebba169b3a3d3a9cbd91fac4d00`).
Neither session reached `menu installed` or VISE ticks. On `0505f4c` both
processes were already gone at the first check. On `c4452ab` only the loader
exited. The game was still visible; `games_stop` reported `sigkill` for PID
463. At 19:29 the PS5 was home with neither game nor loader running. No
console reboot or save restore was performed.

Before **each** launch two stable inventories of both profiles matched new,
independently BLAKE3-verified backups. Both backup sets still matched at
handoff. In each trial **6/9** save images matched the pre-launch baseline
(`save_equals_post_restart: false`), **8/9** matched the pre-delivery HUD
snapshot. On profile A, `SAVEDATA00` and `SAVEDATAPlayer` had already changed
before delivery; only `sce_sdmemory` differed between HUD and home. Names
and sizes were unchanged. Profile B, the INI and the empty `PM01` inventory
were unchanged. Hash differences alone do not establish corruption.

## Retest on `28d8bd8`: loader allocation failed before menu startup

**The new pair did not reach the shop.** Three fresh game sessions produced
`alloc failed` before `menu installed`. The logs contain no MDSL load result,
VISE tick or shop receipt. In particular, zero `memory limit` messages in this
interval say nothing about the [owned-quote fix](PANDAMART-PORT.md#owned-quotes-under-memory-pressure).
The successful trades and stale quotes below belong to the **older** pair.

### Build and delivery

Two [opt-in builds](PANDAMART-PORT.md#wp4b-built-in-test-shop-offline) from
`28d8bd8008693fdd696b4204617523609df4b3d3` in separate work directories
matched each other byte for byte and passed both SHA-256 pins in
[`build.sh`](../tools/romp/vise-luau/build/build.sh). Local artifacts:

```text
01b660cfc5ced72911b4b2a3849ba95eb5a55bfdd30e902cf88d09bcec2d5edc  LeonidaMenu.elf    2910640 bytes
24f2537199cd72709a4a445e758a4610f50d2a5cb63215c1fde145571a81aaf1  LeonidaLoader.elf  3067192 bytes
e4e1e7da70947b66f10974fe45731eacb6f5a016b841e89f2d0632eaa6a19bd3  menu.bin             29174 bytes
```

The loader contained exactly that menu. The menu contained one 932-row
fallback and one 802-byte shop script. Removing the two shop rows restored
the 930-row definition; the optional database check gave the same binary
for each variant as its TSV-only build. These are **offline** checks. The
transport reported 3,067,192 bytes sent each time, not an on-device hash.

The old `48b83bf1` and new `01b660cf` menu images both round to `0x2f8000`
with BSS, or `0x388000` with the 576 KiB heap. The old pair had run on this
console. Neither the file sizes nor this calculation explain the failure.

### Console record

CET (UTC+01:00), 22 December 2026. Times below are **host readbacks**,
not the pinned build timestamp or the PS5 clock. The continuous loader-log
range `[4212083, 4212986)` was read back twice and compared byte for byte
(903 bytes, SHA-256 `f28bd72e7c4c2da550d68614b197de710c3e4285a8b28f67c51adaaeec766ff2`).
These are the relevant lines; unrelated startup diagnostics are omitted.

```text
18:34:03.834  loader build Dec 21 2026 12:43:46, pid 422, flags: BRIDGE NOPATCH LOCKHOOK
18:34:03.834  pid 415, ps5debug ok
18:34:03.834  IMAGE 0x0 T 0x4000 ext 0x8000 heap 0x0 ctrl 0x9200000000
18:34:03.834  alloc failed
18:37:08.087  loader build Dec 21 2026 12:43:46, pid 433, flags: BRIDGE NOPATCH LOCKHOOK
18:37:08.087  pid 426, ps5debug ok
18:37:08.087  IMAGE 0x0 T 0x4000 ext 0x8000 heap 0x0 ctrl 0x0
18:37:08.087  alloc failed
18:38:51.049  loader build Dec 21 2026 12:43:46, pid 446, flags: BRIDGE NOPATCH LOCKHOOK
18:38:51.049  pid 437, ps5debug ok
18:38:51.049  IMAGE 0x0 T 0x4000 ext 0x8000 heap 0x0 ctrl 0x9200000000
18:38:51.049  alloc failed
```

On the first two attempts the loader was sent during startup. The first
session showed a black game area; the second returned to PS5 home. On the
third, we waited until the apartment and game HUD were visible. Remote Play crops:

| [18:38:45, before delivery](ps5/pm-28d8bd8/apartment.webp) | [18:39:05, after failure](ps5/pm-28d8bd8/after-late.webp) | [18:40:02, PS5 home](ps5/pm-28d8bd8/end.webp) |
| --- | --- | --- |
| ![Apartment and game prompts](ps5/pm-28d8bd8/apartment.webp) | ![TV content changed; game prompts still visible](ps5/pm-28d8bd8/after-late.webp) | ![Play Game on the PS5 home screen](ps5/pm-28d8bd8/end.webp) |

By 18:39:57 neither the game nor the loader was running. The captures do not
establish why the game exited. No controller input was sent. The title strip,
hints, `Info` counter, chevrons, group-delete prompt and its cancellation
remain [unverified on this build](UI-UX-REVIEW.md). No quote or balance was
observed. Before and after, the INI matched the 121,874-byte fixture and the
20-byte test inventory read `PM01` + `(0, 0, 0, 0)`.

### Save checks across the three launches

Before **each** launch, two stable inventories of both profiles matched
separate, independently hashed backups and a final live check. The original
backup still matched the initial nine images at handoff. No saves were
restored. No image was added, removed or resized. The comparisons use each
file's name, size and BLAKE3, not the directory timestamp.

| Compared with the final inventories (18:39:58, 18:40:00, 18:40:33) | A | B | Total identical |
| --- | ---: | ---: | ---: |
| Before first restart, 18:33:28 | 2/5 | 4/4 | **6/9** |
| In the apartment, before third delivery, 18:38:46 | 4/5 | 4/4 | **8/9** |
| After third delivery, 18:39:06 and 18:39:08 | 4/5 | 4/4 | **8/9** |

`SAVEDATA00` and `sce_sdmemory` already differed from the initial inventory
after the first restart. `SAVEDATAPlayer` also differed by the time the
apartment appeared, **before** the third delivery. Only `sce_sdmemory`
changed again between the apartment and the final home-screen checks.
`save_equals_post_restart` was **false**. The three changed names match the
pattern seen around earlier launches, but hashes alone cannot distinguish
autosave activity from damage. No gameplay or restore test followed the exit.

SHA-256 of profile A's manifests, in the [same format as the earlier trial](#gta-saves-separate-from-the-test-inventory):

```text
18:33:28  d7dbe57e67c19fd346a7a0f7ea80e09ae9d67c134f3a5c60a0ed4fa7b1043106
18:36:32  70ce1811b959416a0b6a64adf254e72baf551dbf96f17392e5d438db3f312ed4
18:37:53  b971bcaf37bba1f3b4a8638d0ffc7abdb8504b69ae948594758148b61f3d57ba
18:38:46  07d14869021c486cc19146ec08bddb62e318b7e39d06dc8f67fc9271da0b8ecf
18:40:33  d005ce74d9bb808972729cef2bdf8e1a7ce959434898a873d455776a0c1cf174
```

Profile B retained `7faacb0dd8e8ebb9c5cd493e7944e81180a47dce54c8291fb9826cdf830add26` throughout.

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

The standalone [shop script](../tools/romp/vise-luau/tests/scripts/shop.luau) was compiled with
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
