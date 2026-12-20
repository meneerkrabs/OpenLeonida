# VISE en LeonidaMenu, offline integratie

De volledige build levert de baseline en het uitgebreide menu onder `build/ps5/`. De drie oorspronkelijke componenten blijven bytegelijk. De nieuwe glue registreert één script-tick. De VISE-uitbreiding blijft in rust totdat de aanroeper een Entity configureert en expliciet beweging start. De al bestaande menuacties blijven ongewijzigd.

## Gebruik

Vanaf `integration/`. De drie shellscripts werken ook vanaf een andere werkmap.

```sh
./build_host.sh
./build_ps5.sh
make -f Makefile.integration ps5-linkcheck
make -f Makefile.integration mutation
make -f Makefile.integration both
make -f Makefile.integration check
```

- `host` draait vier aparte executables in twee varianten. `ps5-objects` bouwt alleen de zes SDK-objecten. `ps5` bouwt en controleert de volledige ELF en baseline. De twee shellscripts drukken hun succesregel uitsluitend na exit 0 van make af.
- `ps5-linkcheck` gebruikt `runtime.c` en `native_call.c` zonder LTO, de SDK-objecten en `tests/linkcheck.c`. Met `--gc-sections` vallen ongebruikte menufuncties weg. De stub houdt de vijf geheugenfuncties en de VISE-keten bereikbaar. De controle gebruikt `--no-undefined` en voert niets uit op het doel.
- `check` combineert herkomst, generatorproeven, host, snelle link en volledige link. `both` bouwt daarnaast de gepatchte variant zonder define en vergelijkt beide SDK’s. `mutation` draait apart. `clean` verwijdert uitsluitend `build/`. `help` toont de targets.
- `CC` kiest de hostcompiler. `CLANG22` en `LLD22` kiezen de menucompiler en -linker. `LLVM_BIN` wijst naar de LLVM-tools, `LLVM_CONFIG` naar llvm-config voor de SDK-wrapper. `J` kiest het aantal parallelle menucompilaties, standaard 8. `MENU_SRC` vervangt `../menu-orig`. Relatieve omgevingspaden zijn relatief aan deze map. Gebruik `clean` bij een wissel van menucompiler, linker of menuvlaggen.
- `SDK=installed` gebruikt standaard `$HOME/ps5-payload-sdk-install`. `SDK=bronboom ./build_ps5.sh` gebruikt `$HOME/ps5-payload-sdk` en bewaart de tweede ELF als `LeonidaMenu_vise_bronboom.elf`. `PS5_PAYLOAD_SDK` overschrijft de basis voor de gekozen variant. Laat die variabele weg bij `both` om beide standaardpaden te vergelijken.

De generator zoekt `joaat-hash` en `ps5_handler` bij naam. Hij weigert dubbele hashes, ook als het adres ontbreekt, en ongeldige hexwaarden. Lege en nuladressen vallen weg. Een bestaande C-tabel wordt bij iedere gewone build byte voor byte gecontroleerd. Alleen een ontbrekende tabel wordt aangemaakt. Na een bewuste wijziging aan de TSV of de generator kan de tabel expliciet worden vervangen.

```sh
python3 tools/gen_native_table.py --tsv data/native_table.tsv --out src/ol_native_table_data.c
python3 tools/gen_native_table.py --tsv data/native_table.tsv --out src/ol_native_table_data.c --check
```

## Aannames

