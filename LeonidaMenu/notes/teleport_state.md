# Teleport state progression

`tp_update` reconstructs the inlined `teleport_tick` block 0xa33a–0xade8, including its internal out-of-line branch targets. The earlier teleport request dispatcher, including saving and restoring `g_tpSaved`, setting `g_tpHasSaved`, and selecting `g_tpSeat`, is outside this block; it initializes the state through the start helpers or constructs the same initial state. This block does not read those globals.

## State fields and Foundation rename request

The split globals are logically one `TeleportState`. Suggested names, preserving types and order in `src/globals.h`:

| Current | Suggested | Meaning |
|---|---|---|
| `active` | `active` | Exactly 1 enables progression; cleared if the player entity is unavailable or on finish. |
| `phase` | `phase` | 1 waits for the destination scene; all other values probe ground. |
| `field3` | `collision_ready_frames` | Consecutive positive collision-ready observations during probing. |
| `field4` | `phase_frames` | Failed ground-probe count or scene-wait count, reset on entry to phase 1. |
| `field5` | `scene_handle` | Scene request handle returned by 0x6fd8050. |
| `field6`, `field7` | `target_x`, `target_y` | Requested XY; may be replaced by a vehicle-node result. |
| `field8` | `heading` | Heading passed to the position handler; node heading is converted from degrees to radians. Start helpers may use 1e9 as a sentinel. |
| `field9` | `probe_z` | Ground query height; retries at 1000 after collision is ready, or at node Z + 3. |
| `field10` | `stream_z` | Height used for collision/streaming requests and temporary positioning. |
| `x`, `y`, `z` | `fallback_x`, `fallback_y`, `fallback_z` | Fallback position selected by the start helper; not always the player's original location. |
| `field14` | `ground_z` | Most recently accepted ground height, used after scene loading. |

## Phases

* Inactive: no calls. If active, fetch the player, issue the entity-coordinate query, and select the current vehicle if present. A null player cancels silently.
* Ground probing (phase != 1): query ground at target XY and `probe_z`. A nonzero result usually accepts the returned Z. Result 1 in a vehicle first attempts a vehicle-node lookup, except for resolved vehicle class bytes 9 or 10. A successful node lookup replaces target XY, probe height, and heading, then waits until the next frame.
* A ground hit starts a scene at XY and ground Z + 1. Only a full 64-bit result in 1..0xFFFFFFFE is activated (marker 24) and enters phase 1 with its frame counter reset. Marker 36 means a nonzero result was rejected before narrowing. It precedes the normal zero-handle path (marker 28, immediate finish including scene stop).
* On ground miss, increment the phase counter; at 901 failures, finish at the fallback and play sound 6. Otherwise sample collision readiness at the streaming position. Sixteen consecutive ready results cause a second probe from Z 1000 if the prior height was below 999, or fallback with sound 6 otherwise. Continue requesting streaming and repositioning the selected entity at the streaming position each frame.
* Scene wait (phase 1): check the scene handle. Zero, 0xFFFFFFFF and UINT64_MAX mean not ready. While not ready, increment the counter and reposition at the streaming position for counts below 151. On readiness or timeout, finish at ground Z + 1.

`tp_finish` performs the same final entity positioning, vehicle motion reset when applicable, scene stop, and active clear as the duplicated inlined sequences. The timeout failure's original inline queue operation uses the same sound hash as `sound(6)`.

## Open questions

The native database does not identify the semantics of several scene and collision handlers; names in `offsets.h` describe their observed use, not confirmed engine names. The resolved entity bytes at +0x30 and +0xfa classify vehicles, but the precise categories represented by 9 and 10 remain unverified.

## P0 host checks and remaining contracts

The local coordinate policy is inclusive ±50,000 m per axis, including derived heights. A floor target reserves one metre above Z. Places reserve two metres and vehicle nodes reserve three. The 16 built-in rows with Z = −100000 request a ground search with a validated player fallback. That value is never a landing height. The host test links all 1,563 places and 566 secrets. Saved locations are dynamic and pass through the same floor policy. Numeric JSON and XML exponents are limited to magnitude 308.

The host fakes check call order, values and counts. Address checks cover alignment and the requested span within [0x10000, 2^47). They cannot prove that memory is mapped, still owned or callable. The following row numbers refer to the P0 call inventory in section 3.

