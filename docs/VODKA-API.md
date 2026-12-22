# VODKA native mods: what a DLL actually sees

**VODKA loads libraries. It does not hand a mod an API table or look up `init`, `update` or `shutdown`.** The Windows runner and the optional ViceHook plugin host have different contracts. VISE can supply a third, intentionally distinguishable implementation of `ViceHook.dll`.[1][3][19]

| Boundary | Measured surface | What this repository supplies |
|---|---|---|
| VODKA v0.8.1 | Zero named mod callbacks required, zero mod service functions exported by `vodka.exe`.[1][4] | Simulated process attach/detach only. No PE loader. |
| Standalone ViceHook | 306 distinct declarations at `c787bd1`, of which 305 are in tag `v0.29.1` and `wardrobeItems` is marked `next`.[5][6][40] | [C11 declarations](../compat/vodka/vicehook.h) for all 306. [Host shim](../compat/vodka/host.c): **306 loopback**, 0 design, 0 missing. None verified here on console. |
| Earlier surfaces | ACDevkit `v0.3.5`: 28 declarations. VISE `1e2b7a4`: 196 matching names plus five private bridge exports.[8][9][10] | Per-symbol flags below, not extra functions to add to 306. |
| PandaMart v7 | Four dynamically bound standalone calls plus one script callback. Separately: a bridge discriminator (not called), two optional VISE core getters and nine Game UI slots.[19][23][24] | All four script-path calls and the optional Game UI path exercised through source fixtures. No claim that the original DLL runs. |