- Eén runtime en één plugin op de scriptthread. De tabel en callbackcontext blijven geldig tot shutdown. `ol_vise_init` is idempotent. De eerste geslaagde configuratie blijft van kracht. `ol_vise_set_entity(lo, hi, z)` accepteert een nieuwe Entity en vaste Z bij stilstand. Twee nulwoorden schakelen plaatsing uit. De patch stelt geen handle in en roept nergens `deck_plugin_start_motion` aan.
- `script_hook` initialiseert na de bestaande framecontrole en `script_sounds`, vóór `teleport_tick`. De klok volgt de functiepointer uit `hook_world.inc`, omgerekend naar milliseconden. Bij ontbrekende klok of fout blijft de laatst bekende waarde staan. Elke tick bemonstert de klok eenmaal en gebruikt unsigned aftrekking voor omloop. De plugin leest hetzelfde tijdstip. Bij een waargenomen stop wordt op de scriptthread afgesloten. Na shutdown doet een losse `ol_vise_tick` niets.
- De adapter kent standaard alleen `natives`. De plugin vereist ook `script_tick`. De glue meldt beide, installeert de hosthook en laat `is_menu_open` bewust op de gesloten standaardwaarde. De menustatus is informatief. De deny-lijst weigert `0x5CE1AA79C886F927` en `0xAEF704E212175383` vóór lookup of transport.
- De TSV noemt `ENTITY::SET_ENTITY_COORDS_NO_OFFSET`, hash `0x53E25C7ADC65CCAE`, adres `0x6f69ae0`, een kandidaat. De VISE-plaatsingsaanroep geeft vijf slots door, twee volledige Entity-woorden en X, Y, Z als afzonderlijke binary32-waarden in de lage helft. De adapter vult 5–7 met nul. De concrete aanroep in `ship_deck.c:apply_group` verwacht een Vector3. Daarom zet alleen het menutransport dit vijfslotbericht voor die handler om naar `[lo, hi, X | Y<<32, Z, 1, 0, 0, 0]`, conform `fx.h` en `fx.c:fx_xy`. Andere aanroepen gaan ongewijzigd door. De vier retourwoorden zijn transportdata. Een void-native belooft geen betekenisvolle uitkomst.
- De glue gebruikt geen menuheaders. `include/ol_action_native.h` bevat de eigen declaratie. Een C-linker controleert alleen de symboolnaam. Daarom compileert ook een afzonderlijke `-fsyntax-only`-controle de echte definitie met deze declaratie op host en doel.

## Resultaat

De herbouw begon met een lege `build/` op arm64. Apple clang 21.0.0 compileerde alle vier suites met `-Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Werror -ffp-contract=off`. De tweede ronde gebruikte `-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all`. Geen sanitizerdiagnostiek.

| Suite | -O2 | ASan en UBSan |
|---|---:|---:|
| Runtime | OK | OK |
| Adapter | 273/273 | 273/273 |
| Deck, 43 gevallen | 15.655/15.655 | 15.655/15.655 |
| Integratie | 33.868/33.868 | 33.868/33.868 |

De onafhankelijke C-lezer gebruikt `strtoull` voor alle 6.831 TSV-rijen. Alle 6.649 adressen kwamen overeen en voor de overige 182 rijen mislukte de lookup zoals verwacht. De test verifieert de strikt stijgende volgorde, klokomloop, dt, plaatsingen, het handleradres, acht slotwaarden, vier antwoordwoorden, tellers en foutpaden. Het werkelijke `native_call.c` compileerde op arm64 en riep uitsluitend een lokale nephandler aan via een afzonderlijke tabel. De test met de volledige tabel gebruikt uitsluitend een registratiecallback. De generatortests omvatten verschoven kolommen, nuladressen, dubbele hash, ongeldige hex, overloop en behoud van een gewijzigde uitvoer. Ook een gemuteerde bouwkopie onder `build/drift` faalde zonder overschrijven.

| ELF onder `build/ps5/` | Bytes | Delta | menu_entry | Relocaties |
|---|---:|---:|---|---:|
| LeonidaMenu_baseline.elf | 2.449.584 | 0 | 0x4ce50 | 5.478 |
| LeonidaMenu_vise.elf | 2.567.320 | +117.736 | 0x4f800 | 5.495 |
| LeonidaMenu_vise_bronboom.elf | 2.567.320 | +117.736 | 0x4f800 | 5.495 |

Alle drie zijn ELF64 x86-64 DYN. De entry komt overeen met `menu_entry`. `llvm-nm --undefined-only` is leeg. Geen NEEDED of INTERP. Alleen `R_X86_64_RELATIVE` komt voor. Het extra menu bevat 17 meer relocaties. Het volledige menu telt 191 bitcodeobjecten plus zes SDK-objecten. De disassemblage van `script_hook` bevat aanroepen van init, tick en shutdown.

