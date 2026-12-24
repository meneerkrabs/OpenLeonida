# PandaMart cruise ship: test-funded deed purchase (stage 1a)

**This is a menu-side test purchase only.** It does not spawn, board or drive a ship, does not touch GTA story saves or cash, and does not sell the real ship. It implements the first purchase receipt of the [v7 behaviour port](PANDAMART-V7-BEHAVIOUR-PORT.md); stages 1b to 1f remain open.

## What works

- The catalogue row `cruise_ship` (category 5, row 0) is purchasable with Cross when the shop cursor is on it and buy mode is selected. Other catalogue rows stay quote-only; upgrades do not sell yet.
- The fictional test fund is $20,000,000 in a separate `/data/leonida/pandamart/cruise-deed.bin` (24 bytes, little endian): `PMD1`, `spent` (price + 1; zero = unowned), flags, home X/Y/heading as f32 bits. A default $15,000,000 ship leaves $5,000,000. A configured price above the fund returns `insufficient funds`; a duplicate buy returns `already owned`.
- The file is loaded on shop open and written through the existing asynchronous file service. It is separate from the 20-byte `test-state.bin` PM01 inventory and never writes a GTA save. A malformed deed record fails closed (`error: deed state`).
- The saved ship pose is the home pose from the ship core: X=1500.0, Y=-2600.0, heading 0. The validator rejects any other pose bits until saved poses are supported. No executable ship rig or trajectory is implied.

## Console evidence (2026-12-24)

- Console evidence used menu sha256 `6b604046aa260838cd31199378c9c99163cb9ce6e9bb674c9baf87a82e2a9fca`, loader sha256 `2e143fa4786e85ae126f01d57311d2e99e815cedaf4a542a277e0aad48332f1f` (PANDAMART=1 build, manifest proof passes). A later host-only hardening check rejects non-home pose bits; its rebuilt hashes are different, so this evidence stays tied to the stated build.
- GTA VI ran as pid 303; loader log showed `menu installed: L3 + Square`, `bridge: mailbox 0x26cd10, holding /data/leonida/loader.lock` and advancing VISE ticks.
- After selecting `cruise_ship` the status was `cruise_ship 1/7 | quote | cruise_ship $15000000`. One Cross produced `fs write /data/leonida/pandamart/cruise-deed.bin -> {"ok":true,"len":24,"total":24}`, `saving`, `loading`, then `cruise_ship 1/7 | owned`.
- Readback bytes: `504d4431 c1e1e400 00000000 0080bb44 008022c5 00000000` (PMD1, spent 15000001, flags 0, X 1500.0, Y -2600.0, heading 0). Screenshot: [cruise-deed-bought.jpg](ps5/cruise-deed-bought.webp).
- After Circle cancel and reopening the shop, navigating back to the row again showed `cruise_ship 1/7 | owned`. The PM01 `test-state.bin` kept its old mtime (1797972445); all five GTA save images matched before and after the purchase, and the game process stayed alive.

## Still open

Blocking 1b: spawning or finding a stationary owned ship rig, boarding it with a verified passenger pose, going ashore and reboarding at the remembered pose. The existing deck/steer code is host-tested only and its heading gate remains disabled. Later stages add a live wallet/receipt path, captain routes, helm motion, lifts and fixtures.
