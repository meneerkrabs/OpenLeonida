# VISE en LeonidaMenu, offline integratie

De hosttests laten deck en halfhp samen tikken op één ongewijzigde VISE-runtime. De lokale PS5-link levert twee ELF’s onder `build/ps5/`. De menupatch start standaard alleen deck. Er is niets op een console uitgevoerd.

## Twee plugins

### Herkomst en wijzigingen

`make -f Makefile.integration provenance` vergeleek 34 bestanden byte voor byte met de bronnen onder `../../in/`. [build/herkomst.sha256](build/herkomst.sha256) bevat per bestand de SHA-256 en de vergeleken paden.

- De basis is `sdk-integratie`. Runtimebron, header en test komen ook overeen met `ps5-runtime`. Adapter, VISE-headers, native-tabel, geheugenfuncties, `tests/integration_test.c` en `patches/01-vise.patch` bleven gelijk.
- Uit `sdk-deck-plugin-v2` komen `src/deck_floor_window.inc`, `tests/deck_test.c` (daar `tests/host_test.c`) en `tests/dek14_walkmap_expect.inc`. De deckbron en header waren al gelijk. De eigen dek-14-kaart vervangt het PandaMart-venster. `tests/floor_window_expect.inc` is verwijderd. De JSON-meting en beide Python-bestanden onder `deck-map/` dienen voor herkomst en de generatortest. De bouw gebruikt de meegeleverde kaart.
- `src/halfhp_plugin.cpp` is bytegelijk aan `vise-halfhp-ps5/src/plugin.cpp`. Nieuw zijn ook `include/ol_noexcept_compat.h`, `src/ol_freestanding_halfhp.c`, `tests/multi_test.c` en `tests/shim_test.c`.
- Gewijzigd zijn `include/ol_vise_glue.h`, `src/ol_vise_glue.c`, `Makefile.integration`, `tools/menu.mk`, `tools/audit.py`, `tools/provenance.py`, `tests/linkcheck.c`, `tests/mutation_check.sh`, `tests/mutations.py`, deze README en `out.md`.

### Registratie en volgorde

`ol_vise_plugins` is de constante tabel met naam, init en shutdown. In volgorde staan daarin `OL_PLUGIN_DECK` (deck-plugin, 0.1.0-ps5) en `OL_PLUGIN_HALFHP` (vise-halfhp, 1.0.0-ps5). De twee ingangen krijgen dezelfde host-API. Bij een initfout sluit de glue de gestarte plugins in omgekeerde volgorde af, leegt de staat en geeft de fout terug. `ol_vise_shutdown()` volgt dezelfde afbouw en kan herhaald worden.

De klok is verplicht. De maskers van `ol_vise_config_t` gebruiken `1u << id`. De selectie is `((1u << OL_PLUGIN_DECK) | plugin_enable) & ~plugin_disable`. Uitschakelen wint bij overlap. Met alleen `.clock` is deck aan en halfhp uit. Beide uit is geldig.

| API op de scriptthread, tussen ticks | Gedrag |
|---|---|
| `ol_vise_plugin_set(id, on)` | Schakelt één plugin. Dezelfde stand opnieuw instellen geeft `VISE_OK`. Ongeldig ID geeft `VISE_ERR_INVALID_ARG`, zonder host volgt `VISE_ERR_UNAVAILABLE`. |
| `ol_vise_plugin_active(id)` | Geeft 1 voor een actieve plugin, anders 0. |
| `ol_vise_plugin_info(id)` | Geleende metadata tot stop of herstart. Inactief of onbekend geeft `NULL`. |

De runtime kiest het eerste vrije slot en tikt op slotnummer. Als halfhp al draait wanneer deck wordt aangezet, stopt de glue halfhp, start deck en registreert halfhp opnieuw. Bij ruimtegebrek maakt zij de deckstart ongedaan en herstelt halfhp. Een wisseling van halfhp laat deck, zijn teller en de lopende beweging ongemoeid. De glue stelt na iedere deckstart de klok en plaatsingscallback opnieuw in. Entity en Z blijven bij de glue tot de hele host wordt afgesloten.

### Symbolen en bouw

Alleen de C++20-vertaling krijgt `-Dvise_plugin_init=vise_halfhp_init` en `-Dvise_plugin_shutdown=vise_halfhp_shutdown`. Beide halfhp-prototypes dragen `VISE_PLUGIN_EXPORT`. De oorspronkelijke `VERSION`-regel in `menu.ld` exporteert uitsluitend `memset` en `memcpy`. Daarom maakt `tools/menu.mk` voor de snelle en volledige integratielink `build/ps5/obj/menu-vise.ld` met vier extra namen. De baseline gebruikt de oorspronkelijke bronkopie, Makefile en linkerregels.

