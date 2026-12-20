# Deck-plugin voor VISE

Deze C11-plugin berekent lokaal waar iemand kan lopen, hoe ver een plaat per tick mag bewegen en wanneer een tweede plaat de ondersteuning kan overnemen. De hosttest gebruikt de ongewijzigde VISE-runtime uit de PS5-port. De PS5-build levert een relocatable ELF-object. Er is geen test op een console uitgevoerd.

## Bouwen en testen

Voer in deze map de volgende opdrachten uit. De gegenereerde kaartbestanden staan al klaar.

```sh
./build_host.sh
./build_ps5.sh
```

| Laatste lokale uitvoering | Resultaat |
|---|---|
| Apple clang 21, arm64, `-O2` | 43 testgevallen, 15.655 controles geslaagd |
| `-O1 -g`, ASan, UBSan en `float-cast-overflow` | 43 testgevallen, 15.655 controles geslaagd |
| `prospero-clang`, x86-64 | `build/ps5/deck_plugin.o`, 19.032 bytes, geen ongedefinieerde symbolen |

De volledige uitvoer staat in [host_run.log](build/host_run.log) en [ps5_build.log](build/ps5_build.log). Beide scripts geven fouten door. De hostbuild test de sanitizerondersteuning apart en meldt een eventuele overgeslagen ronde expliciet.

De hostbuild gebruikt standaard `CC=clang`, `PS5_RUNTIME=ref/ps5-runtime` en `VISE_INC=ref/VISE-sdk/include`. De laatste instelling geldt ook voor de PS5-build. Die zoekt uitsluitend `$PS5_PAYLOAD_SDK/host/bin/prospero-clang`, standaard onder `$HOME/ps5-payload-sdk`. Voor `LLVM_CONFIG` is de standaard `/opt/homebrew/opt/llvm@22/bin/llvm-config`, met een terugval op een genummerde `llvm-config-NN` in `PATH`.

Beide builds gebruiken `-ffp-contract=off` om verschillen door samengevoegde zwevendekommabewerkingen te vermijden. De SDK-wrapper stelt de zichtbaarheid van functies standaard opnieuw in. Met `-fvisibility-nodllstorageclass=keep` blijft `-fvisibility=hidden` van kracht. Volgens `llvm-readelf -Ws` hebben alleen `vise_plugin_init` en `vise_plugin_shutdown` standaardzichtbaarheid. Ook verborgen functies kunnen bij `nm` de letter `T` krijgen.

## Testdekking en mutatiecheck

De eerste ronde detecteerde 119 van 187 mutanten. Van de 68 overlevenden wezen er 53 op een gat in de tests. De nieuwe ronde evalueerde alle 187 mutanten, detecteerde er 172 en liet er 15 over. Alle varianten compileerden. De tests brachten geen defect in de productiecode aan het licht.

```sh
python3 mutate.py --deadline 200 --jobs 4 --json build/mut_codex.json
```

De nieuwe tests dekken de volgende gaten in [src/deck_plugin.c](src/deck_plugin.c). Op regels met meerdere mutaties staan de overgebleven varianten apart in de tweede tabel.

| Regels | Nieuw gecontroleerd gedrag |
|---|---|
| 10, 22, 32, 43, 62 | `-FLT_MAX`, maximale rijtelling, gemarkeerde opvulling voorbij de kaart, indexomloop en de eerste onbekende redencode |
| 84, 87, 94, 96 | Precies 64 deelstappen, het eerstvolgende verzoek met 65 deelstappen en een sprong van één cel op beide assen bij grote coördinaten |
| 119 | Ongeldige waarden, tijdsintervallen en een ontbrekende accumulator, behoud van het teken van nul en geldige uitersten van `double` |
| 142, 155–156, 168, 180, 210 | Maximale duur, verlies van precisie per as, ontbrekende argumenten, begrenzing bij 49, 50 en 51 ms op 1 m/s en het gemiddelde vóór de eerste stap |
| 227–231, 238, 248, 252 | Grenswaarden van de configuratie, ongeldige posities, de hoek van de reserveplaat en de hoogtetolerantie, telkens ook net buiten de grens |
| 303–306 | Volledige tekst en lengte van de startmelding in de runtime, inclusief afronding naar 0, 63, 1000 en 2000 mm/s, plus de stopmelding zonder snelheid |
| 315, 317, 349 | Klokfunctie en klokcontext afzonderlijk vervangen, alleen de plaatsingscallback omleiden en de restfractie na een sprong van 4.294.967 seconden |
| 371 | Elk van de drie vereiste callbacks afzonderlijk weglaten. De testhost controleert ook grotere tabellen, nieuwere minorversies, te korte tabellen en een afwijkende majorversie. |