[Loading](#loading-and-callbacks) · [PandaMart](#pandamart-v7) · [Bridge](#vise-bridge) · [Integration and gaps](#vicewave-integration) · [Tests](#offline-probe) · [Function matrix](#vicehook-function-matrix)

## Loading and callbacks

1. VODKA is a Windows x64 Xbox Series compatibility runner. With `run --execute`, the native loader runs **before** the title is mapped and started. `LARP_NO_MODS=1` disables it. The launcher separates Native mods from VISE.[1] lines 1–5, 204–219; [2] lines 436–441; [3] lines 5, 139–147.
2. Search `LARP_MODS_DIR` first if nonempty, then `mods` beside `vodka.exe`. Only immediate regular `.dll`/`.asi` files, case-insensitive extensions. Sort paths within each folder. Remember ASCII-lowercased **filenames including extension**, even on failure. A later duplicate does not rescue a failed first copy.[1] lines 60–134, 209–219.
3. `LoadLibraryW` on each candidate keeps successful modules resident. A load error is logged and processing continues. If an unseen `ViceHook.dll` is in the folder, delay neighboring ASIs: leave them to that host if it loads, otherwise try them directly. This rule does **not** defer or delegate `phonemod-v7.dll`.[1] lines 21, 36–58, 89–118, 220–237.
4. A ViceHook plugin can register from process attach. Its script is a **resumable loop**, not a per-frame exported function. Only ViceHook's own loads receive optional `ViceHookOnLoad`, outside the loader lock, possibly racing the first script on initial startup. Do not call natives there. On a plugin reload, pre-unload handlers run before script teardown and detach, not on process exit.[5] lines 25–47, 1421–1436, 1531–1539; [7] lines 33–53, 500–507.

H→M = host invokes mod code. These are entry points or registered callback **types**, not extra ViceHook imports. Callback names other than named exports are chosen by the mod. `void` in an empty C parameter list spells out the intended zero arguments.[5][7]

| Direction | Signature | When / purpose | Vicewave status | Source: lines |
|---|---|---|---|---|
| Windows → M | `BOOL WINAPI DllMain(HMODULE, DWORD reason, void *reserved)` | Windows/CRT entry convention, not a VODKA symbol lookup. PandaMart handles process attach only, disables thread notifications and returns 1. | Loopback attach/detach | [17] 99–108; [1] 36–53 |
| H→M | `void ViceHookOnLoad(void)` | Optional C export since 0.9.1, once per ViceHook load. | Optional driver callback | [5] 1531–1539; [12] 1396–1399 |
| H→M | `void (*main)(void)` | Registered script entry, `scriptWait(0)` each iteration for next frame. | Up to eight cooperative scripts, one at a time | [5] 25–38; [19] 115–125 |
| H→M | `void (*handler)(void)` | `unloadHandlerRegister` cleanup on script thread, no waiting. | Loopback pre-reload only | [5] 1427–1436 |
| H→M | `void (*KeyboardHandler)(DWORD, WORD, BYTE, BOOL, BOOL, BOOL, BOOL)` | Key, repeats, scan, extended, Alt, previous down, now up. Script-thread transitions include pad keys. | Loopback key queue and pad edges | [5] 49–60 |
| H→M | `void (*VhPauseRowFn)(int, void*)` | Pause selection on UI thread. | Loopback owner pick and pass | [5] 813–828 |
| H→M | `void (*VhSettingsRowFn)(int, void*)` | Settings row selection on UI thread. | Loopback owner pick | [5] 858–864 |
| H→M | `void (*VhEventHandler)(const char*, const char*, void*)` | Name, JSON and context next script tick. Borrowed strings, natives allowed, no wait. | Loopback next-tick FIFO | [5] 1048–1064 |
| H→M | `void (*VhMenuCallback)(int, int, int, void*)` | Page, item, value, context on use. | Loopback script registry | [5] 1066–1109 |
| H→M | `void (*NativeWatcher)(uint64_t, const uint64_t*, int, const uint64_t*)` | Post-call ID, args, count, result. Game scripts only, possibly concurrent. | Loopback fictional identity only | [5] 1128–1140 |
| H→M | `void (*VhPresentFn)(const VhPresent*, void*)` | D3D12 presentation callback with frame-local objects. | Loopback headless frame only | [5] 1286–1307 |

### Separate plugin protocols

ViceHook also recognizes other plugin formats. After the optional load callback it tries VISE, then SHVI if VISE did not start the plugin. These protocols pass their own tables, not the ViceHook SDK. No such entry is exported by the inspected PandaMart DLL.[12] lines 1396–1404; [13] lines 655–702; [22].

| Direction | Signature | Role / status | Source: lines |
|---|---|---|---|
| H→M | `vise_status_t vise_plugin_init(const vise_host_api_v1*, vise_plugin_info_v1*)` | VISE entry. Related local VISE host, no DLL dispatch. | [14] 570–572; [13] 655–685 |
| H→M | `void vise_plugin_shutdown(const vise_host_api_v1*)` | Optional VISE cleanup, not a generic mod shutdown. Missing DLL dispatch. | [14] 574–576; [13] 695–705 |
| H→M | `int shvi_plugin_load(const shvi_api*)` | SHVI entry. Missing. | [15] 183; [42] 341–360 |
| H→M | `void shvi_plugin_unload(void)` | Optional SHVI cleanup. Missing. | [15] 184; [42] 362–369 |
| M→host | `const void* vise_menu_get_ext_v1(void)` | Extra PE export **outside** the 306. Returns VISE menu extension table. Menu design only. | [13] 484–498, 653; [28] |

That optional menu table uses `vise_status_t` unless indicated; `MenuHandle` is `uint64_t`. All are mod→host, design only: `registerSubmenu(const char*,const char*,const char*,MenuHandle*)`, `unregisterSubmenu(MenuHandle)` (unsupported), `registerAction(const char*,const char*,const char*,void(*)(void*),void*,MenuHandle*)`, `registerToggle(const char*,const char*,const char*,int32_t,void(*)(void*,int32_t),void*,MenuHandle*)`, `unregisterItem(MenuHandle)` (unsupported), `setToggleState(MenuHandle,int32_t)` and `int32_t isMenuOpen(void)`. The two embedded function pointers are host→mod action and toggle callbacks.[13] lines 484–499, 530–549.

## PandaMart v7

**Load path.** The relevant Cargo target is `apps/phonemod`, a Rust `cdylib`, not the runner binary. It links `larp-core`, `larp-i18n`, `modsig`, private `phonemod-{hle,loader,gpu}` aliased as `larp_{hle,loader,gpu}`, tracing/subscriber and `windows-sys`. There is no linked ViceHook SDK crate.[16] lines 10–31.

- The first copy takes a process mutex, reads adjacent `phonemod.ini` (`LARP_*`/`PHONEMOD_*`, `#` comments; existing environment wins), and starts its worker. Language selection includes `LARP_PANDAMART_LANG`. `phonemod.log` is written via tracing, not `logLine`. No generic config, filesystem or clock API is imported from VODKA.[18] lines 8–26, 41–75, 94–99, 115–131; [25] lines 334–369.
- The worker waits up to 600 s for the title, initializes its own resolver, tries input and save integration, then selects the update path. Resolver failure stops setup; input/save failures degrade it. The phone-screen path waits for the world. The four ViceHook functions do **not** replace these dependencies.[18] lines 123–183; [20] lines 1069–1091, 1161–1190.
- It enumerates loaded copies named `ViceHook.dll`, holds each precise module and **excludes** copies exporting `vise_compat_vicehook_init`. No standalone copy means `shop::install(base, None)` with PandaMart's own update path. A standalone copy with incomplete API fails rather than falling through. A complete copy pins the module, installs `Some(player)`, monitors startup and registers one script, avoiding a second player update source.[19] lines 20–90, 154–214; [20] lines 615–644, 1165–1185.

**Standalone inventory.** The [source audit](../tests/vodka_api/inventory.py) checks literal `GetProcAddress` lookups in v7 Rust against the 306 SDK names, then checks the actual calls in `apps/phonemod/src/vicehook.rs`.[19] **Four used, all four already implemented before this expansion, none missing.** Each is P0: the standalone path requires the complete set. The callback runs in the opposite direction and is not a fifth import.

| Direction | Dynamically resolved C contract as used by v7 | Behavior / mapping | Source: lines |
|---|---|---|---|
| M→host | `void scriptRegister(HMODULE, void (*)(void))` | **P0 · Loopback.** Register once, no success result. | [19] 81, 158, 207–213 |
| M→host | `void scriptWait(uint32_t)` | **P0 · Loopback.** Yield the script fiber after each update, zero ms. | [19] 82, 123–125, 159 |
| M→host | `void nativeInit(uint64_t)` | **P0 · Loopback.** Select `PLAYER_PED_ID` (`0x6471F11FF69D8A77`), no arguments. | [19] 83, 104–112, 160 |
| M→host | `const uint64_t* nativeCall(void)` | **P0 · Loopback.** Rust reads the SDK's mutable return pointer as const. Copy two cells immediately, zero pair on null. | [19] 84, 104–112, 161 |
| H→M | `extern "C" fn script()` | Calls `shop::host_tick()`, logs `ViceHook: first PandaMart update completed` once, then waits. Equivalent scheduling tested, not shop logic. | [19] 115–125; [20] 630–634 |

The last two calls fetch **only** the player handle. Independently, the mod's `modsig` declares 439 direct native IDs, not 439 ViceHook calls. The [native coverage analysis](PANDAMART-PORT.md#native-coverage-is-not-call-compatibility) and optional v7 audit find 433 mapped, including 65 of 66 CORE IDs. Required `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` (`0x9CE61954D5D63565`) is still unmapped; the other 28 required non-native entries are not resolved here.

The extra SDK functions below support source ports and tests. In particular, v7 does **not** bind ViceHook memory, hooks, pad or phone APIs. Its optional phone path uses VISE, and it handles files and settings itself. The `vise_compat_vicehook_init` lookup at line 72 excludes a bridge; it never invokes it.[18][19][23]

Only that first completed update confirms script progress. The monitor warns after 180 s from startup or 15 s in-world without completion. A load message, registration, or a successful Luau tick alone proves none of this.[19] lines 128–151.

### Static binary cross-check

Read with `pefile.PE` (export names, import descriptors, delay imports and NUL-terminated lookup strings); none of these binaries was run. SHA-256 values match GitHub's published asset digests. Source signatures, not strings or PE names alone, establish argument types.

| Release artifact | SHA-256 (archive where applicable) | Evidence |
|---|---|---|
| `vodka-win64.zip` v0.8.1 [4] | `e12bd35aa927ef22825e6ae130b85f83de66baf06bf6e869c755f0d3662de040` | `vodka.exe` exports only `D3D12SDKPath` and `D3D12SDKVersion` (data). |
| `ViceHook-0.28.1-windows-x64.zip` [28] | `1f680106b9502a3d7cdaec89749875ab07e2cb22f9b08ca73a4272abf6870834` | `ViceHook.dll`: 266 named exports, 265 SDK names plus `vise_menu_get_ext_v1`. The newer 0.29.1 and `next` rows are source evidence, **not** in this PE. |
| `phonemod-v7.dll` [22] | `2dda7a576a01f6ebc6d6a8033e99b91cdeb9d4291b9da9aa64f0d69bb4f130de` | PE32+ x64. Eight exports, 165 imports in 15 descriptors, 14 distinct DLL names ignoring case. No delay-import directory, static VODKA/ViceHook/VISE import or exported update callback. |

PandaMart's import modules are `kernel32` (twice with different case), `gdi32`, `d3d12`, `user32`, `ntdll`, `oleaut32`, `psapi`, `bcryptprimitives`, `VCRUNTIME140`, `api-ms-win-core-synch-l1-2-0` and `api-ms-win-crt-{math,string,runtime,heap}-l1-1-0` (all `.dll`). `GetProcAddress` and the four standalone names, two core getter names and bridge discriminator agree with the source. `nativePush64`, `memWrite` and `logLine` are **not** part of its standalone binding. They are extra fixture coverage, not requirements of the standalone path.[19][22][23]

Besides `DllMain`, the following seven `extern "system"` exports just forward to system XInput in a different installation mode. Direction: Windows runner→mod→system. **Unused from `mods/`**, no Vicewave port proposed. `u32` and `i32` are Rust fixed-width types.[21] lines 1–5, 30–52.

| Forwarder signature | Purpose | Source |
|---|---|---|
| `XInputGetState(u32, void*) -> u32` | Read pad | [21] 46 |
| `XInputSetState(u32, void*) -> u32` | Set vibration | [21] 47 |
| `XInputGetCapabilities(u32, u32, void*) -> u32` | Query capabilities | [21] 48 |
| `XInputEnable(i32) -> ()` | Enable/disable input | [21] 49 |
| `XInputGetBatteryInformation(u32, u8, void*) -> u32` | Battery status | [21] 50 |
| `XInputGetKeystroke(u32, u32, void*) -> u32` | Read keystroke | [21] 51 |
| `XInputGetAudioDeviceIds(u32, u16*, u32*, u16*, u32*) -> u32` | Audio endpoint identifiers | [21] 52 |

## VISE bridge

Do not confuse VISE providing a substitute `ViceHook.dll` with ViceHook hosting a VISE plugin. The former advertises 0.20.0 compatibility. Its `.def` has 201 names. Some return unavailable even though exported. `scriptWait` forwards to VISE only in the right context, and native staging is thread-local. In particular its off-fiber `nativeCall` can return a non-null zero buffer.[9][10] lines 3–7, 38–44; [41] lines 1643–1705.

These five **host→bridge** C exports are not additional SDK methods for a normal mod. None is wired in Vicewave. `vise_compat_native_exists_fn` is `int (*)(void*, uint64_t)`.[11] lines 16, 30–42, 116–117.

| Signature | Function / potential integration | Source |
|---|---|---|
| `vise_status_t vise_compat_vicehook_init(const vise_host_api_v1*, vise_plugin_info_v1*)` | Attach host and identify plugin. PandaMart tests symbol presence only. | [11] 30–32; [19] 63–74 |
| `void vise_compat_vicehook_shutdown(const vise_host_api_v1*)` | Tear down session | [11] 34–35 |
| `void vise_compat_vicehook_set_native_exists(vise_compat_native_exists_fn, void*)` | Bind native availability query | [11] 37–39 |
| `int vise_compat_vicehook_get_stats(vise_vh_compat_stats_v1*)` | Read script/input/texture statistics | [11] 18–28, 41–42 |
| `int vise_compat_vicehook_configure(const vise_vh_compat_services_v1*, vise_vh_compat_control_v1*)` | Exchange internal services and control tables | [11] 45–117 |

### Optional VISE Game UI used by PandaMart

This path looks up a loaded `vise_core.dll` independently. Require status getter success, status size ≥32 and state 2. Require API getter success, v1, available, non-null context, at least 392 bytes through poll and the four required callbacks. Recheck session identity and ticks rather than retaining stale IDs. The RGBA prefix needs 600 bytes, the full lifecycle pair needs 648. These are **Win64** offsets, not a PS5 layout promise.[23] lines 50–95, 223–257, 272–293, 315–365, 748–764; [24] lines 65–85.

All rows below are **mod→VISE**, implemented in the [offline Game UI fixture](../compat/vodka/gameui.c), **not counted as ViceHook**. In the first two rows the function is a named C export. The others are function-pointer slots, not individually imported symbols. `status` abbreviates `vise_status_t` (read as `i32` by the mod). The byte offsets and fallback decisions come from the consumer, not inferred from slot names.[23][24][27]

| Offset / need | Signature | Role | Source: lines |
|---|---|---|---|
| export | `int vise_core_get_status(vise_core_status_info_t*)` | Check core readiness and ticks | [26] 83; [23] 233–249 |
| export | `int vise_core_get_gameui_api(void*, uint32_t)` | Copy bounded v1 table prefix | [26] 108; [23] 250–256 |
| 144 required | `status phone_app_add(void*, const char*, const char*, uint64_t, uint32_t*)` | Register name, label and icon, receive ID | [27] 413–418; [23] 424–430 |
| 152 required | `status phone_app_remove(void*, uint32_t)` | Retire app ID | [27] 419; [23] 363–368 |
| 288 optional | `status picture_load(void*, const char*, const char*, uint64_t*)` | Load icon file by path and name | [27] 486–500; [23] 329–347 |
| 296 optional | `status picture_release(void*, uint64_t)` | Release owned picture key | [27] 501; [23] 352–360 |
| 336 required | `status phone_is_open(void*, int32_t*)` | Read phone visibility | [27] 549; [23] 407 |
| 384 required | `status phone_app_poll(void*, uint32_t, uint32_t*)` | Poll launch for this app | [27] 579; [23] 459 |
| 592 optional | `status picture_rgba(void*, const char*, uint32_t, uint32_t, const uint8_t*, size_t, uint64_t*)` | Linux RGBA fast path; otherwise try a file when applicable | [27] 763–765; [23] 317–329 |
| 632 paired | `status phone_screen_state(void*, vise_gameui_phone_state_v1*)` | Read consistent home/focus snapshot | [27] 819–820; [24] 8, 65–85 |
| 640 paired | `status phone_overlay_set(void*, uint32_t, int32_t, const char*)` | Claim or release overlay token | [27] 821–822; [24] 9, 65–69 |

## Vicewave integration

### SDK gap ledger

The 306 [matrix](#vicehook-function-matrix) rows each belong to one adapter. Counts are **Loopback / Design / Missing**. Loopback means a POSIX host implementation, Design means related Vicewave code without a binding, Missing means no backend for that contract. [CI checks](../tests/vodka_api/check_api.py) the partition, declarations, definitions, fake-mod calls and separate VISE slot offsets. From [PR #36](https://github.com/meneerkrabs/Vicewave/pull/36) to batch 3: **111/2/193 → 306/0/0**. All 111 retained; 193 previously missing and two design rows now have bounded host implementations. These counts measure callable fixture contracts, not feature parity. No console exports or PS5 results.

**Scope.** PR #36 covered the UI, input and phone integrations first. Batch 3 fills the remaining SDK names with bounded fixtures, including the two previously design-only diagnostics. For example, the graphics fixture reports an explicitly queued CPU frame, and the loader fixture distinguishes color labels in a private table. Neither provides platform objects. The optional [VISE phone table](#optional-vise-game-ui-used-by-pandamart) remains separate.

| Adapter | Before | Now | What the mod does | Vicewave owner | PS5 feasibility and remaining boundary |
|---|---|---|---|---|---|
| `Tick` | 10/0/0 | 10/0/0 | Register/yield scripts, signal listeners, restore state before reload. | VISE script layer | Portable scheduling. Real script-thread timing, automatic game events and a safe replacement for pthread stacks still need a console adapter.[32][36] |
| `Native` | 5/0/0 | 5/0/0 | Resolve and call typed gameplay operations; PandaMart reads a two-cell player. | VISE script layer + menu | Conditional. Mocks cross the actual menu adapter, not game handlers. Verify context and every signature separately; eight input and four output cells are not the SDK’s full result width.[33][39] |
| `Input` | 18/0/0 | 18/0/0 | Read pad state, receive transitions and give a modal panel focus. | Menu + VISE script layer | Frame-filtered game view, injected mouse/layout, claims and shortcut persistence. Test real controller routing, cross-plugin arbitration and focus return separately.[32][37][44] |
| `Menu` | 10/0/0 | 10/0/0 | Publish pages, inspect items, request opening and activate callbacks. | Menu + MDSL | Portable registry. Needs a renderer, focus handoff and reviewed routes before use on PS5. MDSL describes validated static actions, not mod pointers or a dynamic plugin registry.[35] |
| `UI` | 47/0/0 | 47/0/0 | Handle pause and settings picks; place markers, prompts, labels, pictures and alerts. | Menu + bridge | Rows plus timed HUD, labels, dialogs, map and named texture bindings. No renderer, game UI thread, stock resources or streamed texture dictionary. Verify layout, delivery and teardown in the real UI.[37] |
| `Phone` | 14/0/1 | 15/0/0 | Publish icons, detect focus, inspect stock home, messages and contacts, display a layer. | Menu + bridge | The host phone can now display one CPU layer. No phone render target, platform lifecycle or launch confirmation on console. Game UI v1 is separate.[23][37] |
| `Loader` | 6/0/8 | 14/0/0 | Find an image, fields and engine services, observe game-script natives or intercept calls. | Loader | Private color table, named scalar fields and synthetic observation. No executable mapping, engine lookup or game-script interception.[31] |
| `Log` | 1/2/0 | 3/0/0 | Report diagnostics, locate the log and enable timing output. | VISE script layer + loader | Driver-supplied sink path and measured host frame timings. No Windows log discovery or console telemetry.[36] |
| `Build` | 0/0/11 | 11/0/0 | Check host features, versions, plugin inventory, errors, needs and timings. | Loader + bridge | Explicit test profile and compiled source capabilities. No PE inspection, platform build inference, plugin discovery or SDK version claim. |
| `Gameplay` | 0/0/73 | 73/0/0 | Spawn/tag entities, change vehicles, equipment, inventories, actors, camera and environment. | VISE script layer + menu | Bounded synthetic world, entities, shop, awards, equipment, poses, camera and environment. Actual pools, signatures, streaming, physics and restoration remain unverified.[33][39] |
| `Story` | 0/0/8 | 8/0/0 | Inspect flow and VM state, run commands or calls as a particular script. | Loader + VISE script layer | Opt-in test nodes, script cells and two synthetic operations, not a bytecode interpreter or validated VM context. |
| `Save` | 0/0/6 | 6/0/0 | Read/change cash or hold, inspect and drop autosaves. | Loader + menu | Opt-in test balances and deferred save bits only. No transactions or persistence in the title. Keep all real save paths disabled.[5][38] |
| `Graphics` | 0/0/51 | 51/0/0 | Draw overlays, fonts, textures and layers; receive Present and capture frames. | Menu + bridge | CPU pixels, layers, synthetic fonts, private PNGs and capture. No D3D12 Present calls, hardware target or game font assets. |
| `Assets` | 0/0/15 | 15/0/0 | Fetch catalogs or thumbnails, list streams, substitute textures or manage RPF jobs. | Loader + bridge | Synthetic catalog, thumbnails, explicit store reads and in-memory jobs. No disk archives, loader, vicerpf execution or real model decoding. |
| `Audio` | 0/0/13 | 13/0/0 | Play, move or stop sounds and operate a custom radio station. | Menu + bridge | Injected mono PCM, gain and sample clock, folder-name playlists. No device, engine station or OS audio decoder. |
| `Desktop` | 0/0/7 | 7/0/0 | Check releases and consent, build a support bundle or query visibility. | Loader + bridge | Visibility and consent from test inputs; the update pass copies local rows only. Private ZIP of test counters only. No network or OS window queries. |

### Boundaries outside the SDK count

These are the remaining integration decisions for the [callbacks](#loading-and-callbacks), [bridge](#vise-bridge) and [PandaMart](#pandamart-v7). The AC, VISE and PE columns overlap the SDK; callbacks are not additional imports. `vw_*` helpers never count as ViceHook symbols.

| Boundary and mod use | Vicewave owner | Before → now | PS5 decision |
|---|---|---|---|
| Runner discovery, `DllMain`, optional `ViceHookOnLoad`, script entry | Loader + VISE script layer | One trusted source mod with reload → unchanged. Six registered callback types → eight (cleanup, keyboard, pause, settings, event, menu, synthetic watcher and headless Present). | Rebuild from source. No Windows loader, PE/ASI discovery, XInput proxy, automatic DLL lifecycle or other-mod protocol implied. |
| VISE and SHVI plugin init/shutdown; `vise_menu_get_ext_v1` submenu/action/toggle interface | Bridge + menu + MDSL | No DLL dispatch → unchanged. The SDK page API is **not** that table. | Separate source adapters needed. Do not alias incompatible handle, callback or unregister semantics. |
| VISE substitute identity vs standalone ViceHook, private control protocol | Bridge | Unchanged: `vw_classify_vicehook` inspects one supplied export set, exact case. The marker wins even with all four bindings. A non-bridge missing a binding is incomplete, not a fallback. | Portable decision only. No module discovery or pinning. Never export a dummy marker: it would make PandaMart skip the host. None of the five private exports or their service tables are implemented.[19] |
| Link the script loop to one update source | VISE script layer | Unchanged: optional `vw_bind_vise` through the real [SDK host](../tools/romp/sdk-integratie/src/ps5_vise_host.c) tick registration. | Portable v1 boundary. Not linked into the menu. `script_hook` and `ol_vise_tick` remain responsible for context, readiness and time; no additional tick from the pad path.[32][36] |
| VISE core readiness, phone registration and launch, icon and overlay ownership | Bridge + menu | Unchanged: two getters and nine [Game UI slots](#optional-vise-game-ui-used-by-pandamart) on the host. Separate from `phoneAppAdd`, the bridge marker and Luau. | Need a real home provider, a matching session, safe icon ownership and a confirmed launch. Continue using the separate menu panel on console.[23][24][37] |
| Per-mod language/config, price parsing, logs and persistence | Loader + VISE script layer | POSIX file/INI helpers and a sink → plus test timing and a minimal private support ZIP. | Port through asynchronous `ol_fs_*` only after busy, short-read, interruption and rollback tests. No process environment changes or game saves. The [shop core and Luau text panel](PANDAMART-PORT.md#wp4a-host-fixture) exercise their own host mailbox, not an SDK file API.[18][38] |
| Actual v7 startup, shop loop and private dependencies | VISE script layer + loader + menu | Four standalone calls exercised → still four. No real `shop::host_tick()` or source resolver. | Gate the source port on typed calls, the missing CORE ID and 28 non-native dependencies above. The existing update path must not run in parallel. Require the first completed update, not merely registration.[18][19][20] |

### Console acceptance still outstanding

1. After a separate source integration, prove one eligible script tick per frame, no idle calls and a known two-cell player read on the correct thread. Check cleanup order, refusal of stale handles and no duplicate updates on reload. Do not enable unverified native signatures or over-wide calls.
2. Test controller press, hold and release, modal focus return and cleanup on close, error and unload. Validate real UI ownership separately from the MDSL/menu route and event delivery. Verify that masks do not hide releases, that the game regains focus and that alert and HUD expiry use the real frame clock.
3. For the phone, confirm the platform's own table layout, live session identity, tick progression and stable home fill. Require a per-app launch receipt (not focus), reject stale IDs after restart, release only the owned overlay, then remove the tile before releasing its picture. Verify grid rebuild, icon fallback, rendering and cleanup on close/reload. An injected open edge or an accepted registration is not this evidence.
4. Keep saves, money, archive edits and raw writes disabled. Verify only private storage with interruption and recovery before enabling persistence. No hardware run is part of this probe.

## Offline probe

From the repository root, on a 64-bit POSIX host with C11, pthreads, Python 3, `pkg-config`, zlib and libpng 1.6 (PNG decoding and encoding in this test executable only):

```sh
python3 tests/vodka_api/check_api.py
sh tests/vodka_api/run.sh
CC=clang sh tests/vodka_api/run.sh -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
CC=clang sh tests/vodka_api/run.sh -O1 -g -fsanitize=thread
# Optional: use a local, unpacked v7 tree (e1732d8), never a DLL.
PANDAMART_SOURCE=/path/to/PandaMart sh tests/vodka_api/run.sh
```

The [mod](../tests/vodka_api/fake_mod.c), [callback](../tests/vodka_api/fake_callbacks.c) and [shop](../tests/vodka_api/fake_shop.c) consumers use public source headers, not the [driver](../compat/vodka/host.h) or menu. The [shop driver](../tests/vodka_api/shop.c) tests registration and polling through the real SDK tick source. The [harness](../tests/vodka_api/test.c) checks every loopback group. The optional source run additionally inventories the Rust bindings and compares v7’s own offset assertions with the compiled C probe, joins `modsig` to the repository table and reads `unsold_vehicle` from a disposable copy of the complete v7 INI. CI needs neither that tree nor any external assets.

### Fixture contracts

- **Scheduling.** `vw_attach` takes one trusted mod. The attaching thread alone drives `vw_script_tick(frame, now_ms)` and `vw_detach`. `vw_tick(now_ms)` supplies consecutive frame numbers. Duplicate/older frames, decreasing time and reentry are refused. Each ready script gets one slice per frame. `WAIT(0)` means next frame, even at the same millisecond. `scriptRegister` and `scriptRegisterAdditionalThread` share eight slots; excess registrations are ignored. `scriptUnregister` cancels the module's scripts at cooperative boundaries. A non-yielding script blocks the driver. Workers preserve individual C stacks; they are not game threads. Attach and optional `on_load` run synchronously.
- **Clock and callback contexts.** Manual driving and `vw_bind_vise(api, &clock)` are mutually exclusive once bound. Supply a compatible, live host and update `VwClock.frame` and `.now_ms` before `ps5_vise_host_run_ticks`; a repeated frame is not a new tick. The owner unregisters the handle on detach or failed reattach. Accepted ticks advance UI state, freeze eligible scripts, drain events, deliver keys, run slices, commit the filtered input view and finally service reload. A callback or successful reload counts as work. Event, keyboard, menu and unload callbacks have private native staging, discarded on return; `WAIT` returns immediately. No native calls from load, detach or injected UI picks. No fault trapping. Unless stated otherwise, only the owner and active cooperative worker can use the SDK, not arbitrary DLL threads.
- **Reload.** `pluginsReload` and `requestPluginReload` coalesce. Requests during transitions are ignored. Up to 64 valid `unloadHandlerRegister` entries run in registration order **before** ending the old scripts and detaching. Ordinary `vw_detach` never invokes them. Reload clears registrations, queued work, owners, simulated UI, tiles and tokens; it replays the same entry and optional load function, preserving the clock, driver bindings, arena and pinned directory. It does not reload code or reset mod globals. A rejected reattach leaves no active mod.
- **Events.** [The bus](../compat/vodka/events.c) accepts `eventEmit` from any thread while attached. Stop external producers before replacing their mod. Names are 1–128 ASCII letters/digits or `_ : . -` (no spaces); `*` is subscription-only. UTF-8 payloads up to 32 KiB are copied, null becomes `"null"`; JSON is conventional, not parsed. Without listeners a valid emit succeeds without retention. At most 64 subscribers and 1,024 pending events. The next accepted tick drains a FIFO batch; nested emissions and new subscriptions wait for the next batch, removals take effect immediately. Strings are borrowed during dispatch. No automatic game events.[43]
- **Keys and focus.** [Input](../compat/vodka/input.c) accepts 64 queued `vw_key` transitions per tick and 32 distinct handlers. Explicit fields are delivered first, then sampled pad changes (including trigger values above 30 and releases on disconnect). The 64-entry owner stack copies names up to 100 bytes; pop by ID, including non-top. `vw_owner_block` observes the top mask. [Capture](../compat/vodka/capture.c) combines it with one-frame blocks before publishing `vw_game_input`. Raw SDK samples are unchanged. Only the simulated game view loses keys, pad navigation (A/B/D-pad), clicks and wheel deltas. Pointer block freezes its cursor. `vw_set_mouse` injects foreground state; `vw_layout` supplies UTF-8 by key and Shift/Ctrl/Alt mask, otherwise only US letters, digits and space. No OS input or multi-plugin routing.[44]
- **Shortcuts.** [Claims](../compat/vodka/claims.c) compare 64 sorted, deduplicated combos of up to three virtual keys with each other and the two host keys. No runner keys. Console (VK 192) toggles an observable flag, not a command interpreter; reload (VK 45) requests the normal end-of-frame transition. Both consume reserved transitions. Remaps survive reload and use `vw-keys.ini` only with private storage, otherwise session only.
- **Rows.** [UI fixture](../compat/vodka/rows.c): `vw_open_rows(0)` builds the four-slot pause layout once per attachment; later additions stay out. Opening a positive section snapshots its settings rows (four tabs, 16 rows total). `vw_pick_row` is a synchronous owner-only selection, not an actual UI thread. Pause pass is read after the callback for that pick. Removing a section drops its children. Labels and optional body follow the SDK byte limits and reject controls.[5] 813–864.
- **Plugin menu.** [Registry](../compat/vodka/menu.c): 16 pages of 64 items, copied UTF-8 title/label/options (128/256/4,096 bytes). Reads hide callback and context. Only a script context can use an item, with no recursive use. Actions deliver zero; toggle, choice and slider values are normalized or clamped. Setting a value does not activate it. The renderer handles links and info; opening requests are consumed once. No game menu mutation.[45]
- **Native calls.** [The generator](../compat/vodka/native_ids.py) projects the mapped hashes only from [native_table.tsv](../tools/romp/sdk-native-table/data/native_table.tsv) into the temporary build. No addresses, names or RVAs are imported. Supply an immutable, strictly hash-sorted `VwNative` array of local mocks. Invalid, duplicate, unmapped or null bindings fail attach. `nativeExists`/`getNativeCount` report only bound mocks, not all mapped IDs. Each worker stages up to sixteen 64-bit cells. `nativeCall` hands the call to the owner, which uses the real `ol_action_native` adapter. Four return cells are zero-padded to sixteen; copy before the next call. Unknown IDs, excess arguments, calls outside script contexts, reused staging or staging across a wait return `NULL`.
- **Memory and hooks.** `getGameBase`/`getGameImage` identify the driver's writable data arena, **not an executable**. `memRead`/`memWrite` require a nonempty target range inside it, at most 64 MiB. `hookInstall`/`hookRemove` model 16 reversible mappings between distinct inert arena tokens, optionally checking 1–64 expected bytes. `original` is the input token; `vw_hook_token` resolves one hop. Nothing executes or modifies code. Duplicates, stale IDs, foreign modules and out-of-arena targets are refused. Detach drops all mappings.
- **HUD and alerts.** [HUD](../compat/vodka/hud.c) protects injected objectives, expires 64 shared messages/prompts against the driver clock, and falls back to supplied stock labels when an override is removed (256 of each). Hint status is 1 while active unless explicitly supplied by the driver, 0 when absent, not a game status code. `vw_prompt_press` arms matching controls for one accepted tick. [Alerts](../compat/vodka/alerts.c) copy eight pages, retain unread choices across updates and recycle only the oldest closed, polled page when full. No per-pick mod callback.
- **Map and pictures.** [Map](../compat/vodka/map.c) tracks up to 64 markers. Entity positions come only from `vw_entity_position`; manual moves stop following. There is no game category lookup. Driver `vw_texture` registers inert named values. A known dictionary transitions from pending to ready on the next accepted tick. Sprite and UI substitutions affect driver readback and subsequent ViceHook icon builds, not the game store.
- **ViceHook phone.** `vw_set_input` injects a copied pad and phone open/focus sample. A closed-to-open edge publishes up to 14 plugin tiles; `vw_tile_icon` reads the visible icon. Removal clears simulated focus immediately. [Phone](../compat/vodka/phone.c) keeps the last observed stock grid (up to 10 tiles), excluding mod apps. Reopen or a changed visible grid advances its generation. `phoneScreenOpen` observes open samples after the first query. `vw_phone_book` supplies a checked copy of up to 8 SIMs, 64 contacts, 64 ordered threads and 256 messages; no snapshot means unavailable, not an empty save. Message keys can use `vw_stock_label`.
- **VISE v1 phone.** The [source prefix](../compat/vodka/gameui.h) is size-tagged: status requires at least 24 bytes, Game UI at least 4; callers must check copied size before reading a slot. Only the nine listed slots are populated. Each attachment or reload gets a new opaque context and a counter of accepted ticks. Only participants may use this table; registration, removal and picture operations require script context. Up to 32 apps keyed by exact name. Closed registration returns `UNAVAILABLE` **with an ID**, not a reason to register twice. `vw_phone_launch` accepts only the open, focused VISE app without an overlay. Poll consumes one launch for that ID. A synchronous home transition clears queued launches and overlay state. Slots are local registry indices, not a paginated game layout. Overlay release by a different nonzero token fails; v7 must not use the force-release token 0.[23][24][27]
- **VISE icons.** Up to 16 owned icons (1–512 pixels per axis). Upload copies tight RGBA8 and can replace a named icon. File load accepts only bounded private `.png` files through `vw_file_read` and libpng, rejecting duplicate names. `vw_picture_pixel` reads the stored pixels. Handles are session-owned tokens, not title hashes. Remove or rebind dependent apps before release; reload frees remaining pixels. No WIC, GPU, texture-store insertion or rendering.
- **Files.** [Four `vw_*` extensions](../compat/vodka/storage.h), outside the 306: `vw_file_read`, `vw_file_write`, `vw_ini_get`, `vw_ini_set`. Disabled by default. The driver selects a dedicated existing owner-only directory per mod, not a save directory. A pinned directory descriptor accepts single ASCII names of 1–63 bytes (letters, digits, `_`, `-`, `.`, no leading dot or `..`). Only owned regular single-link files up to 128 KiB; no traversal, symlinks, pipes or partial success. Replacement uses an exclusive `.vw-stage` and same-directory rename. A leftover stage blocks further writes; no crash-durability guarantee. The byte-oriented INI subset uses global keys, optional UTF-8 BOM, `#` comments, leading `;` comment lines and last assignment wins. Keys follow the same character and length limits as filenames and fold ASCII case only for `pandamart.ini`. No environment mutation, price validation or game saves.[18][20]

These are **host fixture rules**, not Windows ABI promises. All borrowed storage must outlive detach. Caller buffers must be valid; only the arena side of memory transfers is range checked. This is not a sandbox. A linked name is not proof of platform support. Check the provider and each return value. No binary loading, game I/O, network or console access is needed.

### Batch 3: what the host actually exercises

The new [driver scenarios](../tests/vodka_api/batch.c) run two SDK-only consumers, [world](../tests/vodka_api/fake_world.c) and [media](../tests/vodka_api/fake_media.c). They check observable state and failures, not just symbol presence. The existing 23 scenarios still run first. The additional 16 include a two-generation reload that invalidates a queued job, a pending texture update, sounds, layers, swaps, outfits and providers. These are cooperative, single-mod fixtures. Even where the Windows SDK allows arbitrary threads, call the new functions only from a participant. Driver injections are owner-only between slices. Reload destroys the test world, including tags; it does not simulate unloading one of several plugins from a persistent game.

- **[World](../compat/vodka/world.c).** `vw_world_start` supplies one stock player. Three 16-slot pools use both handle cells; pickups are empty. Any nonzero model key is a fixture model. A spawn yields once, adds a map track and records the worker ID; the per-worker ped and vehicle caps are 12 each. `vw_retire` drops the tag, track and component records. The only named scalar fields are `weather.snow_level` and `vehicle.top_speed_modifier`. Neither addresses game memory.
- **[Shop](../compat/vodka/stock.c).** Stock keys 1, 2 and 3 denote clothing, a weapon and supplies. Shop 1 starts empty. Stock award 1 gives item 1. Clones, award transactions, price references, wheel grants, stat overrides and inventory live only in RAM. Shop lists count **pairs**; short buffers return the total. No world simulation strips wheel items, so there is no timed re-grant loop. This is separate from PandaMart's Rust catalog, test wallet and native adapter.
- **[Garage](../compat/vodka/garage.c) and [looks](../compat/vodka/looks.c).** Four static wheel measurements, six gear ratios, rim 6 for model 1 and five original RGB samples per paint slot (CIE76). Plates lock after 1,000 host ms. Inspect pedals and siren through `vw_controls`. Peds have two fixture pieces, two body controls, four bone tags and 16 shared outfit snapshots. Dress observations concern newly spawned peds only. Camera modes 0/2 and reset, modifier 1 and variables 1/2 affect records, not pixels or physics. `vw_pose` and `vw_modifier` read those records.
- **[Build and desktop](../compat/vodka/profile.c).** `vw_profile` supplies names, version values, log destination metadata, visibility and an optional rejected plugin. Unspecified version values are zero. [`features.py`](../compat/vodka/features.py) derives names and local definitions at build time. `getHookFeature` returns −1 for unknown names and 0 for missing bindings or absent major providers (world, story, arena, color table, native table, storage). A 1 denotes the fixture, not that every argument or asset is available. The frame window measures wall time around host work, including scheduling, over at most 256 samples. `setPerfLog` enables a 10 s summary through `logLine`. `vw_update_source` copies at most eight test results: consent gates local passes, the counter is simulated and no HTTP requests are made.
- **[Story and saves](../compat/vodka/story.c).** Unavailable until `vw_story` copies a snapshot. `flowRun` accepts status, `ctl`, `active`, `start` and `stop`. Restart is restricted to a previously ticking flow stopped here. Up to eight fictional threads have 16 data cells each. In this test language only, offset 1 adds to a cell and native 1 returns the selected thread/program IDs. No function pointer, real native or program execution. Account changes stay in checked 64-bit test balances. `vw_save_request` injects bits 0–2, `vw_saved` observes released bits and an autosave is active for one tick. No retrying I/O, pause saves or files.
- **[Rendering](../compat/vodka/canvas.c).** A 64×64 premultiplied RGBA surface, up to 16 raster layers, eight mask/clip levels and eight capture slots. `vw_background` copies a complete surface; `vw_pixel` reads the frame or selected phone layer. Layer replay translates cached pixels, including previously applied masks. `WAIT` ends recording. The phone layer is not a VISE overlay token. `captureScreen` writes only private `.png` files at frame commit. [Textures](../compat/vodka/images.c) accept private PNGs and copied premultiplied BGRA, up to 64 IDs and 1,024 pixels per side. No animation decoding; preload is synchronous. File textures can be evicted and decoded again, pixel updates publish next tick. [Type](../compat/vodka/type.c) uses an original bitmap alphabet; unknown glyphs use a fallback box. `Fixture` exposes an A glyph and the `square` icon for atlas tests. SDF samples come from geometric distances. Styled output supports size, alignment, shrink, clipping and fill, not full typography, outlines, shadows or wrapping.
- **[Sound](../compat/vodka/sound.c).** `vw_pcm` copies up to 16 named 1 kHz test clips (4,096 mono samples each). `vw_listener` supplies position and radio power. Up to 32 voices mix at the current clock sample, not continuously; `vw_mix` reads the clamped sample and selected icon. Eight stations can select sorted tracks under a logical folder. No file or device access.
- **[Assets](../compat/vodka/assets.c).** Each catalog kind has a synthetic example. Thumbnails are generated color swatches, not models. Sixteen copied swaps service only `vw_store_read`; whole pictures use a synthetic key as the offset and one premultiplied RGBA block. `vw_manifest` registers up to eight in-memory name/path/stream triples. Jobs move from queued to running to done/failed one tick at a time; the last 256 are retained. The list and stream queries observe the resulting virtual inventory immediately. No path is passed to another process, and no archive is installed or changed.

- **[Color table](../compat/vodka/palette.c).** Before the first image query or tick, `gameImageSet` can mark the exact driver-owned arena as a fictional `VWF1` table (four-byte header, 1–32 records of four ASCII label bytes and one swatch byte). It cannot change the approved range. `patternFind` recognizes only the literal keys for `BLUE` and `GOLD` in uppercase space-separated hex, optionally followed by `?` or `??` to ignore the swatch. It returns the first matching record and counts up to 16. `gameFn` resolves only `fixture.blue` and `fixture.gold` as data. `getPatterns` summarizes those two. No PE processing, executable search, game globals or callable pointers.
- **Callback boundaries.** `vw_queue_present` schedules one headless frame at commit. A `VhPresent` contains size and dimensions only: all hardware fields are zero. Up to 16 subscribers run in order, registration takes effect on the next dispatch and removal is immediate. `presentSeen` expires at 2,000 host ms. `vw_story_identity` queues the fictional thread identity query; up to four distinct `nativeWatch` observers for ID 1 see that result only, never a plugin call. Both callbacks run serially on the driver without script staging. No concurrent render or game workers, fault handling or interception.
- **[Support archive](../compat/vodka/bundle.c).** `supportBundle` creates `ViceHook-support-<host-ms>.zip` in private storage, replacing the same tick’s archive. It contains only synthetic version numbers and plugin count. The test reopens both members with Python `zipfile` and verifies their content and CRC. No directory enumeration, settings, log or crash data, user paths or upload.

**No unbound SDK names is not platform parity.** Only a separate integration can verify actual game-thread context, UI composition, asset ownership, delivery, rollback and performance. A console cannot validate the original Windows loader, D3D12 or desktop services. None is enabled here.

## ViceHook function matrix

Each row is **M→H** (mod calls host). The line link targets the pinned `sdk/inc/main.h` declaration; adjacent comments describe ownership, return codes and thread constraints. `First` is the upstream ABI ledger's version, **not** an estimate for forks.[5][6]

`AC` = identical declaration in ACDevkit v0.3.5, `VISE` = name in the bridge `.def`, `PE` = observed name in the standalone 0.28.1 binary.[8][9][28] No flag means none of those comparisons matched. A bridge export can still be unavailable: check `getHookFeature` when supported.[10]

The header uses host-width `wchar_t`, opaque `HMODULE`, fixed-width Windows scalar aliases and explicit `(void)` for empty C parameter lists. It is for source ports, not binary interchange. The interface declarations and types are adapted under the [upstream MIT license](../compat/vodka/LICENSE.vicehook). No native database, game assets or third-party binaries are included.[29][30]

### Scripts and native calls

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `void scriptRegister(HMODULE module, void (*main)())` | 0.1.0 | AC VISE PE | Register a module's script fiber (including from DllMain) | Loopback Tick | [L29](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L29) |
| M→H | `void scriptUnregister(HMODULE module)` | 0.1.0 | AC VISE PE | End the module's scripts | Loopback Tick | [L30](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L30) |
| M→H | `void scriptRegisterAdditionalThread(HMODULE module, void (*main)())` | 0.11.0 | VISE PE | Start another independent fiber for this module | Loopback Tick | [L34](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L34) |
| M→H | `void scriptWait(DWORD ms)` | 0.1.0 | AC VISE PE | Yield until a later frame after at least ms (zero: next frame) | Loopback Tick | [L37](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L37) |
| M→H | `void nativeInit(uint64_t id)` | 0.1.0 | AC VISE PE | Start a call by 64-bit native ID | Loopback Native | [L43](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L43) |
| M→H | `void nativePush64(uint64_t cell)` | 0.1.0 | AC VISE PE | Append one raw 64-bit cell | Loopback Native | [L44](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L44) |
| M→H | `uint64_t* nativeCall()` | 0.1.0 | AC VISE PE | Invoke on script fiber, return borrowed result cells | Loopback Native | [L45](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L45) |
| M→H | `BOOL nativeExists(uint64_t id)` | 0.1.0 | AC VISE PE | Test native ID after startup | Loopback Native | [L47](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L47) |

### Input

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `void keyboardHandlerRegister(KeyboardHandler handler)` | 0.1.0 | AC VISE PE | Subscribe to key and pad transitions | Loopback Input | [L59](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L59) |
| M→H | `void keyboardHandlerUnregister(KeyboardHandler handler)` | 0.1.0 | AC VISE PE | Remove input callback | Loopback Input | [L60](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L60) |
| M→H | `void blockGameInput(uint32_t what)` | 0.2.0 | AC VISE PE | Suppress selected input classes this frame | Loopback Input | [L76](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L76) |
| M→H | `void blockGameKey(int vk)` | 0.9.0 | VISE PE | Suppress one virtual key this frame | Loopback Input | [L79](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L79) |
| M→H | `int keyToText(DWORD vk, char* out, int cap)` | 0.10.0 | VISE PE | Convert virtual key to UTF-8 in current layout | Loopback Input | [L85](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L85) |
| M→H | `BOOL getPadState(VhPad* out)` | 0.6.0 | AC VISE PE | Read merged controller state | Loopback Input | [L101](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L101) |
| M→H | `int getPadKind()` | 0.12.0 | VISE PE | Identify last controller family | Loopback Input | [L108](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L108) |
| M→H | `BOOL getMouseState(VhMouse* out)` | 0.12.0 | VISE PE | Read window-relative mouse state | Loopback Input | [L122](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L122) |

### Overlay, layers and atlases

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `void drawRect(float x, float y, float w, float h, uint32_t rgba)` | 0.1.0 | AC VISE PE | Draw colored rectangle | Loopback Graphics | [L130](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L130) |
| M→H | `void drawText(const char* utf8, float x, float y, float size, uint32_t rgba, int align)` | 0.1.0 | AC VISE PE | Draw aligned UTF-8 text | Loopback Graphics | [L132](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L132) |
| M→H | `float getTextWidth(const char* utf8, float size)` | 0.10.0 | VISE PE | Measure default-font text | Loopback Graphics | [L138](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L138) |
| M→H | `int createTexture(const char* utf8Path)` | 0.2.0 | AC VISE PE | Load texture by UTF-8 path | Loopback Graphics | [L152](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L152) |
| M→H | `void drawImage(int texture, float x, float y, float w, float h, float opacity)` | 0.2.0 | AC VISE PE | Blit texture with opacity | Loopback Graphics | [L155](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L155) |
| M→H | `int createTextureFromPixels(const uint32_t* bgra, int width, int height)` | 0.15.0 | VISE PE | Create texture from BGRA pixels | Loopback Graphics | [L161](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L161) |
| M→H | `BOOL setTexturePixels(int texture, const uint32_t* bgra, int width, int height)` | 0.15.0 | VISE PE | Update BGRA pixels | Loopback Graphics | [L162](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L162) |
| M→H | `void showNotification(const char* utf8)` | 0.2.0 | AC VISE PE | Show notification | Loopback Graphics | [L165](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L165) |
| M→H | `void drawTextFont(const char* utf8, float x, float y, float size, uint32_t rgba, int align, int font)` | 0.11.0 | VISE PE | Draw text with font handle | Loopback Graphics | [L173](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L173) |
| M→H | `void drawPoly(const float* xy, int n, uint32_t rgba)` | 0.11.0 | VISE PE | Fill polygon | Loopback Graphics | [L176](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L176) |
| M→H | `void drawLine(float x1, float y1, float x2, float y2, float width, uint32_t rgba)` | 0.11.0 | VISE PE | Stroke line | Loopback Graphics | [L179](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L179) |
| M→H | `void beginMask(const uint8_t* alpha, int w, int h)` | 0.11.0 | VISE PE | Begin alpha mask | Loopback Graphics | [L185](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L185) |
| M→H | `void endMask()` | 0.11.0 | VISE PE | Finish masking | Loopback Graphics | [L186](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L186) |
| M→H | `void drawImageAdd(int texture, float x, float y, float w, float h, uint32_t tint)` | 0.11.0 | VISE PE | Additively blend tinted texture | Loopback Graphics | [L192](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L192) |
| M→H | `void preloadTextures(const int* ids, int n)` | 0.11.0 | VISE PE | Request texture preparation | Loopback Graphics | [L197](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L197) |
| M→H | `void releaseTexture(int texture)` | 0.11.0 | VISE PE | Release texture handle | Loopback Graphics | [L200](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L200) |
| M→H | `int createFont(const char* utf8PathOrFamily, int weight, BOOL italic)` | 0.15.0 | VISE PE | Load font file or family | Loopback Graphics | [L209](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L209) |
| M→H | `float getTextWidthFont(const char* utf8, float size, int font)` | 0.15.0 | VISE PE | Measure in selected font | Loopback Graphics | [L211](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L211) |
| M→H | `BOOL getImageInfo(int texture, int* width, int* height, int* frames, int* durationMs)` | 0.15.0 | VISE PE | Get dimensions, frames and duration | Loopback Graphics | [L218](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L218) |
| M→H | `void drawImageFrame(int texture, int frame, float x, float y, float w, float h, float opacity)` | 0.15.0 | VISE PE | Draw specified animation frame | Loopback Graphics | [L222](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L222) |
| M→H | `void drawImagePart(int texture, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float opacity)` | 0.19.0 | VISE PE | Draw source subregion | Loopback Graphics | [L226](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L226) |
| M→H | `int gameAtlas(int* texture, int* width, int* height, float* em)` | 0.19.0 | VISE PE | Request game glyph/icon atlas and metrics | Loopback Graphics | [L236](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L236) |
| M→H | `int gameAtlasError(char* out, int cap)` | 0.19.0 | VISE PE | Read atlas error | Loopback Graphics | [L237](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L237) |
| M→H | `BOOL gameAtlasFont(int index, char* name, int cap, float* ascent, float* descent)` | 0.19.0 | VISE PE | Get indexed font metrics | Loopback Graphics | [L239](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L239) |
| M→H | `BOOL gameAtlasGlyph(const char* font, uint32_t code, VhAtlasPlace* out)` | 0.19.0 | VISE PE | Locate glyph in atlas | Loopback Graphics | [L241](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L241) |
| M→H | `BOOL gameAtlasIcon(const char* name, VhAtlasPlace* out)` | 0.19.0 | VISE PE | Locate named icon | Loopback Graphics | [L243](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L243) |
| M→H | `BOOL gameAtlasIconName(int index, char* name, int cap)` | 0.19.0 | VISE PE | Enumerate icon names | Loopback Graphics | [L244](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L244) |
| M→H | `int gameAtlasAt(const char* font, float em, int* texture, int* width, int* height)` | 0.20.0 | VISE PE | Request size-specific atlas | Loopback Graphics | [L252](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L252) |
| M→H | `int gameAtlasAtError(const char* font, float em, char* out, int cap)` | 0.20.0 | VISE PE | Read sized atlas error | Loopback Graphics | [L253](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L253) |
| M→H | `BOOL gameAtlasAtGlyph(const char* atlasFont, float em, const char* font, uint32_t code, VhAtlasPlace* out)` | 0.20.0 | VISE PE | Locate sized glyph | Loopback Graphics | [L254](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L254) |
| M→H | `BOOL gameAtlasAtIcon(float em, const char* name, VhAtlasPlace* out)` | 0.20.0 | VISE PE | Locate sized icon | Loopback Graphics | [L255](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L255) |
| M→H | `int gameAtlasSdf(const char* font, int* texture, int* width, int* height, float* em, float* spread)` | 0.20.0 | VISE PE | Request distance-field atlas | Loopback Graphics | [L261](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L261) |
| M→H | `int gameAtlasSdfError(const char* font, char* out, int cap)` | 0.20.0 | VISE PE | Read distance-field atlas error | Loopback Graphics | [L262](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L262) |
| M→H | `BOOL gameAtlasSdfGlyph(const char* atlasFont, const char* font, uint32_t code, VhAtlasPlace* out)` | 0.20.0 | VISE PE | Locate distance-field glyph | Loopback Graphics | [L263](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L263) |
| M→H | `void drawImagePartSdf(int texture, float sx, float sy, float sw, float sh, float x, float y, float w, float h, uint32_t rgba, float spread)` | 0.20.0 | VISE PE | Draw distance-field subregion | Loopback Graphics | [L267](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L267) |
| M→H | `int textStyleCreate(const VhTextStyle* style)` | 0.21.0 | PE | Register text style | Loopback Graphics | [L298](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L298) |
| M→H | `void drawTextStyled(const char* utf8, float x, float y, float w, float h, int style)` | 0.21.0 | PE | Draw styled text in bounds | Loopback Graphics | [L305](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L305) |
| M→H | `void drawGameText(const char* font, const char* utf8, float x, float y, float w, float h, int style)` | 0.21.0 | PE | Draw styled game-font text | Loopback Graphics | [L309](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L309) |
| M→H | `int layerBegin(int layer)` | 0.21.0 | PE | Start recording reusable layer | Loopback Graphics | [L319](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L319) |
| M→H | `void layerEnd()` | 0.21.0 | PE | Finish layer recording | Loopback Graphics | [L320](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L320) |
| M→H | `void layerDraw(int layer, float dx, float dy)` | 0.21.0 | PE | Replay layer with offset | Loopback Graphics | [L321](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L321) |
| M→H | `void layerFree(int layer)` | 0.21.0 | PE | Release layer | Loopback Graphics | [L322](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L322) |
| M→H | `void drawBlur(float x, float y, float w, float h, float strength, uint32_t tint)` | 0.21.0 | PE | Blur and tint background region | Loopback Graphics | [L328](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L328) |
| M→H | `void drawGradient(float x, float y, float w, float h, uint32_t from, uint32_t to, int across, float radius, float line)` | 0.24.0 | PE | Draw gradient box or outline | Loopback Graphics | [L337](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L337) |
| M→H | `void clipBegin(float x, float y, float w, float h)` | 0.24.0 | PE | Push rectangular clip | Loopback Graphics | [L339](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L339) |
| M→H | `void clipEnd()` | 0.24.0 | PE | End innermost clip | Loopback Graphics | [L340](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L340) |

### Catalog, game and inventory

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `int catalogGet(const char* kind, char* out, int cap)` | 0.21.0 | PE | Fetch named data catalog | Loopback Assets | [L350](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L350) |
| M→H | `int catalogGetError(char* out, int cap)` | 0.21.0 | PE | Read catalog error | Loopback Assets | [L351](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L351) |
| M→H | `int vehicleModFits(Vehicle vehicle, uint32_t part)` | 0.21.0 | PE | Check part compatibility | Loopback Gameplay | [L363](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L363) |
| M→H | `BOOL vehiclePartValue(uint32_t part, uint32_t field, float* out)` | 0.21.0 | PE | Read part field | Loopback Gameplay | [L364](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L364) |
| M→H | `int thumbGet(const char* kind, const char* key, int size)` | 0.22.0 | PE | Request a thumbnail | Loopback Assets | [L374](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L374) |
| M→H | `int thumbGetError(char* out, int cap)` | 0.22.0 | PE | Read thumbnail error | Loopback Assets | [L375](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L375) |
| M→H | `BOOL vehicleHandlingSet(Vehicle vehicle, uint32_t field, float value)` | 0.22.0 | PE | Override handling field | Loopback Gameplay | [L427](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L427) |
| M→H | `BOOL vehicleHandlingGet(Vehicle vehicle, uint32_t field, float* out)` | 0.22.0 | PE | Read handling field | Loopback Gameplay | [L428](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L428) |
| M→H | `void vehicleHandlingReset(Vehicle vehicle)` | 0.22.0 | PE | Reset handling overrides | Loopback Gameplay | [L429](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L429) |
| M→H | `BOOL vehicleSirenTraffic(Vehicle vehicle, BOOL on)` | 0.29.1 | — | Toggle siren-like traffic behavior, not sound | Loopback Gameplay | [L436](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L436) |
| M→H | `BOOL pedBoneRotationSet(Ped ped, int boneTag, float x, float y, float z)` | 0.20.0 | VISE PE | Override bone rotation | Loopback Gameplay | [L444](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L444) |
| M→H | `void pedBoneRotationClear(Ped ped, int boneTag)` | 0.20.0 | VISE PE | Clear rotation override | Loopback Gameplay | [L445](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L445) |
| M→H | `BOOL pedBoneTransformSet(Ped ped, int boneTag, float tx, float ty, float tz, float sx, float sy, float sz)` | 0.28.1 | PE | Override bone translation/scale | Loopback Gameplay | [L453](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L453) |
| M→H | `void pedBoneTransformClear(Ped ped, int boneTag)` | 0.28.1 | PE | Clear transform override | Loopback Gameplay | [L454](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L454) |
| M→H | `int cameraViewMode()` | 0.29.1 | — | Read camera view mode | Loopback Gameplay | [L463](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L463) |
| M→H | `BOOL cameraViewModeSet(int mode)` | 0.29.1 | — | Select camera view mode | Loopback Gameplay | [L464](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L464) |
| M→H | `BOOL weaponStatGet(uint32_t weapon, const char* stat, float* value)` | 0.29.1 | — | Query named weapon stat | Loopback Gameplay | [L473](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L473) |
| M→H | `BOOL weaponStatSet(uint32_t weapon, const char* stat, float value)` | 0.29.1 | — | Override weapon stat | Loopback Gameplay | [L474](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L474) |
| M→H | `BOOL weaponStatClear(uint32_t weapon, const char* stat)` | 0.29.1 | — | Restore weapon stat | Loopback Gameplay | [L475](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L475) |
| M→H | `int pedAmmo(Ped ped, VhAmmo* out, int cap)` | 0.29.1 | — | Enumerate ammo records | Loopback Gameplay | [L489](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L489) |
| M→H | `BOOL pedAmmoSet(Ped ped, uint32_t weapon, int rounds, int total)` | 0.29.1 | — | Set rounds and total | Loopback Gameplay | [L490](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L490) |
| M→H | `BOOL vehiclePedal(Ped vehicle, int pedal, float value, int ms)` | 0.29.1 | — | Apply gas/brake for ms | Loopback Gameplay | [L496](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L496) |
| M→H | `BOOL itemInfoAdd(uint32_t newKey, uint32_t cloneKey)` | 0.29.1 | — | Clone an item definition | Loopback Gameplay | [L504](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L504) |
| M→H | `BOOL itemInfoRemove(uint32_t key)` | 0.29.1 | — | Remove added item definition | Loopback Gameplay | [L506](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L506) |
| M→H | `BOOL itemInfoHas(uint32_t key)` | 0.29.1 | — | Test item definition | Loopback Gameplay | [L508](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L508) |
| M→H | `BOOL awardAdd(uint32_t newKey, uint32_t item, uint32_t like)` | 0.29.1 | — | Add item-based award definition | Loopback Gameplay | [L516](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L516) |
| M→H | `BOOL awardRemove(uint32_t key)` | 0.29.1 | — | Remove added award | Loopback Gameplay | [L518](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L518) |
| M→H | `BOOL awardHas(uint32_t key)` | 0.29.1 | — | Test award definition | Loopback Gameplay | [L520](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L520) |
| M→H | `BOOL itemPriceAdd(uint32_t item, uint32_t like)` | 0.29.1 | — | Clone pricing from another item | Loopback Gameplay | [L527](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L527) |
| M→H | `BOOL itemPriceRemove(uint32_t item)` | 0.29.1 | — | Remove added price | Loopback Gameplay | [L529](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L529) |
| M→H | `BOOL itemPriceHas(uint32_t item)` | 0.29.1 | — | Test price entry | Loopback Gameplay | [L531](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L531) |
| M→H | `int vehicleWheels(Ped vehicle, VhWheel* out, int cap)` | 0.29.1 | — | Enumerate wheel data | Loopback Gameplay | [L545](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L545) |
| M→H | `BOOL spawnObject(uint64_t modelKey, Vector3 pos, Object* out)` | 0.3.0 | AC VISE PE | Spawn object and return handle | Loopback Gameplay | [L552](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L552) |
| M→H | `BOOL spawnVehicle(uint64_t modelKey, Vector3 pos, float heading, Vehicle* out)` | 0.3.0 | AC VISE PE | Spawn oriented vehicle | Loopback Gameplay | [L553](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L553) |
| M→H | `BOOL spawnPed(uint64_t modelKey, Vector3 pos, float heading, Ped* out)` | 0.3.0 | AC VISE PE | Spawn oriented ped | Loopback Gameplay | [L554](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L554) |

### Map and pictures

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `int mapMarkerAdd(Vector3 pos, uint32_t style)` | 0.10.0 | VISE PE | Place map marker | Loopback UI | [L579](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L579) |
| M→H | `int mapMarkerAddForEntity(Entity entity, uint32_t style)` | 0.10.0 | VISE PE | Attach marker to entity | Loopback UI | [L580](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L580) |
| M→H | `BOOL mapMarkerMove(int id, Vector3 pos)` | 0.10.0 | VISE PE | Move marker | Loopback UI | [L581](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L581) |
| M→H | `BOOL mapMarkerRemove(int id)` | 0.10.0 | VISE PE | Delete marker | Loopback UI | [L582](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L582) |
| M→H | `BOOL mapMarkerName(int id, uint32_t label)` | 0.10.0 | VISE PE | Set marker name label | Loopback UI | [L585](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L585) |
| M→H | `BOOL mapMarkerSprite(int id, uint32_t sprite)` | 0.14.0 | VISE PE | Select marker sprite | Loopback UI | [L596](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L596) |
| M→H | `BOOL mapMarkerColour(int id, uint32_t colour)` | 0.14.0 | VISE PE | Set marker color | Loopback UI | [L597](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L597) |
| M→H | `BOOL mapMarkerScale(int id, float scale)` | 0.14.0 | VISE PE | Scale marker | Loopback UI | [L598](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L598) |
| M→H | `BOOL mapMarkerInfo(int id, VhMarkerInfo* out)` | 0.14.0 | VISE PE | Read marker properties | Loopback UI | [L599](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L599) |
| M→H | `int pictureDictionaryLoad(const char* dictionary)` | 0.20.0 | VISE PE | Request picture dictionary | Loopback UI | [L611](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L611) |
| M→H | `uint32_t mapSpriteAdd(const char* dictionary, const char* texture)` | 0.20.0 | VISE PE | Register map sprite | Loopback UI | [L612](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L612) |
| M→H | `BOOL mapSpriteSwap(uint32_t sprite, const char* dictionary, const char* texture)` | 0.20.0 | VISE PE | Substitute sprite texture | Loopback UI | [L613](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L613) |
| M→H | `void mapSpriteRestore(uint32_t sprite)` | 0.20.0 | VISE PE | Restore map sprite | Loopback UI | [L614](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L614) |
| M→H | `BOOL uiPictureSwap(uint64_t key, const char* dictionary, const char* texture)` | 0.20.0 | VISE PE | Substitute UI picture by key | Loopback UI | [L615](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L615) |
| M→H | `void uiPictureRestore(uint64_t key)` | 0.20.0 | VISE PE | Restore UI picture | Loopback UI | [L616](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L616) |

### Inventory, world and radio

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `BOOL giveWeapon(Ped ped, uint32_t weaponKey)` | 0.6.0 | VISE PE | Give weapon and await delivery | Loopback Gameplay | [L622](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L622) |
| M→H | `BOOL giveItem(Ped ped, uint32_t itemKey, int count)` | 0.14.0 | VISE PE | Give inventory items | Loopback Gameplay | [L627](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L627) |
| M→H | `int itemCount(Ped ped, uint32_t itemKey)` | 0.19.0 | VISE PE | Query item quantity | Loopback Gameplay | [L631](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L631) |
| M→H | `int wardrobeItems(Ped ped, uint32_t* out, int cap)` | next | — | List wardrobe item keys | Loopback Gameplay | [L636](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L636) |
| M→H | `uint32_t itemAwardGrant(uint32_t award)` | 0.19.0 | VISE PE | Grant persistent award transaction | Loopback Gameplay | [L641](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L641) |
| M→H | `BOOL shopItemAdd(uint32_t shop, uint32_t item, uint32_t category)` | 0.19.0 | VISE PE | Insert shop entry | Loopback Gameplay | [L647](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L647) |
| M→H | `BOOL shopItemRemove(uint32_t shop, uint32_t item, uint32_t category)` | 0.19.0 | VISE PE | Remove shop entry | Loopback Gameplay | [L648](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L648) |
| M→H | `int shopItems(uint32_t shop, uint32_t* out, int cap)` | 0.19.0 | VISE PE | List shop items | Loopback Gameplay | [L649](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L649) |
| M→H | `BOOL wheelItemAdd(uint32_t key)` | 0.29.1 | — | Add wheel choice | Loopback Gameplay | [L660](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L660) |
| M→H | `BOOL wheelItemRemove(uint32_t key)` | 0.29.1 | — | Remove wheel choice | Loopback Gameplay | [L661](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L661) |
| M→H | `BOOL wheelItemHas(uint32_t key)` | 0.29.1 | — | Check wheel choice | Loopback Gameplay | [L662](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L662) |
| M→H | `int streamFiles(uint32_t type, VhStreamFile* out, int cap)` | 0.19.0 | VISE PE | Enumerate streamed entries by type | Loopback Assets | [L675](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L675) |
| M→H | `int worldGetAll(int kind, Entity* out, int cap)` | 0.14.0 | VISE PE | Enumerate entity pool | Loopback Gameplay | [L685](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L685) |
| M→H | `BOOL poolCapacity(int kind, int* used, int* max)` | 0.21.0 | PE | Read pool usage and capacity | Loopback Gameplay | [L694](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L694) |
| M→H | `BOOL scriptSpawnCount(int kind, int* count, int* limit)` | 0.22.0 | PE | Query script-owned count and limit | Loopback Gameplay | [L708](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L708) |
| M→H | `int scriptSpawnCounts(VhScriptSpawns* out, int cap)` | 0.22.0 | PE | List counts by owning script | Loopback Gameplay | [L709](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L709) |
| M→H | `uint32_t radioStationAdd(const char* id, const char* name, const wchar_t* folder)` | 0.24.0 | PE | Register folder-backed radio station | Loopback Audio | [L718](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L718) |
| M→H | `BOOL radioStationRemove(uint32_t station)` | 0.24.0 | PE | Unregister radio station | Loopback Audio | [L719](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L719) |
| M→H | `BOOL radioStationIcon(uint32_t station, uint64_t icon)` | 0.24.0 | PE | Set station icon | Loopback Audio | [L720](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L720) |
| M→H | `BOOL radioStationTune(uint32_t station)` | 0.24.0 | PE | Tune to station | Loopback Audio | [L721](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L721) |
| M→H | `uint32_t radioStationNow()` | 0.24.0 | PE | Query current station | Loopback Audio | [L722](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L722) |
| M→H | `BOOL vehiclePlateGet(Vehicle v, char* out, int cap)` | 0.21.0 | PE | Read plate text | Loopback Gameplay | [L726](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L726) |
| M→H | `BOOL vehiclePlateSet(Vehicle v, const char* text)` | 0.21.0 | PE | Set plate text | Loopback Gameplay | [L732](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L732) |
| M→H | `int updatesState()` | 0.21.0 | PE | Read update-check consent | Loopback Desktop | [L749](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L749) |
| M→H | `void updatesAnswer(BOOL yes)` | 0.21.0 | PE | Save consent | Loopback Desktop | [L751](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L751) |
| M→H | `BOOL updatesCheck()` | 0.21.0 | PE | Request release check | Loopback Desktop | [L754](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L754) |
| M→H | `int updatesStatus(int* requests)` | 0.21.0 | PE | Poll status and request count | Loopback Desktop | [L756](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L756) |
| M→H | `int updatesList(VhUpdate* out, int cap)` | 0.21.0 | PE | List update results | Loopback Desktop | [L758](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L758) |
| M→H | `BOOL spawnPedOutfit(uint64_t modelKey, Vector3 pos, float heading, uint32_t outfit, Ped* out)` | 0.14.0 | VISE PE | Spawn ped with saved outfit | Loopback Gameplay | [L761](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L761) |

### HUD, labels and settings

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `BOOL hudObjective(const char* text, int ms)` | 0.14.0 | VISE PE | Show objective line | Loopback UI | [L770](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L770) |
| M→H | `BOOL hudObjectiveClear()` | 0.14.0 | VISE PE | Clear objective | Loopback UI | [L771](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L771) |
| M→H | `int hudObjectiveGet(char* out, int cap)` | 0.14.0 | VISE PE | Read objective text | Loopback UI | [L772](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L772) |
| M→H | `int hudHint(const char* title, const char* body, float seconds)` | 0.14.0 | VISE PE | Queue timed hint | Loopback UI | [L776](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L776) |
| M→H | `void hudHintClear(int id)` | 0.14.0 | VISE PE | Cancel hint | Loopback UI | [L777](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L777) |
| M→H | `int hudMessageStatus(int id)` | 0.14.0 | VISE PE | Poll HUD message | Loopback UI | [L778](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L778) |
| M→H | `uint32_t hudSubtitle(const char* text, int ms)` | 0.14.0 | VISE PE | Show subtitle | Loopback UI | [L782](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L782) |
| M→H | `BOOL hudSubtitleClear(uint32_t handle)` | 0.14.0 | VISE PE | Remove subtitle | Loopback UI | [L783](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L783) |
| M→H | `int hudSubtitleCount()` | 0.14.0 | VISE PE | Count subtitles | Loopback UI | [L784](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L784) |
| M→H | `int hudNotice(int kind, const char* text, float seconds)` | 0.14.0 | VISE PE | Create timed notice | Loopback UI | [L790](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L790) |
| M→H | `void hudNoticeClear(int kind, int id)` | 0.14.0 | VISE PE | Remove notice | Loopback UI | [L791](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L791) |
| M→H | `int hudPrompt(const char* text)` | 0.14.0 | VISE PE | Create control prompt | Loopback UI | [L795](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L795) |
| M→H | `int hudPromptFor(const char* text, uint32_t controlAction)` | 0.16.0 | VISE PE | Create prompt for control action | Loopback UI | [L799](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L799) |
| M→H | `BOOL hudPromptPressed(int handle)` | 0.14.0 | VISE PE | Test prompt activation | Loopback UI | [L800](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L800) |
| M→H | `BOOL hudPromptShown(int handle)` | 0.14.0 | VISE PE | Check prompt visibility | Loopback UI | [L801](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L801) |
| M→H | `void hudPromptDelete(int handle)` | 0.14.0 | VISE PE | Delete prompt | Loopback UI | [L802](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L802) |
| M→H | `BOOL textLabelSet(uint32_t label, const char* text)` | 0.16.0 | VISE PE | Override text label | Loopback UI | [L809](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L809) |
| M→H | `void textLabelClear(uint32_t label)` | 0.16.0 | VISE PE | Remove override | Loopback UI | [L810](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L810) |
| M→H | `int textLabelGet(uint32_t label, char* out, int cap)` | 0.16.0 | VISE PE | Read label text | Loopback UI | [L811](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L811) |
| M→H | `int pauseRowAdd(const char* label, const char* text, VhPauseRowFn fn, void* ctx)` | 0.28.1 | PE | Add pause row and UI callback | Loopback UI | [L828](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L828) |
| M→H | `BOOL pauseRowRemove(int id)` | 0.28.1 | PE | Remove pause row | Loopback UI | [L829](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L829) |
| M→H | `BOOL pauseRowInfo(int id, VhPauseRowInfo* out)` | 0.28.1 | PE | Read row visibility/focus and selection state | Loopback UI | [L830](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L830) |
| M→H | `BOOL pauseRowPass(int id, BOOL pass)` | 0.29.1 | — | Pass selection through to game | Loopback UI | [L831](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L831) |
| M→H | `int alertOpen(const char* heading, const char* body, const char* buttons)` | 0.29.1 | — | Show game dialog | Loopback UI | [L843](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L843) |
| M→H | `BOOL alertUpdate(int id, const char* heading, const char* body, const char* buttons)` | 0.29.1 | — | Update dialog contents | Loopback UI | [L844](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L844) |
| M→H | `int alertPoll(int id)` | 0.29.1 | — | Poll button selection | Loopback UI | [L845](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L845) |
| M→H | `int alertState(int id)` | 0.29.1 | — | Query dialog state | Loopback UI | [L846](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L846) |
| M→H | `BOOL alertClose(int id)` | 0.29.1 | — | Dismiss dialog | Loopback UI | [L847](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L847) |
| M→H | `int settingsSectionAdd(const char* label)` | 0.29.1 | — | Register settings section | Loopback UI | [L854](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L854) |
| M→H | `BOOL settingsSectionRemove(int id)` | 0.29.1 | — | Remove settings section | Loopback UI | [L855](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L855) |
| M→H | `int settingsRowAdd(int section, const char* label, VhSettingsRowFn fn, void* ctx)` | 0.29.1 | — | Register settings row and callback | Loopback UI | [L863](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L863) |
| M→H | `BOOL settingsRowRemove(int id)` | 0.29.1 | — | Remove settings row | Loopback UI | [L864](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L864) |

### Textures and game image

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `int textureSwapAdd(const char* store, uint64_t offset, uint32_t storedSize, uint32_t size, const void* bytes)` | 0.25.0 | PE | Register texture-store substitution | Loopback Assets | [L874](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L874) |
| M→H | `BOOL textureSwapRemove(int id)` | 0.25.0 | PE | Remove substitution | Loopback Assets | [L875](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L875) |
| M→H | `int textureReplace(const char* store, uint64_t key, const char* png)` | 0.25.0 | PE | Replace texture from PNG | Loopback Assets | [L881](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L881) |
| M→H | `int textureSwapReads(int id)` | 0.25.0 | PE | Count intercepted texture reads | Loopback Assets | [L884](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L884) |
| M→H | `BOOL gameImageSet(void* base, uint64_t size)` | 0.17.0 | VISE PE | Supply mapped game image before discovery | Loopback Loader | [L890](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L890) |

### Outfit, timecycle, accounts and story

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `uint32_t outfitSave(Ped ped)` | 0.14.0 | VISE PE | Capture outfit | Loopback Gameplay | [L894](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L894) |
| M→H | `BOOL outfitApply(Ped ped, uint32_t outfit)` | 0.14.0 | VISE PE | Apply saved outfit | Loopback Gameplay | [L898](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L898) |
| M→H | `void outfitRelease(uint32_t outfit)` | 0.14.0 | VISE PE | Release outfit snapshot | Loopback Gameplay | [L899](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L899) |
| M→H | `int pedsDressed(Ped* out, int cap)` | 0.23.0 | PE | List recently dressed peds | Loopback Gameplay | [L906](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L906) |
| M→H | `int pedWorn(Ped ped, VhWornPiece* out, int cap)` | 0.28.1 | PE | Read worn pieces | Loopback Gameplay | [L918](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L918) |
| M→H | `BOOL pedWornRemove(Ped ped, uint32_t item)` | 0.28.1 | PE | Remove worn item | Loopback Gameplay | [L919](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L919) |
| M→H | `BOOL pedWornRemoveCategories(Ped ped, const uint32_t* categories, int count)` | 0.28.1 | PE | Remove categories of clothing | Loopback Gameplay | [L920](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L920) |
| M→H | `int pedWornKeys(Ped ped, VhWornKey* out, int cap)` | 0.29.1 | — | List worn asset keys | Loopback Gameplay | [L935](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L935) |
| M→H | `BOOL pedWornEquip(Ped ped, const uint8_t* key)` | 0.29.1 | — | Equip by asset key | Loopback Gameplay | [L942](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L942) |
| M→H | `int pedBody(Ped ped, VhBodyControl* out, int cap)` | 0.28.1 | PE | Query body controls | Loopback Gameplay | [L954](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L954) |
| M→H | `BOOL pedBodySet(Ped ped, uint32_t id, float value)` | 0.28.1 | PE | Set body control | Loopback Gameplay | [L955](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L955) |
| M→H | `BOOL timecycleSet(uint32_t modifier, float strength)` | 0.14.0 | VISE PE | Apply visual modifier with strength | Loopback Gameplay | [L959](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L959) |
| M→H | `void timecycleClear()` | 0.14.0 | VISE PE | Clear modifier | Loopback Gameplay | [L960](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L960) |
| M→H | `BOOL timecycleVarGet(uint32_t var, float* value)` | 0.18.0 | VISE PE | Read timecycle variable | Loopback Gameplay | [L965](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L965) |
| M→H | `BOOL timecycleVarSet(uint32_t var, float value)` | 0.18.0 | VISE PE | Override variable | Loopback Gameplay | [L966](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L966) |
| M→H | `void timecycleVarClear(uint32_t var)` | 0.18.0 | VISE PE | Clear variable override | Loopback Gameplay | [L967](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L967) |
| M→H | `int64_t moneyGet(int which)` | 0.14.0 | VISE PE | Read named account balance | Loopback Save | [L975](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L975) |
| M→H | `BOOL moneyAdd(int which, int64_t amount)` | 0.14.0 | VISE PE | Request account transaction | Loopback Save | [L982](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L982) |
| M→H | `int getVehicleParts(Vehicle vehicle, uint32_t* out, int cap)` | 0.9.0 | VISE PE | Enumerate fitted parts | Loopback Gameplay | [L994](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L994) |
| M→H | `BOOL addVehiclePart(Vehicle vehicle, uint32_t part)` | 0.9.0 | VISE PE | Fit part | Loopback Gameplay | [L995](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L995) |
| M→H | `BOOL removeVehiclePart(Vehicle vehicle, uint32_t part)` | 0.9.0 | VISE PE | Remove part | Loopback Gameplay | [L996](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L996) |
| M→H | `BOOL paintNearest(int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance)` | 0.27.0 | PE | Find closest paint color/part | Loopback Gameplay | [L1007](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1007) |
| M→H | `BOOL vehiclePaintNearest(Vehicle vehicle, int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance)` | 0.27.0 | PE | Find and fit closest matching paint | Loopback Gameplay | [L1008](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1008) |
| M→H | `BOOL addStoryCash()` | 0.5.0 | VISE PE | Run story cash cheat | Loopback Save | [L1014](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1014) |
| M→H | `int flowRun(const char* line, char* out, int cap)` | 0.6.0 | VISE PE | Execute story flow command | Loopback Story | [L1019](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1019) |
| M→H | `BOOL getFlowState(VhFlow* out)` | 0.10.0 | VISE PE | Inspect story flow state | Loopback Story | [L1032](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1032) |
| M→H | `BOOL setFlowRunning(BOOL run)` | 0.10.0 | VISE PE | Stop or resume flow | Loopback Story | [L1039](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1039) |
| M→H | `int getFlowActiveNodes(uint32_t* out, int cap)` | 0.10.0 | VISE PE | Enumerate active nodes | Loopback Story | [L1044](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1044) |

### Event queue and menu

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `int eventSubscribe(HMODULE module, const char* name, VhEventHandler handler, void* ctx)` | 0.12.0 | VISE PE | Subscribe to named or wildcard events | Loopback Tick | [L1062](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1062) |
| M→H | `BOOL eventUnsubscribe(int id)` | 0.12.0 | VISE PE | Remove subscription | Loopback Tick | [L1063](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1063) |
| M→H | `BOOL eventEmit(const char* name, const char* json)` | 0.12.0 | VISE PE | Queue UTF-8 event for next script tick | Loopback Tick | [L1064](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1064) |
| M→H | `int menuPageAdd(HMODULE module, const char* title)` | 0.12.0 | VISE PE | Register plugin page | Loopback Menu | [L1100](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1100) |
| M→H | `int menuItemAdd(int page, const VhMenuItem* item)` | 0.12.0 | VISE PE | Add menu row and callback | Loopback Menu | [L1101](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1101) |
| M→H | `BOOL menuItemSet(int page, int item, int value)` | 0.12.0 | VISE PE | Set row value | Loopback Menu | [L1102](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1102) |
| M→H | `BOOL menuPageOpen(int page)` | 0.12.0 | VISE PE | Request page opening | Loopback Menu | [L1103](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1103) |
| M→H | `uint32_t menuRegistryVersion()` | 0.12.0 | VISE PE | Read registry generation | Loopback Menu | [L1104](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1104) |
| M→H | `int menuPageList(int* ids, int cap)` | 0.12.0 | VISE PE | Enumerate pages | Loopback Menu | [L1105](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1105) |
| M→H | `int menuPageInfo(int page, char* title, int cap)` | 0.12.0 | VISE PE | Get page title | Loopback Menu | [L1106](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1106) |
| M→H | `int menuItemInfo(int page, int item, VhMenuItem* out, char* label, int labelCap, char* options, int optionsCap)` | 0.12.0 | VISE PE | Read row and strings | Loopback Menu | [L1107](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1107) |
| M→H | `BOOL menuItemUse(int page, int item, int value)` | 0.12.0 | VISE PE | Activate row or change value | Loopback Menu | [L1108](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1108) |
| M→H | `int menuTakeOpen()` | 0.12.0 | VISE PE | Consume pending open request | Loopback Menu | [L1109](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1109) |

### Saves, observation and script VM

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `uint32_t holdGameSaves(DWORD ms)` | 0.9.1 | VISE PE | Temporarily defer selected autosaves, not pause saves | Loopback Save | [L1120](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1120) |
| M→H | `void dropHeldSaves(uint32_t bits)` | 0.9.1 | VISE PE | Discard specified pending saves | Loopback Save | [L1123](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1123) |
| M→H | `int autosaveRunning()` | 0.9.1 | VISE PE | Query autosave activity | Loopback Save | [L1127](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1127) |
| M→H | `BOOL nativeWatch(uint64_t id, NativeWatcher watcher)` | 0.10.0 | VISE PE | Observe post-call results from game scripts | Loopback Loader | [L1140](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1140) |
| M→H | `int scriptList(uint32_t* ids, uint32_t* hashes, int cap)` | 0.19.0 | VISE PE | Enumerate running script threads and hashes | Loopback Story | [L1147](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1147) |
| M→H | `void* scriptStatics(uint32_t threadId, uint32_t module)` | 0.19.0 | VISE PE | Locate script static data | Loopback Story | [L1151](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1151) |
| M→H | `BOOL scriptFunctionCall(uint32_t program, uint32_t offset, const uint64_t* args, int argc, uint64_t* ret, int retc)` | 0.19.0 | VISE PE | Invoke script function in program | Loopback Story | [L1156](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1156) |
| M→H | `BOOL scriptNativeAs(uint32_t threadId, uint64_t native, const uint64_t* args, int argc, uint64_t* ret, int retc)` | 0.19.0 | VISE PE | Invoke a native in selected script context | Loopback Story | [L1161](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1161) |

### Phone

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `BOOL phoneAppAdd(uint32_t id, uint64_t icon)` | 0.10.0 | VISE PE | Register/update tile on next home build, not a launch handler | Loopback Phone | [L1177](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1177) |
| M→H | `BOOL phoneAppRemove(uint32_t id)` | 0.10.0 | VISE PE | Remove tile for future builds | Loopback Phone | [L1179](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1179) |
| M→H | `int phoneAppShown(uint32_t id)` | 0.10.0 | VISE PE | Count insertions in home grids | Loopback Phone | [L1182](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1182) |
| M→H | `int phoneHomeApps(uint32_t* out, int cap)` | 0.26.0 | PE | List stock home app IDs | Loopback Phone | [L1188](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1188) |
| M→H | `int phoneHomeStatus(uint32_t* ids, uint32_t* flags, int cap)` | 0.27.0 | PE | Read stock tile IDs with flags | Loopback Phone | [L1194](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1194) |
| M→H | `int phoneHomeGeneration()` | 0.28.1 | PE | Detect grid or badge change | Loopback Phone | [L1198](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1198) |
| M→H | `uint32_t phoneFocusedApp()` | 0.26.0 | PE | Read focused tile ID | Loopback Phone | [L1203](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1203) |
| M→H | `int phoneThreads(VhPhoneThread* out, int cap)` | 0.29.1 | — | Enumerate player message threads | Loopback Phone | [L1220](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1220) |
| M→H | `int phoneMessages(uint32_t thread, uint32_t* out, int cap)` | 0.29.1 | — | List message keys oldest first | Loopback Phone | [L1221](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1221) |
| M→H | `int phoneMessageState(uint32_t message)` | 0.29.1 | — | Read message and reply flags | Loopback Phone | [L1222](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1222) |
| M→H | `int phoneContacts(VhPhoneContact* out, int cap)` | 0.29.1 | — | List phone contacts | Loopback Phone | [L1242](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1242) |
| M→H | `int phoneSims(VhPhoneSim* out, int cap)` | 0.29.1 | — | List phone SIMs | Loopback Phone | [L1243](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1243) |
| M→H | `int phoneSimThreads(uint32_t sim, uint32_t* out, int cap)` | 0.29.1 | — | List threads on SIM | Loopback Phone | [L1244](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1244) |
| M→H | `BOOL phoneScreenShow(int layer)` | 0.24.0 | PE | Present recorded layer on phone, zero restores | Loopback Phone | [L1252](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1252) |
| M→H | `BOOL phoneScreenOpen()` | 0.24.0 | PE | Query recent phone rendering | Loopback Phone | [L1255](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1255) |

### Sound and presentation

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `int audioPlay(const wchar_t* path, float volume, BOOL loop)` | 0.14.0 | VISE PE | Play file with gain/loop | Loopback Audio | [L1265](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1265) |
| M→H | `int audioPlayAt(const wchar_t* path, Vector3 pos, float range, float volume, BOOL loop)` | 0.14.0 | VISE PE | Play spatial file with attenuation | Loopback Audio | [L1268](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1268) |
| M→H | `int audioError(char* out, int cap)` | 0.14.0 | VISE PE | Read audio error | Loopback Audio | [L1270](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1270) |
| M→H | `BOOL audioStop(int id)` | 0.14.0 | VISE PE | Stop playback | Loopback Audio | [L1272](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1272) |
| M→H | `BOOL audioVolume(int id, float volume)` | 0.14.0 | VISE PE | Change gain | Loopback Audio | [L1274](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1274) |
| M→H | `int audioPlaying(int id)` | 0.14.0 | VISE PE | Query playback | Loopback Audio | [L1276](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1276) |
| M→H | `BOOL audioState(int id, uint64_t* samplesPlayed, float* volume)` | 0.14.0 | VISE PE | Read samples played and gain | Loopback Audio | [L1279](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1279) |
| M→H | `BOOL audioMove(int id, Vector3 pos)` | 0.16.0 | VISE PE | Move spatial source | Loopback Audio | [L1282](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1282) |
| M→H | `int presentRegister(VhPresentFn fn, void* ctx)` | 0.14.0 | VISE PE | Register D3D12 frame callback | Loopback Graphics | [L1305](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1305) |
| M→H | `BOOL presentUnregister(int id)` | 0.14.0 | VISE PE | Remove frame callback | Loopback Graphics | [L1306](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1306) |
| M→H | `BOOL presentSeen()` | 0.14.0 | VISE PE | Check recent frame interception | Loopback Graphics | [L1307](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1307) |
| M→H | `int captureScreen(const char* utf8Path, BOOL overlay)` | 0.21.0 | PE | Request PNG on next present | Loopback Graphics | [L1314](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1314) |
| M→H | `int captureScreenState(int id)` | 0.21.0 | PE | Poll capture | Loopback Graphics | [L1317](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1317) |

### Build, memory and hooks

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `uint32_t getGameVersion()` | 0.1.0 | AC VISE PE | Read PE timestamp, not semantic version | Loopback Build | [L1322](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1322) |
| M→H | `int getGameBuildName(char* out, int cap)` | 0.9.1 | VISE PE | Read game build name | Loopback Build | [L1326](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1326) |
| M→H | `bool gameStoryKnown()` | 0.9.1 | VISE PE | Check known story layout | Loopback Build | [L1327](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1327) |
| M→H | `int getHookFeature(const char* name)` | 0.12.0 | VISE PE | Query feature by exact name (1 usable, 0 unavailable, -1 unknown) | Loopback Build | [L1333](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1333) |
| M→H | `uint32_t getHookVersion()` | 0.1.0 | AC VISE PE | Read packed hook version | Loopback Build | [L1335](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1335) |
| M→H | `void logLine(const char* utf8)` | 0.1.0 | AC VISE PE | Write UTF-8 line to host log | Loopback Log | [L1337](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1337) |
| M→H | `void* getGameBase()` | 0.1.0 | AC VISE PE | Get mapped game base | Loopback Loader (arena only) | [L1339](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1339) |
| M→H | `BOOL memRead(const void* address, void* out, size_t size)` | 0.12.0 | VISE PE | Copy readable bytes to caller | Loopback Loader | [L1345](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1345) |
| M→H | `BOOL memWrite(void* address, const void* in, size_t size)` | 0.12.0 | VISE PE | Copy to already writable data only | Loopback Loader | [L1346](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1346) |
| M→H | `int hookInstall(HMODULE module, void* target, void* detour, void** original, const void* expected, int expectedSize)` | 0.12.0 | VISE PE | Register guarded detour and return original trampoline | Loopback Loader (tokens only) | [L1355](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1355) |
| M→H | `BOOL hookRemove(int id)` | 0.12.0 | VISE PE | Remove registered detour | Loopback Loader (tokens only) | [L1356](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1356) |
| M→H | `void* patternFind(const char* pattern, int* count)` | 0.12.0 | VISE PE | Find image pattern and match count | Loopback Loader | [L1357](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1357) |
| M→H | `void* getGameImage(size_t* size)` | 0.12.0 | VISE PE | Query image base and size | Loopback Loader (arena only) | [L1358](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1358) |
| M→H | `void* gameFn(const char* name)` | 0.20.0 | VISE PE | Look up named engine function or global | Loopback Loader | [L1369](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1369) |
| M→H | `int gameFieldInfo(const char* name, char* out, int cap)` | 0.20.0 | VISE PE | Describe field and availability | Loopback Loader | [L1370](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1370) |
| M→H | `BOOL gameFieldGet(Entity e, const char* name, double* value)` | 0.20.0 | VISE PE | Read named field | Loopback Loader | [L1371](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1371) |
| M→H | `BOOL gameFieldSet(Entity e, const char* name, double value)` | 0.20.0 | VISE PE | Set named field | Loopback Loader | [L1372](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1372) |

### Ownership and diagnostics

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `int inputClaim(HMODULE module, const char* owner, const int* keys, int count, const char* label)` | 0.20.0 | VISE PE | Declare key combo, without blocking it | Loopback Input | [L1381](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1381) |
| M→H | `void inputRelease(int id)` | 0.20.0 | VISE PE | Release key claim | Loopback Input | [L1382](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1382) |
| M→H | `int inputConflicts(int id, char* out, int cap)` | 0.20.0 | VISE PE | List collisions with claim | Loopback Input | [L1383](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1383) |
| M→H | `int inputClaimsText(char* out, int cap)` | 0.20.0 | VISE PE | Describe registered claims | Loopback Input | [L1384](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1384) |
| M→H | `int inputOwnerPush(HMODULE module, const char* name, uint32_t block)` | 0.21.0 | PE | Push modal owner with block flags | Loopback Input | [L1395](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1395) |
| M→H | `BOOL inputOwnerPop(int id)` | 0.21.0 | PE | Remove owner | Loopback Input | [L1396](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1396) |
| M→H | `BOOL inputOwnerIsTop(int id)` | 0.21.0 | PE | Test whether owner is top | Loopback Input | [L1397](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1397) |
| M→H | `int inputOwnerTop(char* name, int cap)` | 0.21.0 | PE | Get current owner name | Loopback Input | [L1398](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1398) |
| M→H | `BOOL entityOwnerSet(Entity entity, const char* owner)` | 0.21.0 | PE | Tag entity by owner | Loopback Gameplay | [L1407](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1407) |
| M→H | `int entityOwnerGet(Entity entity, char* out, int cap)` | 0.21.0 | PE | Read ownership tag | Loopback Gameplay | [L1408](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1408) |
| M→H | `int entitiesOwnedBy(const char* owner, Entity* out, int cap)` | 0.21.0 | PE | List tagged entities | Loopback Gameplay | [L1409](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1409) |
| M→H | `int getNativeCount()` | 0.9.0 | VISE PE | Count resolved native IDs | Loopback Native | [L1413](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1413) |
| M→H | `int getLayerName(char* out, int cap)` | 0.9.0 | VISE PE | Read runner name | Loopback Build | [L1414](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1414) |
| M→H | `int getLogPath(char* out, int cap)` | 0.9.0 | VISE PE | Read host log path | Loopback Log | [L1415](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1415) |
| M→H | `int getPatterns(char* out, int cap)` | 0.9.0 | VISE PE | Report engine pattern resolution | Loopback Loader | [L1419](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1419) |
| M→H | `void pluginsReload()` | 0.9.0 | VISE PE | Schedule end-of-tick plugin reload | Loopback Tick | [L1426](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1426) |
| M→H | `void unloadHandlerRegister(HMODULE module, void (*handler)())` | 0.10.0 | VISE PE | Register pre-reload cleanup, not process shutdown | Loopback Tick | [L1436](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1436) |
| M→H | `int getPluginCount()` | 0.9.0 | VISE PE | Count attempted plugin loads | Loopback Build | [L1438](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1438) |
| M→H | `float getPluginTime(int index, float* most)` | 0.12.0 | VISE PE | Read average and peak plugin time | Loopback Build | [L1444](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1444) |
| M→H | `int getPluginNeeds(int index, char* out, int cap)` | 0.21.0 | PE | Read plugin requirements | Loopback Build | [L1460](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1460) |
| M→H | `int getPluginInfo(int index, char* name, int cap, uint32_t* error)` | 0.9.0 | VISE PE | Get plugin name and load error | Loopback Build | [L1461](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1461) |
| M→H | `int getHookBuild(char* out, int cap)` | 0.9.1 | VISE PE | Read hook build string | Loopback Build | [L1467](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1467) |
| M→H | `BOOL supportBundle(char* outPath, int cap)` | 0.21.0 | PE | Create diagnostic archive | Loopback Desktop | [L1474](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1474) |
| M→H | `int getHookKey(int which)` | 0.9.1 | AC VISE PE | Read host shortcut | Loopback Input | [L1486](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1486) |
| M→H | `BOOL setHookKey(int which, int vk)` | 0.9.1 | AC VISE PE | Change and persist shortcut | Loopback Input | [L1487](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1487) |
| M→H | `void requestPluginReload()` | 0.9.1 | AC VISE PE | Request reload after scripts | Loopback Tick | [L1488](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1488) |
| M→H | `void setPerfLog(BOOL on)` | 0.9.1 | AC VISE PE | Toggle periodic timing logs | Loopback Log | [L1492](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1492) |
| M→H | `BOOL gameInView()` | 0.9.1 | AC VISE PE | Check game window visibility | Loopback Desktop | [L1498](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1498) |

### Archive jobs

| Direction | C signature | First | Also in | Purpose | Vicewave | SDK line |
|---|---|---|---|---|---|---|
| M→H | `int rpfModInstall(const char* utf8Path)` | 0.13.0 | VISE PE | Queue archive mod installation | Loopback Assets | [L1520](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1520) |
| M→H | `int rpfModUninstall(const char* utf8Name)` | 0.13.0 | VISE PE | Queue removal | Loopback Assets | [L1521](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1521) |
| M→H | `int rpfModList()` | 0.13.0 | VISE PE | Queue installed mod listing | Loopback Assets | [L1522](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1522) |
| M→H | `int rpfModJobState(int job)` | 0.13.0 | VISE PE | Poll archive job | Loopback Assets | [L1523](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1523) |
| M→H | `int rpfModJobOutput(int job, char* out, int cap)` | 0.13.0 | VISE PE | Read job output | Loopback Assets | [L1526](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1526) |
| M→H | `int rpfModInfo(char* out, int cap)` | 0.13.0 | VISE PE | Describe archive tool setup | Loopback Assets | [L1529](https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h#L1529) |

## Sources

[1] https://github.com/skuza-oss/vodka/blob/da4549a766325faecbd58d7c0b830b1614d2b44b/apps/larp/src/mods.rs — VODKA v0.8.1 · loader
[2] https://github.com/skuza-oss/vodka/blob/da4549a766325faecbd58d7c0b830b1614d2b44b/apps/larp/src/main.rs — vodka · apps/larp/src/main.rs
[3] https://github.com/skuza-oss/vodka/blob/da4549a766325faecbd58d7c0b830b1614d2b44b/README.md — vodka · README.md
[4] https://github.com/skuza-oss/vodka/releases/tag/v0.8.1 — skuza-oss/vodka/releases/tag/v0.8.1
[5] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/main.h — vicehook · sdk/inc/main.h
[6] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/abi/exports.txt — vicehook · sdk/abi/exports.txt
[7] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/docs/PLUGINS.md — vicehook · docs/PLUGINS.md
[8] https://github.com/ACDevkit/vicehook/blob/cf3a3b08790937e9c1ebb50a180121cbe4e4e945/sdk/inc/main.h — ac · sdk/inc/main.h
[9] https://github.com/letilav0/VISE/blob/1e2b7a42df16241ad186d91570803e3cfbeb1561/compat/vicehook/vicehook.def — VISE · compat/vicehook/vicehook.def
[10] https://github.com/letilav0/VISE/blob/1e2b7a42df16241ad186d91570803e3cfbeb1561/compat/vicehook/README.md — VISE · compat/vicehook/README.md
[11] https://github.com/letilav0/VISE/blob/1e2b7a42df16241ad186d91570803e3cfbeb1561/compat/vicehook/include/vise/compat/vicehook_bridge.h — VISE · compat/vicehook/include/vise/compat/vicehook_bridge.h
[12] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/src/core.cpp — vicehook · src/core.cpp
[13] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/src/visehost.cpp — vicehook · src/visehost.cpp
[14] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/compat/vise/vise.h — vicehook · sdk/compat/vise/vise.h
[15] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/compat/shvi/shvi.h — vicehook · sdk/compat/shvi/shvi.h
[16] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/phonemod/Cargo.toml — PandaMart v7 · apps/phonemod/Cargo.toml
[17] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/phonemod/src/lib.rs — PandaMart v7 · apps/phonemod/src/lib.rs
[18] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/phonemod/src/front.rs — PandaMart v7 · apps/phonemod/src/front.rs
[19] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/phonemod/src/vicehook.rs — PandaMart v7 · apps/phonemod/src/vicehook.rs
[20] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src/shop.rs — PandaMart v7 · apps/larp/src/shop.rs
[21] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/phonemod/src/xinput.rs — PandaMart v7 · apps/phonemod/src/xinput.rs
[22] https://github.com/Leering/PandaMart/releases/tag/v7 — Leering/PandaMart/releases/tag/v7
[23] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src/visephone.rs — PandaMart v7 · apps/larp/src/visephone.rs
[24] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/apps/larp/src/visephone_lifecycle.rs — PandaMart v7 · apps/larp/src/visephone_lifecycle.rs
[25] https://github.com/Leering/PandaMart/blob/e1732d800af3121e5af4ab465db593e51a57f15c/crates/larp-i18n/src/lib.rs — PandaMart v7 · crates/larp-i18n/src/lib.rs
[26] https://github.com/letilav0/VISE/blob/1e2b7a42df16241ad186d91570803e3cfbeb1561/core/include/vise/core_runtime.h — VISE · core/include/vise/core_runtime.h
[27] https://github.com/letilav0/VISE/blob/1e2b7a42df16241ad186d91570803e3cfbeb1561/core/include/vise/game_ui.hpp — VISE · core/include/vise/game_ui.hpp
[28] https://github.com/0x000NULL/vicehook/releases/tag/v0.28.1 — 0x000NULL/vicehook/releases/tag/v0.28.1
[29] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/sdk/inc/types.h — vicehook · sdk/inc/types.h
[30] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/LICENSE — vicehook · LICENSE
[31] https://github.com/meneerkrabs/Vicewave/blob/4a8a9a2c9860928e0d1bdf468f885c76542a8a9b/LeonidaLoader/source/main.c — Vicewave · LeonidaLoader/source/main.c
[32] https://github.com/meneerkrabs/Vicewave/blob/4a8a9a2c9860928e0d1bdf468f885c76542a8a9b/LeonidaMenu/src/hooks.c — Vicewave · LeonidaMenu/src/hooks.c
[33] https://github.com/meneerkrabs/Vicewave/blob/4a8a9a2c9860928e0d1bdf468f885c76542a8a9b/LeonidaMenu/src/native_call.c — Vicewave · LeonidaMenu/src/native_call.c
[34] https://github.com/meneerkrabs/Vicewave/blob/4a8a9a2c9860928e0d1bdf468f885c76542a8a9b/LeonidaMenu/src/mcp_protocol.c — Vicewave · LeonidaMenu/src/mcp_protocol.c
[35] https://github.com/meneerkrabs/Vicewave/blob/4a8a9a2c9860928e0d1bdf468f885c76542a8a9b/LeonidaMenu/src/mcp_menu.h — Vicewave · LeonidaMenu/src/mcp_menu.h
[36] https://github.com/meneerkrabs/Vicewave/blob/4a8a9a2c9860928e0d1bdf468f885c76542a8a9b/tools/romp/vise-luau/menu-link/src-vise/vise_glue.c — Vicewave · tools/romp/vise-luau/menu-link/src-vise/vise_glue.c
[37] https://github.com/meneerkrabs/Vicewave/blob/4a8a9a2c9860928e0d1bdf468f885c76542a8a9b/tools/romp/vise-luau/menu-link/src-vise/vise_lua_bindings.c — Vicewave · tools/romp/vise-luau/menu-link/src-vise/vise_lua_bindings.c
[38] https://github.com/meneerkrabs/Vicewave/blob/4a8a9a2c9860928e0d1bdf468f885c76542a8a9b/LeonidaMenu/src/fs_client.h — Vicewave · LeonidaMenu/src/fs_client.h
[39] https://github.com/meneerkrabs/Vicewave/blob/4a8a9a2c9860928e0d1bdf468f885c76542a8a9b/LeonidaMenu/src/natives.h
[40] https://github.com/0x000NULL/vicehook/blob/b6112429f24729d5c55d75e27d879205e8924a0f/sdk/abi/exports.txt
[41] https://github.com/letilav0/VISE/blob/1e2b7a42df16241ad186d91570803e3cfbeb1561/compat/vicehook/src/vicehook_dll.cpp
[42] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/src/shvihost.cpp
[43] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/src/events.cpp
[44] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/src/input.cpp
[45] https://github.com/0x000NULL/vicehook/blob/c787bd1af59f7ee2049c2adfcb31ddb974f134e7/src/menuapi.cpp