| Symbool | Object | Zichtbaarheid in object | Rol |
|---|---|---|---|
| `vise_plugin_init` | deck_plugin.o | GLOBAL DEFAULT | Deck registreren |
| `vise_plugin_shutdown` | deck_plugin.o | GLOBAL DEFAULT | Deck afmelden |
| `vise_halfhp_init` | halfhp_plugin.o | GLOBAL DEFAULT | Halfhp registreren |
| `vise_halfhp_shutdown` | halfhp_plugin.o | GLOBAL DEFAULT | Halfhp afmelden |
| `ol_vise_plugins` | ol_vise_glue.o | GLOBAL HIDDEN | Registratietabel |
| `getenv`, `strtof` | ol_freestanding_halfhp.o | GLOBAL HIDDEN | Ratio-invoer |
| `snprintf` | ol_freestanding_halfhp.o | GLOBAL HIDDEN | Logregels |
| `lround`, `lroundf` | ol_freestanding_halfhp.o | GLOBAL HIDDEN | Afronding |
| `memmove`, `bcmp` | ol_freestanding_libc.o | GLOBAL HIDDEN | Geheugenfuncties |

**Volledige exportlijst van de uitgebreide ELF** omvat `memcpy`, `memset`, `vise_plugin_init`, `vise_plugin_shutdown`, `vise_halfhp_init` en `vise_halfhp_shutdown`. Alle vier ABI-functies staan precies eenmaal in de objectset, een keer in `.symtab` en een keer in `.dynsym`, als `GLOBAL FUNC DEFAULT`.

| SDK-object | Ongedefinieerde namen vóór de link |
|---|---|
| deck_plugin.o | geen |
| halfhp_plugin.o | getenv, lround, lroundf, snprintf, strtof |
| ol_freestanding_halfhp.o | geen |
| ol_freestanding_libc.o | memcmp |
| ol_native_table_data.o | geen |
| ol_vise_glue.o | deck_plugin_configure, deck_plugin_stats, memset, ol_action_native, ol_native_table, ps5_ol_backend_base, ps5_ol_backend_init, ps5_ol_backend_install_host_hooks, ps5_ol_backend_stats, ps5_ol_table_lookup, ps5_vise_host_init, ps5_vise_host_run_ticks, vise_halfhp_init, vise_halfhp_shutdown, vise_plugin_init, vise_plugin_shutdown |
| ps5_vise_backend_openleonida.o | memcpy |
| ps5_vise_host.o | memcpy, memset |

Het [symboolrapport](build/ps5/symbolen-twee-plugins.txt) bevat de globale definities en imports per object, de ABI-adressen, groottes en eindcontroles. De acht SDK-objecten zijn ELF64 x86-64 REL. Voor de 191 menuobjecten in LLVM-bitcode staat de IR-zichtbaarheid vermeld. Een machinecodegrootte per definitie bestaat pas na LTO, dat functies ook kan samenvoegen of verwijderen. De audit vond nul dubbele sterke namen.

### C++ en de beperkte libc

De geïnstalleerde SDK gebruikt `prospero-clang++` met `-nostdinc++` en de headers uit `/opt/homebrew/opt/llvm@22/include/c++/v1`. LLVM en LLD waren 22.1.8, `_LIBCPP_VERSION` was 220108. De ongewijzigde configuratie faalde in `__configuration/availability.h`. Make genereert met sed een lokale `__config_site` met `_LIBCPP_HAS_VENDOR_AVAILABILITY_ANNOTATIONS 0`. Die kwam byte voor byte overeen met `../hints/libcxx-cfg/__config_site`. Versie en beide configuratiehashes staan in [version.txt](build/ps5/libcxx-cfg/version.txt).

De proef met exceptions gaf 13.840 bytes en vier extra imports (`std::terminate()`, `__cxa_begin_catch`, `__cxa_end_catch` en `__gxx_personality_v0`). De eigenlijke PS5-vertaling gaf 8.840 bytes, zonder die imports of `.init_array`, `.ctors` en `.fini_array`. Host en doel gebruiken `-fno-exceptions -fno-rtti -fno-threadsafe-statics`. Alleen voor halfhp vervangt de vooraf ingelezen header `try` door `if (true)` en `catch(...)` door `else`. De afvangblokken zijn daarmee onbereikbaar.

Beide PS5-shims gebruiken `-ffreestanding -fno-builtin`. De gewone hosttests gebruiken de systeem-libc. Alleen de differentiële test linkt een kopie met namen `ol_shim_*` naast de systeemfuncties.