De gepatchte build zonder define en de ongepatchte build hebben dezelfde sectiegroottes en adressen volgens `llvm-size -A`. De tijdstempel in `globals.c` kan de inhoud veranderen. De externe `../menu-orig-ref/LeonidaMenu.elf` is even groot als de eigen baseline maar heeft 582.514 in plaats van 582.402 bytes .text. Bij vergelijking met `llvm-nm -S` verschilde alleen de functiegrootte van `pad_hook`, 9.475 tegenover 9.370 bytes. De oorzaak is achteraf verklaard door een vlagverschil (zie de aanvulling onderaan). Zie `build/ps5/referentie-tekst.txt`. Vier bestaande waarschuwingen per menucompilatie komen uit `ship_deck.c`, twee vergelijkingen van signed en unsigned waarden en twee ongebruikte declaraties. De oorspronkelijke menuvlaggen zijn gehandhaafd.

**Bouwduur met J=8.** De hostrun duurde 17,76 s. De schone PS5-run bouwde beide ELF’s en bereikte na 119,12 s een fout in de extra vergelijking met de eerder aangeleverde ELF. De parser zag het relatieve pad boven de `llvm-size`-tabel aan voor een sectie. Na correctie van alleen de parser slaagde de hercontrole met de bestaande objecten in 6,01 s. De snelle link duurde 4,13 s, de variant zonder define 26,37 s en `both` met de tweede SDK en gecachte menuobjecten 27,75 s. De aanvullende `check` eindigde na 13,41 s op `CHECK OK`. De metingen staan in `build/tijden.txt` en de bijbehorende logs onder `build/`.

Clang Static Analyzer vond een ontbrekende vroege terugkeer bij een onleesbare TSV-kop. Na de correctie waren er geen meldingen voor de glue, integratietest en aanvullende libc. Een herhaling van beide hostrondes vanaf de bovenliggende map eindigde op `HOST INTEGRATION OK`.

**Mutaties.** `MUTATIONS: caught 8/8` in 18,11 s. De onafhankelijke integratietest onderschepte handler +1, twee verwisselde rijen, een overgeslagen eerste lookup, X/Y verwisseld, een transportfout als succes, een lege deny-lijst en een omgedraaide Vector3-verpakking. De achtste variant faalde in de snelle link met `undefined symbol: memmove`. De proeven compileren afzonderlijke kopieën onder `build/mut/<naam>/` en bewaren `result.log`. Een algemene compilatiefout geldt niet als vangst.

## SDK-keuze

`installed` is de standaard. De compiler komt overeen met de menucompiler en de wrapper vindt `target/include` rechtstreeks. De bouwregels herkennen `bin/` en `host/bin/`. Alleen bij ontbrekende `target/include/string.h` krijgt de compiler `-isystem <sdk>/include/freebsd` erbij.

| Object | Extra vlaggen boven de gemeenschappelijke set | installed, clang 22.1.8, bytes | bronboom, clang 23.1.3, bytes | llvm-nm -u, alleen geheugenfuncties |
|---|---|---:|---:|---|
| ps5_vise_host.o | — | 4.648 | 4.632 | memcpy, memset |
| ps5_vise_backend_openleonida.o | — | 5.464 | 5.504 | memcpy |
| deck_plugin.o | — | 19.064 | 19.032 | geen |
| ol_vise_glue.o | — | 8.120 | 8.000 | memset |
| ol_native_table_data.o | — | 107.416 | 107.416 | geen |
| ol_freestanding_libc.o | -ffreestanding -fno-builtin | 1.504 | 1.512 | memcmp |

`cmp` gaf voor alle zes paren 1, ook voor de even grote tabelobjecten. De volledige lijsten met ongedefinieerde namen waren per object gelijk. Zie `build/ps5/sdk-vergelijking.txt`. De sets staan in `obj/` en `obj_bronboom/` onder `build/ps5/`.

