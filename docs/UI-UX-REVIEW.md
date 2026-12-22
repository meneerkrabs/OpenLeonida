# Controller menu UX review

**22 December 2026 · baseline `c7109af` · existing PS5 captures and host tests.**
The findings below describe the old screen. The changes were checked offline,
not installed or photographed on a console. No row was added to either release.

## What the player sees

| Remote Play capture (960 × 540, local JPEG ID) | Observation |
| --- | --- |
| `a6c2f6b2c760` | `v0.1 beta · Main Menu · 1/21`, starting with **Debug Menu**. The first selection and the title form one blue block. A scrollbar and right chevrons signal more choices. |
| `04adaff3b18c` | At `16/21`, the game's TV volume and channel prompts compete with the bottom-right of the list. Those are **not** menu instructions. |
| `9c29fb8d4bbc` | Another `Main Menu`, `11/21`, starts with **Animations Menu**. **Plugin Loader Menu** is highlighted, but the chevrons have disappeared. Both roots have the same title, version and total. |
| `acb95e269ad6`, `e04dbf9b5714`, `fec7a0ed7bd3` | **Lua/Luau Plugins Menu** moves from `1/6` to `6/6`. Seven rows are visible: **PandaMart status** (`Closed`, later `cancelled`) is not a seventh choice. The four unsupported script commands look just like **Refresh list**. |

The old [console trace](PANDAMART-CONSOLE.md) identifies the roots as 0 and
512 and the plugin route as 512 → 569 → 546. No pixels in these captures prove
that a command worked. In particular, a displayed shop quote could be stale.

## Five priorities

| Priority | Risk and decision | Implemented here / acceptance criterion |
| --- | --- | --- |
| **P0 — prevent accidental bulk deletion** | Cross used to dispatch immediately, including after a long scroll. A colour change alone is not consent. | **Pad only:** Cross arms the highlighted group deletion. `Delete group?   X: Confirm   O: Cancel` replaces hints even when hints are off. Release and press Cross again to submit; Circle cancels without popping the page. No dispatch on a hold, direction chord, changed selection or expired prompt. |
| **P0 — distinguish information from requests** | A stale quote can describe a different shop item. Script controls can be refused, and a pending definition used to look ready. | `Not ready`, `Scripts not ready`, `Not supported` and `Unavailable` are distinct display states. Long shop quotes get the full row. After a failed built-in tick, both rows retain `Unavailable` from the separate shop fix in `78842e7`. |
| **P1 — show which root is open** | Both roots say `Main Menu`. Virtual links are type-0 commands, not ordinary type-1 submenu rows. | The left version slot reads `Menu DSL` on virtual pages when version text is enabled. A darker title strip separates it from the blue selection. Resolved links, browser handoffs and synthetic navigation tails use the existing chevron; links without an attached value say `Open` if row icons are off. |
| **P1 — keep the reason readable** | Labels and status values previously occupied the same 769 units. Shrinking the row cap could leave old fields on screen. | Type-5 label and reason get 377 and 376 units with a 16-unit gap. Sliders, choices and toggles reserve their controls. Long plain captions end in `...`; changing from 18 to 6 rows hides both fields in slot 18. No new GFx objects. |
| **P1 — make navigation predictable** | The counter measures focusable items, not pages. Entry could highlight a disabled first row (`0/N`). R3 search was advertised on unsupported virtual pages. | Enter a mixed virtual page on the first non-notice. `Info` or `Empty` replaces `0/0`, without an action highlight. Optional **Debug Menu → Navigation → Button hints** adds D-pad, Cross, Circle and L3+Square on a dark backing. R3 appears only with search enabled on static pages with at least two rows. |

### Guard scope

[The guard](../LeonidaMenu/src/menu_confirm.h) checks the source page, command
and argument, not English strings or a virtual page number. It covers **Delete
all objects**, **Delete spawned animals**, **Delete everything spawned**,
**Delete all bodyguards**, **Delete attackers** and **Delete spawned peds**.
The virtual path resolves the same authorized owner again. A prompt expires
after 120 pad samples, **not** a fixed number of seconds. Changing page or
row, closing the menu, an interrupted pad read or another active UI cancels it.
Single-item deletes, reset operations, shop transactions and MCP `menu_run`
are outside this pad guard. A confirmation is a request, not proof of an effect.

### Reading the list