De 15 overlevenden in [het mutatierapport](build/mut_codex.json) zijn als equivalent beoordeeld voor de publieke API bij de gebruikelijke IEEE 754-afronding naar de dichtstbijzijnde waarde.

| Regel | Mutatie | Waarom het resultaat gelijk blijft |
|---|---|---|
| 15 | `<` → `<=` | Alleen het teken van nul verandert. De vergelijkingen behandelen beide nullen gelijk en een nulrichting wordt afgewezen. |
| 39 | `>` → `>=` | Op ±2³² meter valt de verdubbelde coördinaat bij elke mogelijke 32-bits oorsprong buiten de kaart. |
| 39 | `4294967296.0f` → `4294967296.3700f` | Beide constanten ronden in `float` af naar 2³². |
| 42 | `<` → `<=` | Bij nul worden zowel −0,5 als +0,5 bij de conversie naar `int64_t` nul. |
| 43 | `>=` → `>` | De extra doorgelaten index is precies de rij- of bittelling. De tweede controle in `deck_grid_cell_valid` wijst die af vóór het uitlezen. |
| 82 | `<` → `<=` | 2⁵² is al geheel. De extra afronding levert opnieuw 2⁵² op. |
| 86 | `>` → `>=` | Bij 64 leveren beide takken 64 pogingen op. Regel 87 bepaalt de reden afzonderlijk. |
| 94 | `0.5f` → `0.8700f` | Een voorwaartse deelstap van hoogstens 0,19 m kan na afronding hoogstens 0,5 m verschillen of minstens 1 m als de afstand tussen opeenvolgende floats zo groot is. |
| 96 | `0.5f` → `0.8700f` | Ook dwars ligt er geen bereikbare afgeronde sprong tussen 0,5 en 0,87 m. De afstand tussen opeenvolgende floats verdubbelt van 0,5 naar 1 m. |
| 147 | `>` → `>=` | Bij gelijkheid zijn de twee mogelijke schaalfactoren gelijk. Een schaal van nul stopt de berekening. |
| 151 | `<` → `<=` | Het kwadraat van de geschaalde lengte ligt in [1, 2]. Na vijf Newtonstappen verandert een zesde stap de opgeslagen `float`-richting niet. |
| 178 | `>` → `>=` | De extra toekenning vervangt het tijdsinterval door dezelfde positieve waarde. |
| 302 | `<` → `<=` | Alle aanroepen gebruiken vaste teksten van minder dan 48 tekens. De nulterminator stopt de lus eerder. |
| 303 | `>` → `>=` | Alleen een geslaagde start vraagt om snelheid in het log. De snelheid is dan strikt positief. |
| 347 | `>` → `>=` | Bij nul seconden bevat de bestaande restfractie minder dan één milliseconde. De teller en de fractie blijven gelijk. |

Voor regel 151 is aanvullend rond de afrondingsgrenzen van beide richtingscomponenten gezocht. Voor een grenswaarde `m` ligt het bijbehorende lengtekwadraat bij `1/m²` of `1/(1−m²)`. In een venster van 48 stappen in `double` aan weerszijden van die waarden leverden de vijfde en zesde iteratie steeds dezelfde lengte op. Dit is een numerieke controle op de host.

## Bestanden

| Pad | Inhoud |
|---|---|
| [include/deck_plugin.h](include/deck_plugin.h) | C-interface, toestanden en resultaten |
| [src/deck_plugin.c](src/deck_plugin.c) | Kaart, beweging, ondersteuning en VISE-levenscyclus |
| [tools/extract_floor_window.py](tools/extract_floor_window.py) | Generator in Python 3 met alleen de standaardbibliotheek |
| [src/deck_floor_window.inc](src/deck_floor_window.inc) | Gegenereerde bitrijen en venstergrenzen |
| [tests/floor_window_expect.inc](tests/floor_window_expect.inc) | Afzonderlijk uit de Rust-bron berekende verwachtingen |
| [tools/window_ascii.txt](tools/window_ascii.txt) | Kaart met `#` voor beloopbaar en `.` voor geblokkeerd |
| [tests/host_test.c](tests/host_test.c) | Functietests, integratie met de echte runtime en een kleine testhost voor foutinjectie |
| [build_host.sh](build_host.sh), [build_ps5.sh](build_ps5.sh) | Hosttests en cross-compilatie met symboolcontrole |

