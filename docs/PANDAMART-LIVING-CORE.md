# PandaMart v7 · train, dress and pets (host only)

The second half of [slice 6b](PANDAMART-V7-BEHAVIOUR-PORT.md) lives in [living](../compat/pandamart/living/), adapted from PandaMart v7 `e1732d8` (MIT): `shopfitness`, `shopgymmotion`, `shopwardrobe`, `shopgarments`, `shoplook`, `shoppets`, `shoppetlist`, `shoppetspots`, `shoppetspace` and `shopetpassive`. Furnishing (`shoplayout`, `shopfurniture`, `shopfurnitureplan`) is not part of it. The garment table keeps its [wardrobe notice](../compat/pandamart/WARDROBE-NOTICE.txt).

**No production adapter is installed.** Nothing here writes a stat, hooks a pin, equips an item, streams an outfit or makes a ped. The host fills the sights, the core returns `Intent`s, and the host applies them through its single script-tick owner and reads each effect back. The tests use a fake host; they prove the state machines, not console behaviour.

## Modules

| Module | v7 source | What it decides |
| --- | --- | --- |
| `fitness` | `shopfitness` | One stamina rank gain per character per in-game day, the paired statistic, the saved stats, the `t` lines |
| `gym` | `shopgymmotion`, the `Gym` pin handoff of `shoprooms` | Which of the mod's pieces answers a pin, the set that guards the exit, the weight following the hands and its return |
| `wardrobe`, `garments` | `shopwardrobe`, `shopgarments`, rules of `shoplook` | The protagonist's own closet, browsing, equip, then the separate visible check |
| `pets`, `species`, `spots` | `shoppets`, `shoppetlist`, `shoppetspots` | Per-home purchases, free switching, one animal per spot, the `pets` lines |
| `space`, `passive` | `shoppetspace`, `shopetpassive` | Where an animal may stand; the non-contact watch |
| `house` | the pet half of `shopstaff` | Request, set up, remake once, release on exit |

## Joining the homes core

The [homes core](PANDAMART-HOMES-CORE.md) keeps the fixtures, the room and the main loop. The host connects them:

- `pandamart_homes::Intent::Train`: read the player hash, the epoch and the two ranks, call `Fitness::train`, and show its `Outcome` after homes' `WorkedOut` line. As in v7 only the mod's own Work out spots train; a set on a pinned piece does not.
- `Gym::set_live().is_some()` fills `gym_set_live` in homes' entry and staff sights. Whether the three pin hooks exist is homes' `gym_ready` for the `workout:*` packs.
- `Wardrobe::tick` runs where v7 runs it: after homes' wake chooser and lie-down, before its spot lines. On `Prompt::Hold` drop homes' Home offer. Both emit a chooser intent for v7's one chooser. `notice_up` is homes' result line. The `wardrobe` fixture and its place come from homes' `Fixtures`.
- `Pets::tick` switches `pet:macaw`, `pet:cat`, `pet:dog` or `pet:iguana` on in homes' `Fixtures`. Restore the fixtures first, then `Pets::restore`.
- The bird's side table is asked by `House` (`AskStand`); the homes room table does not make it. Include it in `furnishings`, with the other props of this room.
- `house::Sight::staff` is the place of each homes staff member standing or requested. Leave `House::is_ours` handles out of homes' ambient clearance.
- On a load call `Wardrobe::reset`, `Gym::default()` and `Motion::reset` with the held weight's reading (a weight still there is put back and gets its collision again), and restore the two save-line sets. Do not reset `House` on a load: v7 keeps its staff list, so the next tick keeps the animals still wanted, lets go of the rest and sees a creation in flight land. On a new world call `House::reset` as well.
- Fill `house::Sight::spawn_allowed` with v7's `spawn_allowed` (the script entity table is not at its reserve). No animal is asked while it is false.
- `World::stand_refused` reports a side table whose creation was refused at once. It is asked again after 400 ms, six asks in all; one that then failed stays failed until the bird is deselected or he leaves.
- `gym::Sight::hands` follows v7's rule: the `ph_l_hand`/`ph_r_hand` pair first (joaat), else `skel_l_hand`/`skel_r_hand`; a pair counts when both bone indices are above 0 and differ; the pair chosen at the start of a lift is kept for the whole lift.
- `wardrobe::Sight::equip_ready` is v7's gate to open the chooser; `helpers_ready` is read when he chooses an item and gives "Wardrobe unavailable." without them.
- `pets::name` is the species' full name, as v7's status lines give it.

Pets belong to the home, not to the character. The wardrobe and the stamina day are per character.

## Differences from v7

- The wallet charges a new animal in the same tick (`Wallet::charge`, the price's setting name). v7 starts a money ticket and reads it later. A short balance is `NotBought` with the wallet's error.
- Writes are intents, so read-backs move to the next tick: the weight's collision is checked one frame after it is asked off, a pet's calm one tick after its protections, a deleted pet one tick after the request. v7 reads each in the same call.
- `Intent::Dress` is answered with `Wardrobe::queued`. An unanswered request ends after 2.5 s as unconfirmed; v7 has the answer at once.
- A weight whose set was replaced is restored on one frame and the new one begins on the next.
- v7 makes the bird's side table as a room prop whenever the home's `pet:macaw` fixture is on, as soon as the room loads. Here `House` asks for it once the player is inside and the bird is selected, and retries a creation refused at once as v7's maker does.
- A side table that failed after its six asks is not asked again until the want changes. v7's maker asks again for any failed prop.
- A second `t` line for one character replaces the first; at most eight are kept.
- One change in the homes core: `Fixtures::pose` no longer copies the model name when it is already lower case, so the wardrobe tick does not allocate.

## Left out

- The phone pages of the pet shop (rows, pictures, detail texts, "Buy an eligible home" line). `Pets::button` gives each button's state.
- `dealer_owned` and `dealer_add` of `shopwardrobe` (the clothing dealer, slice 12).
- The raw outfit code of `shoplook`: the ped pool lookup, the ten title functions with their byte signatures and the collection reads. The core keeps the story-model check, the top replacement rule and the order of the steps.
- Item names (the host names `Line::Choice::item`), the pin hook installation, the large-pet trial (`shoppettrial`), the probes, `LARP_*` test switches and audit logs.

## Native IDs and refusals

`native.rs` names the fourth `native(...)` argument of v7's `crates/modsig/src/table.rs`. The [audit test](../compat/pandamart/living/tests/native.rs) finds a handler in the [native table](../tools/romp/sdk-native-table/data/native_table.tsv) for every ID in it, and every apply and read is refused. A handler address proves neither layout nor behaviour. `Dress` is refused as not a native: v7 reaches the outfit through image offsets of its PC build, for which this repository has no PS5 equivalent. **The visible half of the wardrobe therefore has no route on the console yet.**

`tests/steady.rs` runs 4,000 steady ticks (five animals standing, a weight held, the wardrobe chooser open, a gain already taken) with no allocation. Making a pet, opening the wardrobe and a stamina gain may allocate.

## Not proven

- No intent has been applied on a console. Stat writes, pin hooks, bone reads, equips, ped and prop requests and the passive protections are all unverified there.
- The character hashes, stat ids, garment ids, pet models, spots, footprints and timings are v7's values, measured by its author on his PC build. Which of the 53 models load on PS5 is unknown.
- That the rank changes real stamina, that a protected animal never fights or blocks, and that the room is empty after a real interior unload are not shown by the fake host.

## Reproduction

```sh
cd compat/pandamart
cargo test --locked --offline --manifest-path living/Cargo.toml
./test.sh
```