- Keep `current/total` for focusable rows. The [counter](../LeonidaMenu/src/layout.c)
  excludes type 5 (status/notice) and type 6 (separator); type 7 is focusable for
  browsing, not necessarily actionable. The optional shop therefore stays `6/6`.
  Rendering a reason does not change RPC type, command, argument or cursor order.
- The 930-row definition contains 103 disabled, 3 view-only and 22 owner-status
  descriptors. Thirteen pages start with one of these descriptors, seven contain
  only these kinds on the wire. These are source counts, not a promise that every
  live binding resolves. The shop adds one action and one status. All 101 pages
  are reachable with nine supplemental links; the longest **shortest** route
  via submenu links uses four stack entries including entry from the static root
  (e.g. Main Menu → Bodyguard Menu → Other peds → Spawn and attackers). The
  stack has eight slots. This does not measure arbitrary cycles or owner detours.
- The real problem is often breadth: **Vehicle Menu** has 60 wire rows. Use the
  existing type-6 headings for authored static sections. For MDSL, group by
  task in a future display-only index, not by inserting fake descriptors. Keep
  hotkeys, searches and Back keyed to the original row. At a six-row cap, a
  seven-notice page can still hide its tail: add scroll-only paging without
  turning a notice into a command. Until then use at least seven visible rows.
- Use title case for new destination names, sentence case for actions/status,
  and preserve `Lua`, `Luau`, `PandaMart`, `XML`, `IPL` and `ESP`. **Settings**
  vs **Settings Menu** and **Object Spooner** vs **Object Spooner Menu** are
  candidates for display aliases, not global replacements. Exact page/key
  strings are part of [MDSL authorization](MENU-DSL.md). Do not rewrite
  generated tables or turn a virtual ID into an eight-bit `MenuItem.page`.

### Readability and follow-up

At 960 × 540 the default panel is about 201 pixels wide, with 16 pixels per row.
The header now reserves 152 / 449 / 152 stage units plus two 8-unit gutters.
White on the solid `#102354` header and `#002EC4` selection gives nominal sRGB
contrast of 15.1:1 and 9.6:1. These are **source-colour calculations**, not a
measurement of HDR, scene transparency or streaming compression. Row text stays
at size 39; status text uses 35 and the optional hint uses 30. Character budgets
preserve UTF-8 boundaries and `&amp;`, but do not measure proportional glyphs.
A long name may still clip with an alternate font. Test a large-text preset with
fewer visible rows and the left anchor before changing saved layout defaults.

**P0: verify shop feedback on the console.** The old [WP4b trace](PANDAMART-CONSOLE.md)
recorded allocator failures, `saving` stuck on screen and a sale of a different
item from the visible quote. The [shop fix](PANDAMART-PORT.md#owned-quotes-under-memory-pressure)
now formats quotes in a reusable buffer. On a failed built-in tick the shop
releases focus and refuses new purchases and sales. A previously posted save
may still complete. The presentation test checks both `Unavailable` labels and
the full-width `owned` quote on the host. Still verify the displayed item,
mode, price and final balance on the console. Do not treat a quote as a receipt.
The game's TV controls also reacted outside shop focus; test input isolation
separately before changing global pad masks.

## Verification

- `python3 -m pytest -q LeonidaMenu/tests/test_{menu_geometry,layout_anchor,debug_menu,settings_hotkeys,root_links}.py`
  checks host snapshots, including the real `draw_row` with the movie boundary
  replaced, truncation, separator alignment, old slot hiding and confirmation.
- `bash tests/menudsl/run.sh` walks the installed graph, exercises mixed-page
  entry and owner identity, and checks startup, plugin refusal and refresh states.
  `bash compat/pandamart/menu/test.sh` also checks the opt-in display path. Compare
  both generated `menu.bin` files with the corresponding base, not with each other.
- On a **future authorized console run**, capture both roots at `1/21`, wrap and
  return via Circle, compare **Paint** with **Mission Replay**, and toggle icons,
  version text and hints. Check 18 → 6 → 18 rows, 44/64/80 row heights, minimum
  width, both light and dark scenes, and a busy lower-right HUD. Verify the last
  counter digit, longest reason, hint line and quote including `owned` visually.
  Arm and **cancel** deletion on an empty test roster; verify no action on hold,
  timeout or Back. Confirm only against disposable fixtures in a separate test.
  Do not infer input isolation, timing or quote freshness from host results.
