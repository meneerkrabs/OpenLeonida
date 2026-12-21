# Luau en VISE op de Mac

Deze boom bevat alleen de offline hostproef. Bouw vanaf de root van OpenLeonida met Apple Clang, CMake, Make en Python 3. De proef gebruikt de meegeleverde Luau-bron en de bestaande mappen LeonidaMenu, sdk-integratie, sdk-deck-plugin, menu-vise-integratie en runtime.

```sh
cd tools/romp/vise-luau
./scripts/run_all_host.sh
build/compiler/luau-compile --binary tests/scripts/host.luau > build/host.luauc
od -An -tu1 -N1 build/host.luauc
```

Compileer elk vertrouwd script apart. De runner controleert vóór uitvoering of de eerste byte 14 is. Dit is alleen een versiecontrole. De losse VM gebruikt 36 objecten en de C-API met longjmp. De VM-test eindigde met nul bijgehouden bytes.

De script-manager laadt uitsluitend voorgecompileerde bytecode (.luauc, eerste byte 14) via `le_load_bytecode_state` (dezelfde loader als `le_load_bytecode`, op de eigen `lua_State` met eigen allocator en sandbox). De provider levert (naam, bytes, lengte); de standaardlimiet is 64 KiB per script en 4 MiB per VM. De hostfixture laadt `tests/scripts/example.luauc` en `fault.luauc`, draait drie ticks (0,125 s), test de groottecap, verkeerde versie, afgekapte en kapotte bytecode en foutisolatie. `vise_compile` bestaat alleen nog in de hostproef (loader/src/compile.cpp) om testbronnen naar bytecode te compileren; de menu-ELF bevat geen compiler. Alle aanroepen verlopen serieel op één thread.

## Resultaten

20 geslaagde testopdrachten, inclusief één verzamelopdracht voor de SDK. De suites met een eigen teller rapporteerden samen 110.424 controles inclusief herhalingen.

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

Er is geen console-integratie. Toegang tot de echte map, framedelta en serialisatie van statische toestand op de console zijn onbeproefd. Er zijn geen freestanding libc, doel-ELF, importtelling, sectievergelijking, loader of blobcontrole geleverd.