## Ontwerp en grenzen

De nummers verwijzen naar [het ontwerp](ref/design-out2.md). De functies zijn rechtstreeks aanroepbaar vanuit C. De tick stuurt alleen de zelfstandige beweging aan. De aanroeper kiest de kaart, levert de spelerpositie en verwerkt de plaatbeslissingen.

| Op | Functie | Offline beschikbaar |
|---|---|---|
| 49 | `deck_sample` | Nog niet geïmplementeerd. Speler-, voertuig-, object- en invoermetingen vereisen het spel. De klok kan al apart worden geïnjecteerd. |
| 50 | `deck_probe` | Nog niet geïmplementeerd. Een verticale vloermeting vereist een spelprovider die een treffer, een vrije meetlijn en een onvoltooide meting onderscheidt. |
| 51 | `deck_constrain` | Begrenst een lokale verplaatsing tot het bereikbare deel van de kaart. |
| 52 | `deck_motion_start`, `deck_motion_step`, `deck_motion_set_speed` | Past per tick één tijdgewogen XY-stap toe. |
| 53 | `deck_support_init`, `deck_support_update` | Bereidt de vrije plaat voor, wisselt de rollen of vraagt om stilstand. |

### Loopkaart

Het venster rond de stuurstand beslaat voorwaarts −12 tot +12 m en naar rechts −8 tot +12 m. De 49 rijen van 41 bits bevatten samen 2.009 cellen. Regenereer de drie kaartbestanden met de volgende opdracht.

```sh
python3 tools/extract_floor_window.py --forward-min -12 --forward-max 12 \
  --right-min -8 --right-max 12
```

Elke lokale afstand in meters wordt verdubbeld en afgerond op het dichtstbijzijnde gehele getal, bij gelijke afstand van nul af. Trek daarna `first_row_h` of `right_bit0_h` af. De oorspronkelijke waarden zijn −318 en −32. Voor dit venster zijn ze −24 en −16. Hogere bits liggen verder naar rechts. Het laagste 32-bits woord staat vooraan. Buiten het venster is lopen geblokkeerd. Het venster bevat de ruwe `FLOOR`-bits. De aparte Rust-uitzondering `aisle()`, portalen en hoogteverschillen vallen buiten deze kaart.

De tests vergelijken 233 punten met de oorspronkelijke Rust-rijen. Daarnaast toetsen ze 3.000 reproduceerbare verplaatsingen op kunstmatige kaarten. Een onafhankelijke breedtezoektocht met vier buren bepaalt welke cellen bereikbaar zijn.

Een verzoek bestaat uit maximaal 64 pogingen van hoogstens 0,19 m per as. Elke poging begint bij het laatst geaccepteerde punt. Een diagonale stap vereist een vrij doel en twee vrije tussenpunten. Bij een blokkade krijgt de vrije as met de grootste gevraagde afstand voorrang, bij gelijkstand de voorwaartse as. Schuiven en afkappen geven `LIMITED`. Zonder vrije as stopt de stap met `BLOCKED`.

### Tijd en plaatsing

Een geldige start normaliseert de richting en bewaart de klokstand. De snelheid ligt boven nul en bedraagt maximaal 2 m/s. Een beginpositie waarbij zelfs 5 cm in de gekozen richting volledig verdwijnt door de precisie van `float`, wordt geweigerd. Gebruik lokale coördinaten dicht bij de oorsprong.

De klok levert `uint32_t` milliseconden. Het verschil wordt zonder teken berekend zodat de teller kan omslaan. Bij nul verstreken tijd blijft de toestand gelijk. Boven 500 ms stopt de beweging met `TIME_JUMP`. De laatste stap gebruikt alleen de resterende duur. De maximale afstand is 0,05 m per plaatsing. Overtollige afstand vervalt, ook bij een trage tick. Bij frequentie `f` in Hz geldt dus `v ≤ 0,05 × f` in m/s. `deck_motion_avg_speed` deelt de toegepaste afstand door de verstreken bewegingstijd. `deck_twavg_get` geeft de som van waarde maal tijd gedeeld door de totale tijd.

