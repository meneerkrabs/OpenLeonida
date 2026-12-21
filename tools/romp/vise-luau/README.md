# Luau en VISE op de Mac

Deze boom bevat alleen de offline hostproef. Bouw vanaf de root van OpenLeonida met Apple Clang, CMake, Make en Python 3. De proef gebruikt de meegeleverde Luau-bron en de bestaande mappen LeonidaMenu, sdk-integratie, sdk-deck-plugin, menu-vise-integratie en runtime.

```sh
cd tools/romp/vise-luau
./scripts/run_all_host.sh
build/compiler/luau-compile --binary tests/scripts/host.luau > build/host.luauc
od -An -tu1 -N1 build/host.luauc
```

Compileer elk vertrouwd script apart. De runner controleert vóór uitvoering of de eerste byte 14 is. Dit is alleen een versiecontrole. De losse VM gebruikt 36 objecten en de C-API met longjmp. De VM-test eindigde met nul bijgehouden bytes.

De hostfixture simuleert `/data/leonida/scripts/` met een lokaal bestand. Een testdubbel voor `vise_compile` levert de binaire inhoud aan de manager. De fixture bevat geen compiler. De gewone manager gebruikt nog broncode. De test geeft zelf 0,125 seconde per tick door. De eventlog is 1, 2, 1 door de herstart bij reload. Alle aanroepen verlopen serieel op één thread. De standaardlimiet is 4 MiB per VM.

## Resultaten

20 geslaagde testopdrachten, inclusief één verzamelopdracht voor de SDK. De suites met een eigen teller rapporteerden samen 110.424 controles inclusief herhalingen.

| Onderdeel | Per uitvoering |
|---|---:|
| Glue, eenmaal | 18 |
| Adapter | 273 |
| Deck | 20.592 |
| SDK-integratie | 33.868 |
| Bindings en uitbreiding | 43 + 103 |
| Manager | 324 in 23 gevallen |

De overige tabelrijen na glue draaien normaal en met ASan/UBSan. De Luau-bibliotheken zelf zijn zonder sanitizers gebouwd. Beide varianten vonden 81 unieke namen. Ook runtime, tabelstubs, generator en rookproeven slaagden. De originele ViceCam mist modules en de Web Swing-template bevat een syntaxfout. Alleen de aangepaste voorbeelden bereiken ticks.

De SDK-controle werkt de TSV-hash in de bouwkopie bij als alle volgende regels identiek zijn. Het origineel blijft ongewijzigd.

Er is geen console-integratie. Toegang tot de echte map, framedelta en serialisatie van statische toestand op de console zijn onbeproefd. Er zijn geen freestanding libc, doel-ELF, importtelling, sectievergelijking, loader of blobcontrole geleverd.