- `getenv` retourneert altijd `NULL`. De payload heeft geen procesomgeving.
- `strtof` leest ASCII-witruimte, een optioneel teken, decimale cijfers, punt en een eventuele exponent met teken. Zonder cijfers blijft de eindpointer bij het begin. Een onvolledige exponent blijft ongelezen. Hex, inf, nan, locale en errno vallen buiten de subset. De omzetting gebruikt maximaal 17 significante cijfers en een double-tussenwaarde. Exacte afronding bij lastige grensgevallen of extreem lange invoer is niet gegarandeerd.
- `snprintf` kent `%d`, decimale precisie en `%%`. `%.0d` met nul blijft leeg. De returnwaarde telt ook afgekapte tekens, zonder de afsluitende nul. Bij positieve capaciteit wordt afgesloten met NUL. Ongeldige conversies geven −1 zonder te schrijven.
- `lround` en `lroundf` ronden halve waarden van nul af. NaN, oneindig en waarden buiten het 64-bits long-bereik geven `LONG_MIN`.

### Halfhp-natives

De C-test leest deze rijen apart uit `data/native_table.tsv`, controleert naam en verificatiestatus en vergelijkt de adressen met de gegenereerde tabel. Het neptransport gebruikt een eigen gesorteerde tabel.

| Hash | Naam | ps5_handler | Verificatie |
|---|---|---|---|
| `0x158C3F087DC97878` | `ENTITY::GET_ENTITY_HEALTH` | `0x6f5d3f0` | kandidaat |
| `0x18AFB44582A4E077` | `ENTITY::IS_ENTITY_DEAD` | `0x6f5b5b0` | kandidaat |
| `0x2DFE46C8D8A0DAA1` | `PLAYER::GET_PLAYER_PED` | `0x707c270` | kandidaat |
| `0x742054EA53D89812` | `ENTITY::SET_ENTITY_HEALTH` | `0x6f5e690` | kandidaat |
| `0x92E8F3C3EA28A89F` | `ENTITY::GET_ENTITY_MAX_HEALTH` | `0x6f62670` | kandidaat |
| `0xD1F0E9882BD42914` | `ENTITY::DOES_ENTITY_EXIST` | `0x6f5d230` | kandidaat |

### Laatste volledige controle

[make check](build/final-check.log) eindigde op `CHECK OK`, inclusief `PS5 LINKCHECK OK`. De hostbouw gebruikt `-Wall -Wextra -Wpedantic -Werror`. De tweede variant gebruikt `-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all`. Er was geen sanitizerdiagnostiek.

| Suite | -O2 | ASan en UBSan |
|---|---:|---:|
| Runtime | OK | OK |
| Adapter | 273/273 | 273/273 |
| Deck v2, 44 gevallen | 20.583/20.583 | 20.583/20.583 |
| Integratie | 33.868/33.868 | 33.868/33.868 |
| Multi | 7.338/7.338 | 7.338/7.338 |
| Shim | 68/68 | 68/68 |

De ongewijzigde runtimetest meldt alleen `RUNTIME TESTS OK`. De TSV-test las 6.831 rijen, met 6.649 adressen en 182 overgeslagen rijen. De tabelgenerator gaf `GENERATOR OK`. De negen dek-14-generatortests slaagden in een bouwkopie.

De nepklok loopt in stappen van 50 ms via `ol_vise_tick` en `ps5_vise_host_run_ticks`. Het log bevat ticknummer en hash. Bij beide plugins aan ging per tick de plaatsing vooraf aan `GET_PLAYER_PED` en verlaagde halfhp de gezondheid van 180 naar 100 bij een maximum van 200. De hosttest zet ook ratio 0,25 en controleert de grens 50. De test dekt de maskers, wisselingen tijdens beweging, herregistratie, Entity/Z, omgekeerde afbouw, herinit en rollback met alle 16 slots bezet. Alleen deze test gebruikt `OL_VISE_TEST` voor het vullen van slots en het afbouwlog. Op een kale host registreert halfhp als eerste, tikt als eerste en kan afmelden terwijl deck doortikt.

[Mutatiecontrole](build/mutation.log) gaf `MUTATIONS: caught 12/12`. De vier nieuwe varianten draaiden de volgorde om, negeerden het uitschakelmasker, koppelden halfhp aan de deck-shutdown of sloegen `unregister_tick` over. Elk leverde `MULTI FAIL` en een lagere score. Bij de oorspronkelijke acht telt alleen de memmove-proef een specifieke linkfout mee. De afzonderlijke logs staan in `build/mut/<naam>/result.log`.

### ELF-groottes