Beide SDK’s gebruiken `prospero-clang`, C11, `-O2 -fPIC -ffunction-sections -fdata-sections -ffp-contract=off -fvisibility=hidden -fvisibility-nodllstorageclass=keep` en dezelfde strenge waarschuwingen als de host. Alleen de extra libc gebruikt ook `-ffreestanding -fno-builtin`. Alle zes objecten per set zijn gewone verplaatsbare ELF64 x86-64-objecten zonder LTO. De compilerstempels staan in `build/ps5/audit-*/<object>.comment`.

De menubouw leest de bronlijst, CFLAGS, KEEP en LDFLAGS rechtstreeks uit de gekopieerde Makefile. De integratie voegt `-DOL_VISE_RUNTIME` en includepaden toe. De baseline draait de oorspronkelijke Makefile zonder patch. Beide gebruiken `menu.ld` ongewijzigd, inclusief `-shared -Bsymbolic --no-undefined`, paginagrootte 0x4000, entry `menu_entry` en de volledige `-u`-lijst. Voor de bitcode van clang 22.1.8 gebruik ik LLD 22.1.8. Een afzonderlijke `ld.lld -r`-proef op `menu-obj/hooks.o` met 21.1.8 gaf `Unknown attribute kind (105) (Producer: 'LLVM22.1.8' Reader: 'LLVM 21.1.8')`. Versie 22.1.8 leverde een x86-64 REL-object. Zie `build/llvm-probe/`.

## mem*/nostdlib

Het menu levert `memset`, `memcpy` en `memcmp` in `runtime.c`. De declaratie in `runtime.h` bevat geen inline-body. De SDK-objecten staan buiten LTO en hebben een aanroepbare definitie nodig. De patch bewaart die ene externe `memcpy` met `used, noinline` en houdt `memcmp` met `used` beschikbaar. Zonder define blijft `always_inline` gelden. De header krijgt alleen een conditioneel prototype voor `memcmp`. `src/ol_freestanding_libc.c` levert overlapveilige `memmove` en `bcmp` via `memcmp`. De host linkt uitsluitend tegen de eigen systeem-libc.

Na de volledige link toont `llvm-nm -A -u` op de menubitcode `memset` in hooks.o, `memcmp` in savedloc.o en `memcpy` plus `memset` in teleport.o. De objectinventaris dekt gegenereerde aanroepen tijdens LTO niet volledig. Daarom controleert `tools/audit.py` ook de uiteindelijke ELF. Beide versies bevatten de vijf definities elk precies eenmaal. `llvm-objdump -d` laat geen directe aanroep of sprong naar de eigen functie-ingang zien. `bcmp` springt naar `memcmp`. Zie `build/ps5/audit-*/libc.asm`, `sdk.undefined` en `menu.undefined`.

## Dubbele symbolen

Per SDK vond `llvm-nm -A -g --defined-only` over de 197 objecten 1.985 sterke globale namen en nul dubbelen. Alleen `memset` en `memcpy` blijven globaal in beide uiteindelijke menuvarianten en de baseline. Ook daar nul dubbelen. Geen ontbrekende compiler-rt- of stackprotectorfuncties. De melding `menu_file_channel.o: no symbols` betreft een lege vertaaleenheid. De lijsten staan in `build/ps5/audit-*/objects.defined`, `baseline.defined` en `vise.defined`.

De drie oorspronkelijke tests en de integratietest linken afzonderlijk. Hun `main` en bestandslokale symbolen komen nooit in de menu-ELF. Er is één statische plugin. Een tweede vereist unieke namen voor beide ABI-functies bij compilatie van die plugin én zijn aanroepende code. De vaste namen zijn `vise_plugin_init` en `vise_plugin_shutdown`.

## Wijzigingen t.o.v. de bronstukken

`make -f Makefile.integration provenance` controleert SHA256 en bytes van 19 bestanden. `build/herkomst.sha256` vermeldt ieder bronpad en elke volledige digest. De drie kopieën van de runtime-C en -header zijn onderling gelijk. De zeven VISE-headers zijn per bestand identiek in beide SDK-mappen. Er is één canonieke kopie per bestand. Adapter, deck-plugin, beide .inc-bestanden, runtime, headers, tests en TSV hebben nul inhoudelijke wijzigingen.