| Row | Decision and remaining limit |
|---|---|
| 1 | Preserve all four collision slots using aligned storage. The handler's return contract is unknown. |
| 2 | Queue teleport sounds only. Drop the notification when all four slots are occupied. Other sound users retain their fallback. |
| 3 | Reject an empty player and either lane containing a 32- or 64-bit −1. No player-lifetime API is established. |
| 4 | Keep the coordinate query for call-order parity. Its side effects are unknown and its result is unused here. |
| 5 | Empty vehicle continues on foot. A sentinel cancels the update. Cross-frame identity checks would change entity selection. |
| 6 | Reject missing, invalid and out-of-range ground outputs as misses. The synchronous write size is unverified. |
| 7 | Reject implausible resolver results. Pool generation and resolver lifetime are unknown. |
| 8 | Check the entire address span through +0xfa before reading either byte. A stale allocation can still pass. |
| 9 | Check node XYZ, Z+3 and heading before publishing. Invalid output joins the ground-miss path. No new retry budget. |
| 10 | Validate the full first 64-bit result before narrowing. Other result slots have no established meaning. |
| 11 | Load only an accepted token. The load return value has no established success convention. |
| 12 | Treat both −1 sentinels as waiting. Keep the existing 151-frame finish behavior. |
| 13 | Preserve the temporary move and separate heading slot pending ABI evidence. |
| 14 | Reject collision sentinels. Keep the 16-frame threshold and other nonzero statuses. |
| 15 | Validate streaming coordinates. No new deadline or invented streaming acknowledgement. |
| 16 | Keep the existing temporary move on a miss. Removing it changes the streaming sequence. |
| 17 | Validate the entity pointer, both lanes, position and heading. Keep the final Z/heading packing until the ABI is known. |
| 18 | Reuse the validated entity slots for reset. The reset status and vehicle lifetime are unknown. |
| 19 | Keep unconditional STOP on normal finish, including marker 28. Invalid entity/state aborts clear active without a new global STOP. A prior scene can remain outstanding because release ownership is unknown. No busy or quarantine state was added. |
| 20 | Screen control addresses and the slow-marker callback numerically. Hook lifetime and re-entry are unverified. |
| 21 | Check menu, street and place player handles. A live generation cannot be inferred from the two lanes. |
| 22 | Validate saved and fallback positions before publishing. A missing player cannot supply a place fallback. |
| 23 | Guard forward, waypoint and blip reads. Pool updates can still race a read without a snapshot contract. |
| 24 | Reject invalid ray endpoints and zero or sentinel tokens. Other token semantics are unknown. |
| 25 | Align ray buffers and check hit coordinates. The engine's output layout is unverified. |
| 26 | Reject sentinel handles and check resolved addresses before object reads. No lifetime guarantee across calls. |
| 27 | Check pool spans, stride, preview indices, layout addresses and seats. Slot generation is unknown. |
| 28 | Check both model-pointer hops. A stable model snapshot needs engine support. |
| 29 | Validate converted handles before publishing a warp. No cross-tick generation proof is available. |
| 30 | Skip invalid player or vehicle results before setting the shuffle flag. Its return convention is unknown. |
| 31 | Check cached vehicle address, seat range and occupant reads. Preserve the existing warp timing. |
| 32 | Reject invalid seats and handles. Keep the existing retry and fallback sequence. |
| 33 | Check occupant handle and position. Keep displacement and slot packing because changing either affects valid warps. |
| 34 | Screen nearby pools and positions. Deferring the scan changes refresh timing. |
| 35 | Validate XML, save requests and restored coordinates. No console files were inspected. |
| 35a | Check player and appearance pointer chains. Deferring outfit changes would alter job scheduling. |
| 36 | Screen player lanes. Wardrobe token ownership and release ordering remain unverified. |
| 37 | Keep the allocation argument count. No confirmed output-pointer signature is available. |
| 38 | Screen player lanes. The variant registry's extent and token lifetime are unknown. |
| 39 | Screen player lanes. Record extents and wardrobe bucket lifetime are unknown. |
| 40 | Keep model creation unchanged. Callback identity and creation-block ABI require engine evidence. |
| 41 | Screen player lanes. Serializing model and teleport jobs would change valid tick order. |
| 42 | Keep model replacement and deletion separate. Their ownership and output contracts are unverified. |
| 43 | Limit preview access to the 16 rows and screen returned text addresses. String lifetime is unknown. |
| 44 | Keep bodyguard job ordering. Identifying the teleport owner across spawn/delete requires a generation contract. |
