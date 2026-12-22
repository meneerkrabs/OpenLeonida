# MDSL grading on PS5

## Reset defaults through owner_action (PR #16)

`source: ps5_console` · 2026-12-22T12:54:02.207+00:00 · `PPSA38500` · `9b22d391d602d6ec72d427f234303c1a7f8191a3`

The embedded definition classified 750 of 930 rows. The load count alone
does not identify it. Virtual page 527 returned `8|0|14|8|-|Reset defaults`
and all 13 sliders were initially at their defaults. Only two sliders were
set, followed by one `menu_run(527,8)`. After the next tick, read-only
checks found both tags inactive and the original page and navigation intact.
This measures activity, not intensity. No native setter was used.

| Step | Exposure | Saturation | Exposure active | Saturation active |
| --- | ---: | ---: | ---: | ---: |
| Before | 0 | 50 | 0 | 0 |
| Set 527/3 | 20 | 50 | 1 | 0 |
| Set 527/9 | 20 | 65 | 1 | 1 |
| Run 527/8 | 0 | 50 | 0 | 0 |

```text
mdsl code/rows/source 96 930 1
mdsl seq/code/op 1 99 3
mdsl seq/code/op 2 99 3
mdsl seq/code/op 3 99 14
```

Menu ticks 161 → 459. The game and loader both had new PIDs
after the restart. Both PIDs and the menu session stayed constant during the trial.
Across the restart, 3 of 9 save images differed by BLAKE3. During the trial,
all 9 matched the stable post-restart baseline. Both profiles had separate
verified copies before and after the restart. No live saves were restored.

- Menu SHA-256: `c29a353a6cf58603c0238e9e928d4ac06cdd74a8c267582a26e180a80b86c467`
- Loader SHA-256: `615a91650264e12bded96acc80623ff3326f36b8b78886c1a4b1d9e5128eae63`

`source: ps5_console` · 2026-12-22T11:44:50.593+00:00 · `PPSA38500`

The game reported each PostFX tag active only while its MDSL slider was
away from neutral. The other tag remained inactive. Both returned to
their starting states. No direct native setter was sent.

| Step | Exposure | Saturation | Exposure active | Saturation active |
| --- | ---: | ---: | ---: | ---: |
| Exposure-before | 0 | 50 | 0 | 0 |
| Exposure-active | 20 | 50 | 1 | 0 |
| Exposure-restored | 0 | 50 | 0 | 0 |
| Saturation-before | 0 | 50 | 0 | 0 |
| Saturation-active | 0 | 65 | 0 | 1 |
| Saturation-restored | 0 | 50 | 0 | 0 |

Loader log: load line from the same deployment, then one new line per
write in table order (including both restorations).

```text
mdsl code/rows/source 96 930 1
mdsl seq/code/op 14 99 3
mdsl seq/code/op 15 99 3
mdsl seq/code/op 16 99 3
mdsl seq/code/op 17 99 3
```

Menu tick 33861 → 34096; same session, game and loader PIDs,
unchanged menu navigation. Both profiles were backed up separately before
the test. All 9 save images matched their backups by BLAKE3 before and after.
No restart. Build SHA-256 values from the deployment artifacts:

- Menu: `ee1f85db72b1f8a62f9ba19c3d04f1438a9d724ac384afc051807826c3a34b41`
- Loader: `71380c114dcd45e7b902ffbf826609dd16dc3cb836b1ed27c38b63a4f796bb19`

## Why these rows

The embedded definition at `bbfecd8c4fd7a50bd7f7990d5f627ab211389531`
has `Effects Menu` at virtual page **527**. Read it again on the running
menu. Both controls must be type 3, action 0. `menu_run` is for action rows;
for sliders use `menu_set` on the virtual page, **not** static page 101.

| Row (zero based) | Key | Test values | PostFX tag |
| ---: | --- | --- | --- |
| 3 | Exposure | 0 → 20 → 0 | `0x21503bc7` |
| 9 | Saturation | 50 → 65 → 50 | `0x2ba93730` |

[The bridge](../LeonidaMenu/src/mcp_menu.c#L278-L282) calls
[`mdsl_set`](../LeonidaMenu/src/mdsl_actions.c#L204-L228). Exact matching
on the [owner page](../LeonidaMenu/src/tables/menu_camera.c#L45-L52)
binds `g_cameraExposure` or `g_cameraSaturation`.
[The tick](../LeonidaMenu/src/hooks.c#L299) runs
[`grading_tick`](../LeonidaMenu/src/camera_effects.c#L33-L76), which starts a
tag at a non-neutral value and stops it at neutral. A host test exercised
both paths to a recording native boundary. It cannot show that the game
actually applied them.

## Procedure

Use the existing session only. First verify fresh separate backups of both
profiles against two stable BLAKE3 inventories. Require the same game and
loader processes, a ticking menu, both sliders neutral and both tags inactive.
Record the loader file size before each change. These are OpenLeonida MCP
`tools/call` names and arguments, not engine tools:

```text
menu_status {}
menu_state {}
menu_page {"page":527}
native_call {"handler":"0x6f8b430","args":["0x21503bc7"]}
native_call {"handler":"0x6f8b430","args":["0x2ba93730"]}
menu_set {"page":527,"row":3,"value":20}
menu_set {"page":527,"row":3,"value":0}
menu_set {"page":527,"row":9,"value":65}
menu_set {"page":527,"row":9,"value":50}
```

After **each** set, repeat the page read and both native reads before
continuing. Always restore the individual slider in a cleanup block. Stop
before the second test if the first restoration is unconfirmed. Compare both
profiles again. The native is read-only: take the low byte of result lane 0
as in the [game-facing code](../LeonidaMenu/src/camera_effects.c#L55-L57).
Require 0 → 1 → 0 on the target and 0 throughout on the control tag. This
measures tag activity, not the numerical strength of the visual change.

Use engine `files_stat` and `files_read` on `/data/leonida_loader.log` to
retain the appended bytes as well as a tail. For each change require a fresh
`mdsl seq/code/op` entry with consecutive sequence, decimal code 99 (`0x63`)
and op 3 (`slider`), sampled from [CTRL + `0x1c0`](../LeonidaLoader/source/main.c#L805-L812).
Code 98 (`0x62`) is a stub, 100 (`0x64`) is refused. No event is not a refusal:
validation may have failed before dispatch, or the sampler missed the event.
A changed menu value without a native transition warrants checking the grading
tick and tag owner, not adding a new opcode.