| Bestand in build/ps5 | Bytes | .text | .data | .bss | menu_entry | Relocaties |
|---|---:|---:|---:|---:|---|---:|
| LeonidaMenu_baseline.elf | 2.449.584 | 582.402 | 79.336 | 462.044 | 0x4ce50 | 5.478 |
| LeonidaMenu_vise.elf | 2.584.592 | 599.154 | 79.352 | 463.324 | 0x510b0 | 5.501 |

De uitgebreide ELF is 135.008 bytes groter dan de baseline, met 16.752 bytes extra `.text` en 23 extra relocaties. Tegenover de opgegeven eerdere ELF van 2.567.320 bytes met 592.834 bytes `.text` zijn de verschillen +17.272 en +6.320 bytes. De eerdere ELF is hier niet herbouwd.

De link gaf rc 0. Beide ELF’s zijn ELF64 x86-64 DYN met entry `menu_entry`, nul ongedefinieerde symbolen, geen NEEDED of INTERP en uitsluitend `R_X86_64_RELATIVE`. De audit weigerde ook een proef met opgegeven linkstatus 1. De originele menubouw gaf vier waarschuwingen in `ship_deck.c`.

### Niet getest (geen console)

Alleen offline compilatie, lokale hosttests, linken en statische inspectie. Geen consolecontact, netwerk, SSH, loader, installatie, spelproces of echte native. Alleen `SDK=installed` met de standaardmenuvlaggen is hier gecontroleerd.

### Open punten

- Halfhp staat standaard uit. Alle zes natives zijn aanwezig, alle zes zijn kandidaat. Adressen, aanroepconventie, retourwaarden en het echte transport zijn onbevestigd. De PS5-ratio blijft 0,5 zolang `getenv` geen omgeving heeft.
- Een herstart van halfhp bij inschakelen van deck leest de ratio opnieuw en wist de laatst gelogde maximumwaarde. Bij meer plugins moet de volgordelogica worden uitgebreid.
- De shim is een gedeeltelijke libc. De try/catch-macro biedt geen exceptionafhandeling. Hercontroleer de macro, de versiegebonden Homebrew-configuratie en de imports bij bron- of compilerwijzigingen.
- Tickkosten, ticksnelheid, de laatste tick bij stoppen en het gedrag van de klok op de console zijn onbekend. Hetzelfde geldt voor de aanvaardbare ELF-grootte en relocaties. Een plaatsingspoging bewijst geen verplaatsing in het spel.

## Gebruik

Uitgevoerd vanuit `integratie2/` met `MENU_SRC=../menu-orig` als standaardpad en `$HOME/ps5-payload-sdk-install` als SDK.

```sh
J=10 ./build_ps5.sh
J=10 make -f Makefile.integration check
make -f Makefile.integration mutation
```

`host` draait de zes suites in beide varianten. `ps5-linkcheck` linkt met `--gc-sections --no-undefined` en controleert de vier exports. `ps5` bouwt en controleert het volledige menu en de baseline. `provenance` vergelijkt de invoer. `deck-map-test` bouwt de oorspronkelijke mappenstructuur onder `build/deck-map/` voor de kaarttests. `CC` en `CXX` kiezen de hostcompilers. De doelbouw gebruikt `LLVM_BIN`, `LLVM_CONFIG`, `CLANG22` en `LLD22`.

## Aannames

- Eén runtime en maximaal twee plugins op de scriptthread. De tabel en callbackcontext blijven geldig tot shutdown. `ol_vise_init` is idempotent. De eerste geslaagde configuratie blijft van kracht. `ol_vise_set_entity(lo, hi, z)` accepteert een nieuwe Entity en vaste Z bij stilstand. Twee nulwoorden schakelen plaatsing uit. De patch stelt geen handle in en roept nergens `deck_plugin_start_motion` aan.
- `script_hook` initialiseert na de bestaande framecontrole en `script_sounds`, vóór `teleport_tick`. De klok volgt de functiepointer uit `hook_world.inc`, omgerekend naar milliseconden. Bij ontbrekende klok of fout blijft de laatst bekende waarde staan. Elke tick bemonstert de klok eenmaal en gebruikt unsigned aftrekking voor omloop. Deck leest hetzelfde tijdstip. Bij een waargenomen stop wordt op de scriptthread afgesloten. Na shutdown doet een losse `ol_vise_tick` niets.
- De adapter kent standaard alleen `natives`. Elke plugin vereist ook `script_tick`. De glue meldt beide, installeert de hosthook en laat `is_menu_open` bewust op de gesloten standaardwaarde. De menustatus is informatief. De deny-lijst weigert `0x5CE1AA79C886F927` en `0xAEF704E212175383` vóór lookup of transport.
- De TSV noemt `ENTITY::SET_ENTITY_COORDS_NO_OFFSET`, hash `0x53E25C7ADC65CCAE`, adres `0x6f69ae0`, een kandidaat. De VISE-plaatsingsaanroep geeft vijf slots door, twee volledige Entity-woorden en X, Y, Z als afzonderlijke binary32-waarden in de lage helft. De adapter vult 5–7 met nul. De concrete aanroep in `ship_deck.c:apply_group` verwacht een Vector3. Daarom zet alleen het menutransport dit vijfslotbericht voor die handler om naar `[lo, hi, X | Y<<32, Z, 1, 0, 0, 0]`, conform `fx.h` en `fx.c:fx_xy`. Andere aanroepen gaan ongewijzigd door. De vier retourwoorden zijn transportdata. Een void-native belooft geen betekenisvolle uitkomst.
- De glue gebruikt geen menuheaders. `include/ol_action_native.h` bevat de eigen declaratie. Een C-linker controleert alleen de symboolnaam. Daarom compileert ook een afzonderlijke `-fsyntax-only`-controle de echte definitie met deze declaratie op host en doel.