| Bestand | SHA256 |
|---|---|
| src/ps5_vise_host.c | `7fecff63a5d3b3ee7cef126bcc91c8b491b3ca55ff4c1c38559706d78a6f4b4f` |
| include/ps5_vise_host.h | `d3793410443168c9e038c25413a894f07c6144d4c0343f2a70c9db944bd311b5` |
| vendor/VISE/sdk/include/vise.h | `8d52d2aeb76ff11b6d528bbde7db51ba9e62ecf1f6231f14567b5a20a15c3494` |
| tests/runtime_test.c | `08b2b5834e9bfd5e44713dc3ad6066243ee9a86bcf6b1a1a4c3321a4a2e2c70b` |
| tests/adapter_test.c | `0e2c6ce74600450f89352900901900af81d13f301330054adf73980451c03095` |
| tests/deck_test.c | `61b942c658a560ce1eb963d2c0da34176c6f2db1f339c7612345211da230d1af` |
| data/native_table.tsv | `f95cfc530486ecb6c22529ee3e2287d547b79af47eb3c6876b0b76bb4f4ef11a` |

`patches/01-vise.patch` wordt met `-p1` alleen toegepast onder `build/menu-src`. De baseline staat in `build/menu-baseline`. De regels stellen beide kopieën opnieuw samen wanneer een bron of kopie is gewijzigd.

| Menubestand | Regels toegevoegd / verwijderd | Reden |
|---|---:|---|
| src/hooks.c | 27 / 0 | Tijdbron, init, tick en stop op de scriptthread |
| src/runtime.c | 9 / 1 | Aanroepbare geheugenfuncties voor gewone ELF-objecten |
| src/runtime.h | 3 / 0 | Prototype voor memcmp onder de define |
| Makefile en menu.ld | 0 / 0 | Hergebruik zonder wijziging |

Nieuw zijn de glue, eigen transportdeclaratie, gegenereerde tabel, aanvullende libc, integratie- en mutatietests, linkstub, generator, controles en bouwbestanden. Alle uitvoer behalve de vereiste gegenereerde C-bron en de rapporten staat onder `build/`.

## Open punten

1. De daadwerkelijk ondersteunde relocaties en maximale beeldgrootte zijn op de console onbekend. De vergelijking controleert alleen verschillen met de baseline.
2. De 6.825 kandidaten en zes labels `console-bewezen` komen uit de TSV. Adressen, versie, Entity-levensduur en de Vector3-indeling zijn niet onafhankelijk in het spel bevestigd.
3. De eerder genoemde 3,3 PADTICK-ticks/s zijn hier niet gemeten en zeggen niets definitiefs over `script_hook`. Met maximaal 5 cm per tick is dat theoretisch 0,165 m/s. Voor 1 m/s zijn minstens 20 regelmatige ticks/s nodig en voor 2 m/s minstens 40. Boven 500 ms tussen stappen stopt de plugin met `DECK_TIME_JUMP`. De verstreken duur loopt ook bij begrenzing door.
4. De klok is geen gegarandeerd monotone tijdbron. Beschikbaarheid, werkelijke tickkosten en de laatste tick bij stoppen zijn onbekend. Zonder laatste script-tick is er geen garantie dat de stopcallback wordt bereikt.
5. De menu-UI levert geen handle of startopdracht. De interne API vereist een bewuste keuze van Entity en hoogte. De gesloten menustatus blijft een aanname.
6. Een geslaagde transportaanroep bewijst geen verplaatsing. De plugin telt plaatsingspogingen en draait bij een transportfout zijn interne positie niet terug.

## Niet getest (geen console)

Uitsluitend lokale compilatie, statische ELF-controle en hostuitvoering met vervangende klok en handlers. Geen consolecontact, netwerk, loader, installatie, spelproces of echte game-native uitgevoerd.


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
