# BUILD: menu-image en gedeelde Luau/libc-heap in één allocatie

**Huidige heap: 576 KiB** sinds `1642cf5`. Zie [de meting met shop.luauc](#576-kib-heap-voor-shopluauc-22-12-2026).
De eerdere metingen hieronder horen bij hun eigen build. De afmetingen en
allocatiegrenzen van die builds zijn geen limieten voor alle versies.

## Probleem (gemeten)

De vorige menu-ELF had `image_size` `0x330000` (3.342.336 B). Samen met de 1 MiB heap
(`LIBC_HEAP_SIZE = 0x100000`) is dat `0x430000` (4,39 MB), boven het plafond van ~4 MB dat de verse
game aan debug-allocs geeft (de oude werkende loader zat op ~2,7 MB totaal). Doel: `image_size`
≤ `0x2a0000`, liefst ~`0x280000`, zodat `image_size + 1 MiB` binnen 4 MB past.

Vervolgmeting op de console: de gemergede image+heap-alloc van `0x390000` (`image_size` `0x290000` +
1 MiB heap) faalde met `IMAGE 0x0 ... alloc failed`; `0x330000` en `0x290000` lukten eerder wel.
Daarom is de heap verlaagd naar 512 KiB (`LIBC_HEAP_SIZE = 0x80000`): `image_size + heap =
0x310000` (3.211.264 B), onder het bewezen werkende `0x330000`.

De grootste posten in de oude ELF: `.bss` 601.024 B (waarvan 3×64 KiB XML-werkbuffers, 64 KiB
script-bytecodebuffer, 64 KiB libc-noodpoot, 48 KiB maploc-blips, 32 KiB savedloc-buffers),
`.rodata` 893.187 B (waarvan 750.792 B `kObjectBrowserModels`: 13.407 × 56 B), `.text` 916.954 B
(Luau-VM) en `.rela.dyn` 155.856 B.

## Oplossing (functionaliteit behouden)

1. **Objectbrowser-DB compacter** (`tools/gen_objectdb.py`, `LeonidaMenu/src/tables/menu_objectdb.c`,
   `objectbrowser.h/.c`, `LeonidaMenu/tests/test_objectdb.py`):
   `ObjectBrowserModel` was `{uint64 hash; char name[41]}` = 56 B per rij. Nu een packed
   `{uint64 hash; uint32 name_off}` = 12 B per rij plus één NUL-gescheiden naam-blob
   `kObjectBrowserModelNames`; de UI gebruikt `objectbrowser_model_name(index)`.
   13.407 rijen: 750.792 B → 160.884 + 378.597 = 539.481 B (**−211.311 B**). De generator en de
   objectdb-test schrijven/lezen het nieuwe formaat.
2. **Grote statische buffers naar de loader-arena (malloc, lazy)** in plaats van `.bss`:
   - `community_favorites_flow.c`, `community_presets_menu.c`, `xml_slots_effects.c`:
     3 × 64 KiB XML-werkbuffer (192 KiB) → bij eerste gebruik uit de arena;
   - `savedloc.c`: `names` + `filebuf` 2 × 16 KiB → arena;
   - `maploc.c`: `blips[4096]` (48 KiB) → arena;
   - `menu-link/src-vise/vise_glue.c`: `s_fs.bytes[64 KiB]` → arena;
   - `libc/src/ol_freestanding_luau_libc.c`: statische noodpoot `OL_LIBC_ARENA_SIZE` 64 KiB → 16 KiB
     (de loader levert 512 KiB en roept `ol_libc_set_arena()` vóór de eerste Luau-alloc).
   Samen **−393.168 B** `.bss` (601.024 → 207.856 B). De arena is nu 512 KiB (`0x80000`): de
   grootste gemeten VM-piek uit de hosttests is 388.160 B (379 KiB; oudere hosttest 420.880 B),
   dus 136.128 B marge. De lazy buffers samen ≈ 344 KiB passen er niet allemaal tegelijk bij
   (VM + alle buffers ≈ 732 KiB > 512 KiB); ze worden per module bij gebruik gealloceerd.
3. **Luau-VM lean** (`luau/VM/src/linit.cpp`, `build/build.sh`):
   `luaL_openlibs` opent alleen nog `base`, `table`, `string`, `math`, `os`, `buffer`.
   Geschrapt: `coroutine`, `debug`, `utf8`, `bit32`, `vector`. (`os` blijft: de bindings
   `v.time.now/date` roepen `os.time`/`os.date`; `buffer` blijft: de API-testen gebruiken
   `buffer.create/tostring`; scripts gebruiken base/string/table/math.)
   Daarnaast compileert `build.sh` de Luau-VM (`libluau_vm.a`) met `-Os` in plaats van `-O2`
   (`-Os` voor de VM-bronnen; menu-LTO blijft `-O2`). Samen **−48.144 B** `.text`.
4. **Native-tabel**: de runtime-tabel in `vise_glue.c` (`kEntries`, hash→handler) is al minimaal:
   3 rijen × 16 B = 48 B, gesorteerd op hash. Het grote `ol_native_table_data.c` uit
   `sdk-integratie` wordt niet in de menu-ELF gelinkt (alleen `ps5_vise_host`,
   `ps5_vise_backend_openleonida`, `deck_plugin`, `luau_embed` + `libluau_vm.a`), dus daar valt niets
   te winnen; ongewijzigd gelaten. `native_call`, clock-leesgadget (`fx_read32(0xeb99610)`),
   bindings en script-manager zijn niet aangeraakt.

Let op: commit `0784c06` ("Voortgang subagents…") had op main de loader/types.h van 62dce30
teruggedraaid (geen heap-alloc, geen `OL_CTRL_HEAP*`). Deze build is weer op de 62dce30-basis
gezet: loader met 1 MiB heap in de image-allocatie en `OL_CTRL_HEAP`-velden in `types.h`.

## Secties en image_size

| Post | Voor | Na |
|---|---:|---:|
| `.text` | 916.954 B | 868.810 B |
| `.rodata` | 893.187 B | 679.747 B |
| `.bss` | 601.024 B | 207.856 B |
| `.rela.dyn` | 155.856 B | 153.096 B |
| `.data` | 79.460 B | 79.460 B |
| `kObjectBrowserModels` + namen | 750.792 B | 539.481 B |
| laatste PT_LOAD einde (`vaddr+memsz`) | `0x32d9c0` | `0x28d9f0` |
| **image_size** | **`0x330000`** (3.342.336 B) | **`0x290000`** (2.686.976 B) |

`image_size + 512 KiB heap = 0x310000` (3.211.264 B) < `0x330000` (3.342.336 B, bewezen werkend eerder): 0x20000 marge.

## Build en uitkomst

`./build/build.sh` (menu `PADTICK=1 TICKDIV=10 VISE=1`, loader `NOPATCH=1 LOCKHOOK=1`), daarna
`python3 tools/check_loader_blob.py --loader ... --menu ...`.

| Artefact | Grootte | sha256 |
|---|---:|---|
| `LeonidaMenu.elf` | 2.643.744 B | `03554b8e5791998d25e04f267c9c8b0c77559e647c91138296805963f889f962` |
| `LeonidaLoader.elf` | 2.804.440 B | `80d77d46c5be486b2bba6495c73fee434cbb2a2794cc80819e8d9abf2e4e8881` |

- Memory: 0 undefined symbolen (`llvm-nm -u`), entry `0x872f0` (`menu_entry`).
- PT_LOADs: `0x0..0xd41ca` (text), `0xd41d0..0x2257d8` (const+rela), `0x228000..0x28d9f0`
  (data + bss), image_size `0x290000`.
- Blobcontrole: rc 0 `GELIJK`, menublob op offset `0x1c220`, 2.643.744 B, sha `03554b8e…`.
- Loader: 3 gewone `dbg_alloc` (tramp `0x4000`, ext `0x10000`, image+heap `0x310000`) +
  1 `dbg_alloc_hinted` voor de ctrl-page (`0x4000` op `0x9200000000`) = 4 allocaties.
  image = basis, heap = basis + `image_size` (`0x290000`, 16 KiB uitgelijnd), heap `0x80000`;
  `dbg_protect` over image+heap (`0x310000`) en over de ctrl-page (`0x4000`). De eerdere
  gecombineerde ctrl+heap hinted-alloc van `0x104000` faalde op de console (`alloc failed`);
  de losse hinted ctrl-alloc werkte eerder wel.
- Hosttests: `bash scripts/run_all_host.sh` rc 0 — `PASS 22 host test commands` (normal + san),
  `Registered names 254`, `HOST FIXTURE PASS checks=136 logs=123`, `PASS 23 cases, 324 checks`,
  110.424 gerapporteerde checks. De VM-hosttest (`created current=273640`, `chunk current=388160`)
  en alle adapter/deck/integratie-tests draaien mee.
- `build.sh` eindigt met `OK: herbouw komt byte-identiek terug` (menu- en loader-sha hierboven).

## Open punten

- Geen consolecontact: de combinatie image+heap in één gewone `dbg_alloc` van `0x310000`
  (image `0x290000`, heap `0x80000` op basis + `0x290000`) en ctrl apart via
  `dbg_alloc_hinted` (`0x4000` op `0x9200000000`) is nog niet op de PS5 gemeten. De eerdere
  gemergede `0x390000` faalde (`IMAGE 0x0 ... alloc failed`); `0x330000` en `0x290000` werkten
  eerder wel, en `0x310000` ligt daaronder. Faalt de image+heap-alloc toch, dan blijft dat een
  losse loader-meting (log `heap 0x0` / `alloc failed`, rc 3).
- De lazy XML/scriptbuffers leven in de 512 KiB loader-arena en worden niet vrijgegeven. De
  VM-piek (388.160 B) past ruim, maar VM + alle lazy buffers samen ≈ 732 KiB overschrijdt 512 KiB:
  bij scripts boven ~64 KiB bytecode of veel gelijktijdige community-acties kan de arena vollopen
  (malloc geeft dan NULL en de actie doet niets). `s_fs.bytes` is één 64 KiB-blok, gelijk aan de
  oude `SCRIPT_BYTES_MAX`.
- `-Os` voor de Luau-VM kan de script-tick iets langzamer maken dan `-O2`; de hosttests en
  fixture-timings zijn gehaald.
- `ol_libc_set_arena()` moet vóór de eerste menu-malloc lopen (`vise_start` in `ol_vise_tick`, na de
  menu-modules in dezelfde tick); de lazy buffers worden pas bij gebruik gealloceerd en vallen
  anders terug op de 16 KiB noodpoot (NULL → actie doet niets tot de arena er is).

## Crash-fix 21-12 (consolemeting 16:35: mailbox-magic weg + 'game gone')

**Bevinding.** De mailbox-detectie klopt: `ol_rpc_box` staat in de 865b3c6f-ELF op vaddr `0x230628`
(magic-bytes `4f 4c 52 50 43 42 58 31` = `OLRPCBX1`); met image `0x18000` is dat `0x248628`.
Toch las `ol_bridge_reset()` daar geen magic (-2) en bleef `tick frame/hooks/open 307 843 0` op
open=0. De image-write van `0x290000` B in één `CMD_PROC_WRITE` landde niet volledig: `.text` en de
buildstamp op `0xf9e60` (< 1 MiB) klopten, maar `.data` (vanaf `0x228000`) stond in het spelproces
op nul. Daardoor was ook `g_viseOn` (`0x23b658`, .data) nul: de VISE-tick draaide niet, en de crash
kwam uit menu-code (`acq_hook` → `gfx_tick`) die de .data-tabellen als null/verkeerd zag.

**Fixes.**
1. `LeonidaLoader/source/main.c`: `dbg_write()` geeft nu een bool terug (status van de debug-server
   gecontroleerd) en `dbg_write_image()` schrijft de image in blokken van 64 KiB met controle per
   blok; na de write wordt de mailbox-magic teruggelezen en gelogd (`image mailbox magic lo/hi`,
   verwacht lo/hi `0x50524c4f 0x31584243`), en bij bridge_start een mismatch gelogd
   (`bridge: mailbox magic lo/hi`).
2. VISE start pas na bevestigde bridge: de loader zet `CTRL+0x198 = 0x56495345` ("VISE",
   `OL_CTRL_VISE_GO`) alleen als `ol_bridge_reset()` de mailbox vindt; `ol_vise_tick()` wacht
   daarop vóór `vise_start()`. In `vise_start()` staan `ol_libc_set_clock_ms()` en
   `ol_libc_set_arena()` nu vóór `vise_plugin_init()` (anders zet een vroege malloc de 16 KiB
   noodpoot vast) en `s_ready = 1` pas na de arena/manager-init.
3. De shrink-set op main was door commit `4a8a41f` teruggedraaid (compacte objectdb, arena-buffers,
   heap-velden in `types.h`/`main.c`); die is uit `370ed36` hersteld. Zonder die restore bouwt de
   repo niet (OL_CTRL_HEAP ontbrak) en is het menu ~213 KB groter.

**Verificatie.** `./build/build.sh` rc 0, `0 GELIJK: de loader draagt precies deze menubuild`,
`OK: herbouw komt byte-identiek terug`; menu 0 undefined, entry `0x872f0`, `ol_rpc_box` nog steeds
`0x230628`. sha256: menu `03554b8e5791998d25e04f267c9c8b0c77559e647c91138296805963f889f962`
(2.643.744 B), loader `df14ab82fe836c065d75fe4584ea38fb5e254247e61ba625f8afaef22d63ebd6`
(2.804.400 B).

**A/B-test op console.** (a) Met deze loader+menu moet het log `image mailbox magic lo/hi` tonen met
`lo 0x50524c4f` / `hi 0x31584243` (`OLRPCBX1`), daarna `bridge: start` en (zonder
mismatch) `OL_CTRL_VISE_GO`; pas dan start VISE. (b) Blijft het spel daarna alsnog vallen, bouw het
menu met `-DOL_VISE_ON=0` (of laat `CTRL+0x198` weg) als isolatie: zonder VISE-start maar met
werkende mailbox/tabellen is een crash dan direct aan de VISE-tick/VM te wijten.

## Crash-fix 2 (consolemeting 17:01: magic direct na write goed, bij bridge `0 0 0`)

**Meting.** De nieuwe loader (chunked write, `b307dc6`) logt direct na de image-write
`image mailbox magic lo/hi 1347570767 827867715 0` = `0x50524c4f 0x31584243` (`OLRPCBX1`, goed), en
na `menu installed` / probe bij `bridge: mailbox magic lo/hi 0 0 0` + `no OpenLeonida mailbox`,
gevolgd door `game gone`.

**Onderzoek (offline).**
- PT_LOADs van menu `03554b8e`: `0x0..0xd420a` (text, file), `0xd4210..0x2257d8` (const+rela, file),
  `0x228000 filesz 0x32d58 (eind 0x25ad58) memsz 0x659f0 (eind 0x28d9f0)` → `image_size` `0x290000`.
  In het spel met image `0x18000`: text `0x18000..0xec20a`, rodata `0xec210..0x23d7d8`,
  .data `0x240000..0x253664` (`ol_rpc_box` 0x230628 vaddr = abs 0x248628, `g_viseOn` 0x23b658),
  tabellen t/m abs 0x272d58, .bss abs 0x272e00..0x2a59f0; ext `0x8000..0x18000`, tramp
  `0x4000..0x8000`, heap `0x2a8000..0x328000`, ctrl `0x9200000000`. Geen overlap; de image-alloc is
  één `dbg_alloc(0x310000)` en grenst exact aan ext/heap.
- De loader schrijft na de image-write niets meer in het image-gebied: alle `put64`'s gaan naar
  CTRL (`0x9200000000`), naar geverifieerde .bss-symbolen (`g_orig 0x273480`, `g_args 0x28d850`,
  `g_fnGettimeofday 0x268260`, `g_fnUtcToLocal 0x268268`, `g_acq_orig 0x273430`; `llvm-nm` bevestigd
  `b`), naar de game-slots, tramp `0x4000` of game-text. Geen bss-zero, geen herstelwrite, geen
  protect-overlap. **De loader zelf zeroed .data niet.**
- Wat er tussen write en bridge in het spelproces draait is de menu zelf: de hook-slots gaan op
  `main.c` (pad/acq) live vóór `menu_identify`/PPID-patch/lockhook/probe, dus elke tick (`acq_hook →
  gfx_tick`, `pad_hook → script_hook`) loopt in dat venster. Alleen de game/menu kan .data daar raken
  (of het proces is weg en de read levert nullen).

**Instrumentatie.** `magic_check(tag, ...)` logt per checkpoint `magic@<tag> ok/lo/hi`: `ok` zegt of
de debug-read zelf lukte (0 = proces dood/niet leesbaar, 1 = leesbaar; lo/hi 0 bij ok 1 = echt
gezeroed). Checkpoints: `write`, `hud` (na de HUD-wacht, vóór hooks), `slots`, `identify`, `ppid`,
`lockhook`, `installed`, `prebridge`.

**Fix.** `local` (de byte-exacte, al gerelocate image) blijft leven tot de bridge. `magic_check` met
`repair=1` herschrijft bij een ontbrekende magic de file-backed schrijfbare PT_LOAD die `ol_rpc_box`
bevat (`image_restore_data`: `p_filesz`-bereik vanaf vaddr `0x228000`; .bss-globalen van de loader
vallen daarbuiten en blijven staan), logt `image data restored` + `magic@<tag>-restored ok/lo/hi`, en
doet dat vanaf `slots` op elk checkpoint en vlak vóór `bridge_run` (met waarschuwing als het dan nog
weg is). Zo start de bridge altijd met een kloppende mailbox en wijst het log het eerste moment aan
waarop de magic verdwijnt (`hud` = tijdens HUD-wacht vóór hooks → botsing met de game; `slots` = na
de eerste ticks → menu-tick; `ok 0` = proces weg).

**Herstel van de repo-basis.** Commit `971703d` ("Voortgang subagents...") had de b307dc6-set
(loader-main.c, shrink-set, types.h, objectdb) teruggezet naar de oude staat; die 12 bestanden zijn
weer op b307dc6 gezet (menu blijft daarmee `03554b8e`).

**Verificatie.** `./build/build.sh`: 0 undefined, blobcheck rc 0 `GELIJK` (blob offset `0x1c320`),
`OK: herbouw komt byte-identiek terug`. Menu `03554b8e5791998d25e04f267c9c8b0c77559e647c91138296805963f889f962`
(2.643.744 B, ongewijzigd); loader `80d77d46c5be486b2bba6495c73fee434cbb2a2794cc80819e8d9abf2e4e8881`
(2.804.440 B).

## Restore-fix 21-12 (magic@prebridge weg, repair-write faalde)

**Bevinding.** `image_restore_data()` (ce71482, `main.c` r.292) schrijft de file-backed PT_LOAD die
`MENU_SYM_ol_rpc_box` bevat (vaddr `0x228000`, `p_filesz` `0x32d58`) uit de lokale, ge-reloceerde
image via `dbg_write_image()` → `dbg_write()` in blokken van `0x10000`; `dbg_write()` controleert
send_cmd, de status vóór de data, send_all en de eindstatus. De enige protect op de image is
`dbg_protect(PID, image, image_size + LIBC_HEAP_SIZE)` (prot 7) vóór de eerste write (r.875); de
returnwaarde werd weggegooid. Nergens in de menu-runtime (`LeonidaMenu/src`), ol_vise_glue of de
loader wordt een imagepagina daarna nog van protect veranderd; de repair deed dus geen protect
vooraf. Weigert de debug-server een write op een read-only pagina, dan geeft `dbg_write_image`
false en blijft de magic 0 (`magic@prebridge-restored ok/lo/hi 1 0 0`).

**Fix.** `image_restore_data()` is nu protect → write → readback: pagina's van het datasegment
opnieuw RWX (`dbg_protect(PID, page, page-aligned len)`), dan `dbg_write_image`, dan `dbg_read`
van `ol_rpc_box` en alleen true bij `OL_RPC_MAGIC`. Foutpaden loggen
`warn: image restore protect failed` / `warn: image restore write failed` /
`warn: image restore segment not found`; `dbg_write_image` logt een geweigerd blok met
`warn: dbg_write chunk failed off/len/total`, en de eerste protect logt `warn: image protect failed`.
Zo wijst het consolelog de stap aan die faalt (protectstatus, write-blok/offset of readback).

**Verificatie.** `./build/build.sh`: menu `03554b8e...` (ongewijzigd), loader
`360916b406ba1848274cd97d8abbe59c1bec499d3396acc170c62136b74e9f3d` (2.804.440 B), blobcheck
rc 0 `GELIJK`; daarna `OK: herbouw komt byte-identiek terug`.

## Protect-fix 21-12 (image restore protect failed)

**Oorzaak.** `image_restore_data()` rondde het datasegment (vaddr `0x228000..0x25ad58`, `p_filesz`
`0x32d58`) af op 4 KiB (`page = at & ~0xfff`, `plen = 0x33000`) en gaf dat in één keer aan
`dbg_protect()` → `CMD_PROC_PROTECT` (`{pid, address, length, prot=7}`). De PS5-pagina is 16 KiB;
de server (`sys_proc_cmd` mprotect) eist een 16 KiB-uitgelijnd adres en lengte. `0x33000` is geen
16 KiB-veelvoud → `CMD_ERROR` → `warn: image restore protect failed`. Alle werkende protects zijn
wél 16 KiB-uitgelijnd: visual pages `0x4000`, ctrl `0x4000`, tramp `0x4000`, image+heap `0x310000`
(16 KiB-veelvoud). De eerste image-protect (r.921) loopt nu via dezelfde helper en logt
`warn: image protect failed` bij weigering; de twee hook-page-protects (`0x2000` op 4 KiB-afronding)
gaan ook via de helper.

**Fix.** `dbg_protect_range(pid, addr, len)` lijnt het bereik naar buiten uit op `PS5_PAGE_SIZE`
(`0x4000`) en stuurt één `CMD_PROC_PROTECT` per 16 KiB-pagina, met `prot 7` (zelfde als de werkende
protects). Een geweigerde pagina logt `warn: dbg_protect page failed off/len/total`
(offset t.o.v. start, `16384`, totaal). Gebruikt in `image_restore_data()` (datasegment), de
image+heap/ctrl/tramp-protects en de site-stub/lock-hook-protects.

**Repo-basis.** Commit `dc27990` ("Voortgang subagents...") had de 5100342-set weer teruggedraaid
(main.c zonder datasegment-herstel, menu-shrink); die set is hersteld en de protect-fix zit bovenop.

**Verificatie.** `./build/build.sh` (met `LEONIDA_ROOT` = bronkopie met fix): menu `03554b8e...`
(2.643.744 B, ongewijzigd), loader `39bef98498ba1c52a63b69940f3d04094661a7de050256cbdb78783a9bdbabfe`
(2.804.480 B), 0 undefined in de menu-ELF, blobcheck rc 0 `GELIJK` (blob offset `0x1c480`), daarna
`OK: herbouw komt byte-identiek terug`.

## Crash-fix 3 (consolemeting 17:51: game gone tijdens probe, 'hooks=0 / g_args=0' zijn post-mortem-nullen)

**Meting (loader 360916b4 + menu 03554b8e).** Na `lock hook geplaatst` / `menu installed` las de probe
`tick frame/hooks/open 226 0 0`, `g_args hi/scriptFrame/s-frame 0 0 226`, `pad/acq slot ok 0 0 0`,
`ppid opcode/site/rel 0 43 0`; `magic@installed` was nog goed, `magic@prebridge ok/lo/hi 1 0 0` niet meer,
`image restore protect failed`, en daarna `bridge: game gone, stopping`. De reads van 0 zijn dus geen
menutoestand maar een dood proces (ps5debug levert `ok 1` met nullen). `pad/acq slot 0 0 0` en ppid-byte 0
(origineel `e8`) bevestigen dat; de game viel milliseconden na het plaatsen van de lock hook om.

**Oorzaak.** De `OL_LOCK_HOOK`-trampoline (main.c, blok `#ifdef OL_LOCK_HOOK`) zet `ff 25` op
`GAME_NATIVE_LOCK` en doet in de trampoline: `inc [tramp+0x100]`; de 14 proloog-bytes (push rbp; mov rbp,rsp;
push r15..r12; push rbx; push rax); `call [tramp+0x40]` (= `script_hook`); `jmp LOCK+14`. Die bewaart alleen
de proloog-pushes. `script_hook` is een volledige C-tick (AVX2) en clobbert rax/rcx/rdx/rsi/rdi/r8-r11 + ymm0-15,
terwijl de beller van `GAME_NATIVE_LOCK` (elke native handler!) zijn argumenten nog in die registers heeft.
De eerstvolgende native call na de patch — en elke native call die `script_hook` zelf via `nat_call` doet —
krijgt kapotte argumenten en valt om. `GAME_NATIVE_LOCK` is de meest uitgevoerde functie van het spel; de
crash kwam daardoor binnen ~ms na `lock hook geplaatst`. `hooks=0`/`g_args=0` waren alleen het gevolg: de
loader las een dode pid. De `script_hook`-poort (`!g_args || g_scriptFrame == g_frame`, hooks.c:235) was niet
de schuld; `g_args` stond bij het leven van het spel gewoon op CTRL_ADDR en `pad_hook` liep (226 frames).

**Fix.** `menu_identify` bewaart nu `g_menu_padtick` (flags & 1). De lock hook wordt overgeslagen als de menu
een pad-tick bron heeft: `lock hook overgeslagen (menu heeft pad-tick)`. Onze menu (flags 0xa81, padtick 1,
divider 10) roept `script_hook` al vanuit `pad_hook` (pad.c:862, `OL_PAD_TICK`), dus de inline haak is
overbodig. De comment bij het blok waarschuwt dat de trampoline zonder save/restore van alle volatile
registers + ymm niet veilig is; wie hem ooit nodig heeft (menu zonder PADTICK) moet eerst een volwaardige
ABI-save trampoline schrijven.

**Diagnose-fixes in de loader.**
- `probe_menu` doet een alive-check (`find_eboot_pid() != PID` -> `probe: game gone, geen meting`), logt de
  read-status (`probe read ok frame/hooks/open 1 1 1`) en checkt na de reeks opnieuw (`probe: game alive na
  meetserie` / `probe: game gone tijdens meetserie`). Zo zijn dode-pid-nullen niet meer als menutoestand te lezen.
- De trefferteller van de code-haak: `probe_menu` las altijd `CTRL_ADDR+0x110` (ppid-stub), maar de lock hook
  telt op `tramp+0x100`. Nu onthoudt `g_tramp_hits_addr` de juiste plek (ppid-stub: CTRL+0x110, lock hook:
  tramp+0x100); zonder code-patch logt de probe `trampoline: geen code-patch (NOPATCH)`. De oude 0 was dus
  geen bewijs dat de trampoline niet liep.

**Verificatie.** `./build/build.sh`: menu `03554b8e...` (2.643.744 B, ongewijzigd), loader
`d9cd99dd81acfb17cfcf1c953658cc60c3dcc0e67d8ffd14344cdce213152ebb` (2.804.560 B), blobcheck rc 0 `GELIJK`
(blob offset `0x1c540`), `OK: herbouw komt byte-identiek terug`. Geen consolecontact: de nieuwe loader is
nog niet op de PS5 gemeten. Verwacht log na fix: `menu build: ... flags 0xa81 (padtick 1, divider 10)`,
`lock hook overgeslagen (menu heeft pad-tick)`, `menu installed: L3 + Square`, `tick frame/hooks/open N M 0`
met M >= N (pad_hook telt), `probe read ok ... 1 1 1`, `g_args hi/... 146 ...` (0x92 = hoge woord van
0x9200000000), `pad/acq slot ok 1 1 0`, en daarna `bridge: start` + `tick ok` van de watchdog.

## 576 KiB heap voor shop.luauc (22-12-2026)

De consolemeting met `shop.luauc` (35.243 B bytecode, uit `tests/scripts/shop.luau`)
gaf `vise arena cur/peak/size 135312 515936 524288` en daarna
`vise log 2 shop.luauc disabled: memory limit`: `lua_newstate` faalde net voor
het einde van de 512 KiB arena. Daarom is `LIBC_HEAP_SIZE` verhoogd naar
576 KiB (`0x90000`): `image_size` `0x2b4000` + `0x90000` = `0x344000`, 64 KiB
boven de eerder werkende `0x334000` en ver onder de mislukte `0x390000`.
Pins: menu `ec598438` (ongewijzigd), loader `81a05d81`.
