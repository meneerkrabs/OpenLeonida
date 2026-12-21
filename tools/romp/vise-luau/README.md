# Luau en VISE op de Mac

Deze boom bevat alleen de offline hostproef. Bouw vanaf de root van OpenLeonida met Apple Clang, CMake, Make en Python 3. De proef gebruikt de meegeleverde Luau-bron en de bestaande mappen LeonidaMenu, sdk-integratie, sdk-deck-plugin, menu-vise-integratie en runtime.

```sh
cd tools/romp/vise-luau
./scripts/run_all_host.sh
build/compiler/luau-compile --binary tests/scripts/host.luau > build/host.luauc
od -An -tu1 -N1 build/host.luauc
```

Compileer elk vertrouwd script apart. De runner controleert vóór uitvoering of de eerste byte 14 is. Dit is alleen een versiecontrole. De losse VM gebruikt 36 objecten en de C-API met longjmp. De VM-test eindigde met nul bijgehouden bytes.

De script-manager laadt uitsluitend voorgecompileerde bytecode (.luauc, eerste byte 14) via `le_load_bytecode_state` (dezelfde loader als `le_load_bytecode`, op de eigen `lua_State` met eigen allocator en sandbox). De provider levert (naam, bytes, lengte); de standaardlimiet is 64 KiB per script en 4 MiB per VM. De hostfixture laadt `tests/scripts/example.luauc` en `fault.luauc`, draait drie ticks (0,125 s), test de groottecap, verkeerde versie, afgekapte en kapotte bytecode en foutisolatie. `vise_compile` bestaat alleen nog in de hostproef (loader/src/compile.cpp) om testbronnen naar bytecode te compileren; de menu-ELF bevat geen compiler. Alle aanroepen verlopen serieel op één thread. De manager controleert vóór `le_load_bytecode_state` de bytecode-lengte via de protoSize-tabel en weigert afgekapte of onvolledige invoer; de Luau-loader zelf begrenst zijn lezingen niet.

## Resultaten

22 geslaagde testopdrachten, inclusief één verzamelopdracht voor de SDK. De suites met een eigen teller rapporteerden samen 110.424 controles inclusief herhalingen.

| Onderdeel | Per uitvoering |
|---|---:|
| Glue, eenmaal | 18 |
| Adapter | 273 |
| Deck | 20.592 |
| SDK-integratie | 33.868 |
| Bindings en uitbreiding | 43 + 103 + 249 |
| Manager | 324 in 23 gevallen |

De overige tabelrijen na glue draaien normaal en met ASan/UBSan. De Luau-bibliotheken zelf zijn zonder sanitizers gebouwd. Beide varianten vonden 254 namen (251 VISE + 3 hostuitbreidingen). Ook runtime, tabelstubs, generator en rookproeven slaagden. De originele ViceCam mist modules en de Web Swing-template bevat een syntaxfout. Alleen de aangepaste voorbeelden bereiken ticks.

De SDK-controle werkt de TSV-hash in de bouwkopie bij als alle volgende regels identiek zijn. Het origineel blijft ongewijzigd.

## Reproduceerbare herbouw

`build/build.sh` (uitleg: `build/README.md`) bouwt de keten opnieuw uit de repo: de loader-Makefile-delta staat als `build/loader-makefile.patch`, de menu-patch als `menu-link/patches/menu-vise.patch`, en alle `vendor/vise`-objecten (`ps5_vise_host.o`, `ps5_vise_backend_openleonida.o`, `deck_plugin.o`, `lib/luau_embed.o`, `lib/libluau_vm.a`) worden uit de bronnen in deze repo gecompileerd (`tools/romp/sdk-integratie/src`, `tools/romp/sdk-deck-plugin/src`, `luau_embed.cpp`, de 36 VM-bronnen uit `luau/Sources.cmake`), niet meer uit scratch overgenomen. De levende `LeonidaMenu/src/hooks.c` bevat de VISE-tick nog niet; `menu-vise.patch` voegt die alleen in de bouwkopie toe en de levende wijziging hoort pas bij de console-uitrol.

## Menu-ELF, loader en blobcontrole

De keten is offline herbouwd met de 251 VISE-bindings. De menu-ELF (`make -j8 PADTICK=1 TICKDIV=10 VISE=1`, met shim, VM, bindings, glue en script-manager) is 2.906.072 bytes, sha256 `bde43a1977496925f23b3044699c3fa210beb1bf460f1eb7dc8df8e241a16109`, heeft 0 undefined symbolen en 6494 `R_X86_64_RELATIVE`-relocaties; entry `0x933b0` (`menu_entry`). De loader (`make -j8 NOPATCH=1 LOCKHOOK=1`) is 3.066.472 bytes, sha256 `ac7543cd4128f9c176f89a3bd1e8c6de06c261be9b16a8196fb14fbf4b3eceba`; `tools/check_loader_blob.py` geeft rc 0 GELIJK, blob op offset `0x1c100`. Er is geen console-integratie: toegang tot de echte map, framedelta en serialisatie van statische toestand op de console zijn onbeproefd.
