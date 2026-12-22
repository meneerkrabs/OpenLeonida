# MDSL effect on the PS5: first console evidence

Date: 2026-12-22. Build on the console: menu `ee1f85db…`, loader `71380c11…`
(MDSL loaded, CTRL `0x60`, 930 rows). Runner: `~/.hermes/cache/scratch/vise-mdsl-effect/measure.py`.

## What was measured

MDSL page 527, slider rows (Exposure row 3, Saturation row 9) dispatched from
the loaded definition on the console. Native readback through `native_call`
handler `0x6f8b430` with the handler tags `0x21503bc7` (Exposure) and
`0x2ba93730` (Saturation); raw lanes in `samples.json`.

| Stage | Sliders (Exposure, Saturation) | Native readback (active lanes) | CTRL events (`seq, code, op`) |
|---|---|---|---|
| `Exposure-before` | 0, 50 | 0, 0 | - |
| `Exposure-active` | 20, 50 | 1, 0 | `(3, 99, 3)` |
| after reset (`menu_set` value 0) | 0, 50 | 0, 0 | - |

`code 99 = 0x63` (accepted), `op 3` (slider). The native readback changed
from 0 to 1 when the MDSL slider was set to 20, and returned to 0 after the
slider was reset to 0; the slider value in the MDSL state followed
(0 -> 20 -> 0).

## What is still open

The automated runner aborted before the full four-event sequence (the two
set and two reset events) and before the Saturation row, because the
console helper (ps5upload/AVA1) dropped during `fs/write-bytes` on the
`/data/openleonida-menu-rpc` bridge. After the abort, Exposure was reset to
0 with `menu_set` and confirmed with the same native readback (value 0).
The complete four-event run (`docs` report from `measure.py`) remains to
be captured in a stable helper window.