### Draagplaten

De afstanden zijn absolute verschillen per as ten opzichte van het lokale anker van de actieve plaat. Boven 7,7 m voorwaarts of 3,15 m dwars mag `PREPARE` de reserve op de spelerpositie klaarzetten. Alleen bij `out.place` mag de aanroeper `out.target` plaatsen. De bezette plaat blijft liggen. De simulatie veronderstelt dat deze opdracht lukt. Bij terugkeer binnen de grenzen vervalt de voorbereiding.

Boven 8,5 m voorwaarts of 3,7 m dwars vereist de wissel een voorbereide reserve, een speler binnen de opgegeven halve afmetingen en een passend hoogteverschil. De voorlopige tolerantie `max_dz` is 0,15 m. Bij `HOLD` blijven de platen ongewijzigd en moet de aanroeper de voortstuwing stoppen. `SWAPPED` meldt de rolwisseling voor deze update. De volgende meting gebruikt het nieuwe anker.

## VISE-ABI

- [vise.h](ref/VISE-sdk/include/vise.h) en `Host::check()` uit `vise.hpp` vereisen hier major 1, minor ten minste 10 en `size >= sizeof(vise_host_api_v1)`. De plugin vult zelf de grootte, ABI-versie en blijvend geldige tekstvelden van `vise_plugin_info_v1`.
- De plugin geeft `ctx` door aan `query_capability`, `register_tick`, `unregister_tick` en, indien aanwezig, `log`. De vereiste capability is `script_tick`. Er is één instantie per proces. Gebruik dezelfde scriptthread voor de tick en alle API-aanroepen. Vermijd herintreding vanuit callbacks.
- `deck_plugin_configure` kopieert de callbacks voor of na initialisatie. De aanroeper beheert de levensduur van `clock_user` en `place_user`. Als `clock` of `clock_user` tijdens een beweging verandert, neemt de plugin de nieuwe klokstand als vertrekpunt voor de volgende tick. Zo veroorzaakt het verschil tussen de klokken geen `TIME_JUMP`. Alleen de plaatsingscallback of de bijbehorende context wijzigen laat de verstreken tijd intact. Zonder klok telt de plugin de `double dt_seconds` sinds de vorige tick op, inclusief de fractie van een milliseconde. Negatieve waarden en NaN tellen als nul.
- `deck_plugin_start_motion` start de beweging. `place(user, x, y)` ontvangt de absolute positie per toegepaste stap. Zonder callback blijft de plaatsing een simulatie. `deck_plugin_stats` telt ticks en plaatsingen. Afmelden met de oorspronkelijke host wist ook de configuratie.
- De plugin gebruikt geen `invoke_native`, `invoke_interface`, native-resolutie, beeldinformatie, menu-, UI-, HUD-, toets-, event-, fiber-, hook- of loghistoriefuncties.

## Nog te verifiëren op de console

1. Koppel het object aan de payload en de loader, laad de configuratie en verbind de klok. Ontwerp §2.4 noemt `game_ms` op `0xeb99610` als bronbevinding [B]. Controleer de doelbuild voordat die lezing gebruikt wordt.
2. Lever de spelerpositie, de plaatsingsnatives en de vloerprobe van op 50. Controleer objectidentiteit en bevestig werkelijk contact en succesvolle plaatsing vóór een wissel. Meet de tickfrequentie en kalibreer plaatmaten, beide drempelparen, het hoogteverschil tussen speler en vloer en `max_dz`.
3. De overeenkomst van het PandaMart-frame met dek 14 is **onbevestigd** (§3.4 [O]). De 54 meetpunten uit §3.7 zijn hier niet meegeleverd. Vergelijk de route in meetvolgorde, controleer gangen en wanden en bepaal de transformatie naar wereldcoördinaten.
4. Voertuigvolging en de koppeling van de platen aan de scheepsbeweging staan nog open.
5. PandaMart combineert GPL- en MIT-materiaal. Controleer vóór herdistributie welke licentie geldt voor `shipwalkmap.rs` en de afgeleide vensterdata.
