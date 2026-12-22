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

`build/build.sh` (uitleg: `build/README.md`) bouwt de keten opnieuw uit de repo: de loader-Makefile-delta staat als `build/loader-makefile.patch`, de menu-patch als `menu-link/patches/menu-vise.patch`, en alle `vendor/vise`-objecten (`ps5_vise_host.o`, `ps5_vise_backend_openleonida.o`, `deck_plugin.o`, `lib/luau_embed.o`, `lib/libluau_vm.a`) worden uit de bronnen in deze repo gecompileerd (`tools/romp/sdk-integratie/src`, `tools/romp/sdk-deck-plugin/src`, `luau_embed.cpp`, de 36 VM-bronnen uit `luau/Sources.cmake`), niet meer uit scratch overgenomen. `menu-vise.patch` voegt de VISE-tick alleen toe aan `LeonidaMenu/src/hooks.c` in de bouwkopie.

## Menu-ELF, loader en blobcontrole

De [huidige loader](../../../LeonidaLoader/source/main.c#L105-L112) reserveert 576 KiB
achter de menu-image. Zie [BUILD.md](BUILD.md) voor de opeenvolgende metingen en
[de consoleproef](../../../docs/SCRIPT-OUTPUT.md) voor de teller van `example.luauc`.

### Historische offline herbouw (`370ed36`)

De keten is offline herbouwd met de 251 VISE-bindings. De menu-ELF (`make -j8 PADTICK=1 TICKDIV=10 VISE=1`, met shim, VM, bindings, glue en script-manager) is 2.643.744 bytes, sha256 `865b3c6f925d3a872e391b1d8f4030963f4fd7ca58f8f56dc3a61a5c4d7f6763`, heeft 0 undefined symbolen en 6379 `R_X86_64_RELATIVE`-relocaties; entry `0x872b0` (`menu_entry`). De loader (`make -j8 NOPATCH=1 LOCKHOOK=1`) is 2.804.328 bytes, sha256 `4fa7732a8413fee51bea09752987bcf3db1b6ff49ac8b80191d4390323e43a6e`; `tools/check_loader_blob.py` geeft rc 0 GELIJK, blob op offset `0x1c140`. De Luau/libc-heap komt van de loader: 512 KiB (`0x80000`) achter de image in één gewone `dbg_alloc(image_size + heap)` van `0x310000` (image `0x290000`), ctrl apart via `dbg_alloc_hinted` op `0x9200000000`, pointer+grootte in het CTRL-page op `0x180`/`0x188`; niet meer uit een 2 MiB `.bss`-arena. image_size (hoogste PT_LOAD, 16 KiB afgerond) is daardoor 0x290000 (2.686.976 B); zie `BUILD.md`. Deze offline herbouw testte geen toegang tot de echte map, framedelta of serialisatie van statische toestand op de console.