## Historische context

De volgende aanvulling is ongewijzigd overgenomen en betreft de eerdere integratie met één plugin. De daar genoemde metingen en externe paden horen bij die eerdere controle.

## Aanvulling na onafhankelijke controle (parent)

Achteraf toegevoegd door de opdrachtgever na een eigen controle buiten de Codex-sandbox. De rest van dit bestand is de uitvoer van de Codex-run; alleen de zin 'De oorzaak is onbewezen' (sectie Resultaat) is vervangen door een verwijzing naar deze aanvulling.

**Productievlaggen.** `./build_ps5.sh` zonder variabelen bouwt het menu met de standaardvlaggen (`ol_build_flags` = 0x480). De referentie-ELF in `../menu-orig-ref/` is gebouwd met `PADTICK=1 TICKDIV=10` (0xa81: bit 0 = PAD_TICK, bit 7 = SCENE_LOAD overgeslagen, bits 8..23 = tickdeler 10). Het verschil van 112 bytes `.text` (`pad_hook` 9.475 tegen 9.370 bytes) is daarmee verklaard: het is een vlagverschil, geen onverklaarde afwijking. De variabelen lopen via `tools/menu.mk` door naar de originele Makefile:

```sh
PADTICK=1 TICKDIV=10 ./build_ps5.sh     # productievlaggen, zelfde recept als de referentie-ELF
```

| Variant | `ol_build_flags` | `.text` baseline | `.text` vise | delta | bestandsgrootte baseline / vise |
|---|---|---:|---:|---:|---|
| standaard (geen variabelen) | 0x480 | 582.402 | 592.834 | +10.432 | 2.449.584 / 2.567.320 |
| `PADTICK=1` (deler 4) | 0x481 | 582.498 | 592.930 | +10.432 | 2.449.584 / 2.567.320 |
| `PADTICK=1 TICKDIV=10` | 0xa81 | 582.514 | 592.946 | +10.432 | 2.449.584 / 2.567.320 |

De productie-baseline is even groot als de referentie-ELF en verschilt in 7 bytes, allemaal binnen `ol_build_stamp` (de buildstempel). De gecontroleerde productie-ELF's staan in `../artifacts-prod/` (`prod_PADTICK1_TICKDIV10_baseline.elf`, `prod_PADTICK1_TICKDIV10_vise.elf`). Alle varianten: alleen `R_X86_64_RELATIVE`, geen ongedefinieerde symbolen, en `script_hook` roept `ol_vise_init`, `ol_vise_tick` en `ol_vise_shutdown` aan. De bestandsgrootte is in alle varianten gelijk door de 0x4000-uitlijning van de segmenten; vergelijk dus `llvm-size -A`.

**Onafhankelijke herbouw** (schone kopie, `cwd=/`, script `../verificatie/verify.py`): `build_host.sh` eindigde op `HOST INTEGRATION OK` na 27 s (`INTEGRATION CHECKS: 33868/33868`, adapter 273 checks, 43 unieke deck-gevallen, elk in -O2 en ASan/UBSan), `tests/mutation_check.sh` op `MUTATIONS: caught 8/8` na 22 s, `build_ps5.sh` op `PS5 LINK OK` na 62 s (`SDK=bronboom` 14 s met gecachte menuobjecten), 0 dubbele sterke symbolen over 197 objecten. Het volledige rapport staat in `../verificatie/verify_summary.txt`.
