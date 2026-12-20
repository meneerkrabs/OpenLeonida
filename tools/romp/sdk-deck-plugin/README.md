# Deck-plugin voor VISE

Deze C11-plugin berekent lokaal waar iemand kan lopen, hoe ver een plaat per tick mag bewegen en wanneer een tweede plaat de ondersteuning kan overnemen. De plugin bemonstert klok, speler en roster, vraagt vloerhoogte op en kan objecten plaatsen via VISE. De hosttests gebruiken nepfuncties voor alle spelgegevens en plaatsingen, ook bij de ongewijzigde VISE-runtime uit de PS5-port. De PS5-build levert een relocatable ELF-object. Er is geen test op een console uitgevoerd.

## Bouwen en testen

Voer in deze map de volgende opdrachten uit. De gegenereerde kaartbestanden staan al klaar.

```sh
./build_host.sh
./build_ps5.sh
```

| Laatste lokale uitvoering | Resultaat |
|---|---|
| Apple clang 21, arm64, `-O2` | 73 testgevallen, 20.937 controles geslaagd |
| `-O1 -g`, ASan, UBSan en `float-cast-overflow` | 73 testgevallen, 20.937 controles geslaagd |
| `prospero-clang`, x86-64 | `build/ps5/deck_plugin.o`, 26.176 bytes |
| Globaal met standaardzichtbaarheid | `vise_plugin_init`, `vise_plugin_shutdown` |
| Ongedefinieerde symbolen | 0 |

De volledige uitvoer staat in [host_run.log](build/host_run.log) en [ps5_build.log](build/ps5_build.log). Beide scripts geven fouten door. De hostbuild test de sanitizerondersteuning apart en meldt een eventuele overgeslagen ronde expliciet.

De hostbuild gebruikt standaard `CC=clang`, `PS5_RUNTIME=ref/ps5-runtime` en `VISE_INC=ref/VISE-sdk/include`. De laatste instelling geldt ook voor de PS5-build. Die zoekt uitsluitend `$PS5_PAYLOAD_SDK/host/bin/prospero-clang`, standaard onder `$HOME/ps5-payload-sdk`. Voor `LLVM_CONFIG` is de standaard `/opt/homebrew/opt/llvm@22/bin/llvm-config`, met een terugval op een genummerde `llvm-config-NN` in `PATH`.

Beide builds gebruiken `-ffp-contract=off` om verschillen door samengevoegde zwevendekommabewerkingen te vermijden. De SDK-wrapper stelt de zichtbaarheid van functies standaard opnieuw in. Met `-fvisibility-nodllstorageclass=keep` blijft `-fvisibility=hidden` van kracht. Volgens `llvm-readelf -Ws` hebben alleen `vise_plugin_init` en `vise_plugin_shutdown` standaardzichtbaarheid. Bij ontbreken van `llvm-readelf` naast `LLVM_CONFIG` combineert het script `nm -g` met de zichtbaarheidsdirectieven uit de assembleruitvoer van dezelfde compiler. Ook verborgen functies kunnen bij `nm` de letter `T` krijgen. De PS5-build gebruikt `-ffreestanding` en weigert elke ongedefinieerde naam, inclusief `memcpy`, `memset` en `memmove`.

De 44 bestaande gevallen blijven onderdeel van beide rondes. De 29 nieuwe gevallen toetsen onder meer bronuitval, afkapping, de grens voor plaatwissels en de acht argumenten bij elke plaatsing. De echte runtime voert drie bewegingsstappen uit met een registrerende testbackend. De verwachte XY-bitpatronen staan onafhankelijk van de omzetfunctie in de test.

## Testdekking en mutatiecheck

De onderstaande mutatiecijfers en regelnummers zijn verouderd. Ze dateren van vóór de overstap naar dek 14. Deze mutatieronde is voor de nieuwe API niet herhaald.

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
| [src/deck_plugin.c](src/deck_plugin.c) | Kaart, metingen, beweging, plaatsing, ondersteuning en VISE-levenscyclus |
| [data/dek14-twee-zijgangen-195.json](data/dek14-twee-zijgangen-195.json) | Eigen meting van dek 14 uit OpenLeonida-sessie 195 |
| [tools/gen_dek14_walkmap.py](tools/gen_dek14_walkmap.py) | Generator met exacte rekenkunde, alleen de standaardbibliotheek van Python 3.9 |
| [src/deck_floor_window.inc](src/deck_floor_window.inc) | Gegenereerde bitrijen en venstergrenzen voor de plugin |
| [tests/dek14_walkmap_expect.inc](tests/dek14_walkmap_expect.inc) | Wereldpunten, deurposities, parameters en aantallen voor de onafhankelijke C-controle |
| [tools/dek14_walkmap_ascii.txt](tools/dek14_walkmap_ascii.txt) | Kaart met lokale en wereldcoördinaten, noord boven, `#` beloopbaar en `.` geblokkeerd |
| [tools/test_gen_dek14_walkmap.py](tools/test_gen_dek14_walkmap.py) | Zelftests van de generator |
| [legacy-pandamart/](legacy-pandamart/) | Uitgeschakelde oude generator en gearchiveerde kaartbestanden, uitgesloten van build en tests |
| [tests/host_test.c](tests/host_test.c) | Functietests, integratie met de echte runtime en een kleine testhost voor foutinjectie |
| [build_host.sh](build_host.sh), [build_ps5.sh](build_ps5.sh) | Hosttests en cross-compilatie met symboolcontrole |

## Ontwerp en grenzen

De nummers verwijzen naar [het ontwerp](ref/design-out2.md). De functies zijn rechtstreeks aanroepbaar vanuit C. De tick stuurt alleen de zelfstandige beweging aan. De aanroeper kiest de kaart, levert de spelerpositie en verwerkt de plaatbeslissingen.

| Op | Functie | Offline beschikbaar |
|---|---|---|
| 49 | `deck_sample` | Meet klok, speler en roster via injecteerbare callbacks. |
| 50 | `deck_probe` | Vraagt via een callback één verticale vloermeting op. |
| 51 | `deck_constrain` | Begrenst een lokale verplaatsing tot het bereikbare deel van de kaart. |
| 52 | `deck_motion_start`, `deck_motion_step`, `deck_motion_set_speed` | Past per tick één tijdgewogen XY-stap toe. |
| 53 | `deck_support_init`, `deck_support_update` | Bereidt de vrije plaat voor, wisselt de rollen of vraagt om stilstand. |
| — | `deck_place_make_slots`, `deck_place`, `deck_place_callback` | Bouwt acht slots en test plaatsing met een nagebootste VISE-aanroep. |

### Meting van klok, speler en roster (49)

`deck_plugin_configure_providers` kopieert de drie optionele callbacks `player`, `roster` en `probe` met hun gedeelde `user`-pointer. Dit kan vóór of na init. De aanroeper houdt de context geldig. Een ontbrekend veld schakelt die bron uit. Met `NULL` vervallen alle drie. De klok blijft de bestaande `deck_plugin_configure`-klok, zodat beweging en meting dezelfde tijdbron delen.

`deck_sample(items, capacity)` leest elke beschikbare bron eenmaal in de volgorde klok, speler, roster. Laat de callbacks gegevens van dezelfde menutick leveren. De functie beweegt niets. `valid` combineert de bits `DECK_SAMPLE_CLOCK` (1), `DECK_SAMPLE_PLAYER` (2) en `DECK_SAMPLE_ROSTER` (4). De eerste afwijking in die volgorde bepaalt `reason`. `deck_sample_reason_name` geeft de tekst. Andere bronnen kunnen geldig blijven. Ongeldige resultaatvelden blijven nul.

- `tick` is de ruwe `uint32_t` in ms. Nul en omslag zijn geldig. Een `deck_clock_fn` heeft geen aparte foutwaarde. Zonder callback geldt bij een geladen host de opgebouwde ticktijd, anders `NO_CLOCK`. `ticks` en `dt_seconds` geven het aantal hostticks en het laatste positieve eindige hostinterval in seconden (anders nul).
- De spelerprovider retourneert 1 bij een geldige wereldpositie in meters. Elke andere waarde of een ontbrekende of niet-eindige component geeft `PLAYER_ERROR`. Zonder provider volgt `NO_PLAYER`. De lokale `fwd` en `right` volgen de omzetting hieronder en kunnen direct naar `deck_grid_valid`.
- De aanroeper reserveert `capacity` items. `NULL` mag alleen bij capaciteit nul. Een ongeldige buffer of overlopende buffergrootte geeft vooraf `BAD_INPUT`. De rosterprovider retourneert 1, meldt `total` en schrijft `written = min(capacity, total)` volledige items met een geldige Entity en eindige XYZ. Alleen de eerste `count` items zijn bruikbaar. Bij afkapping blijft het rosterbit staan en is `truncated = 1`, ook als een eerdere fout de reden `TRUNCATED` verdringt. Een lege lijst is geldig. Een inconsistente telling, overlopende omvang, ongeldig item of mislukte callback geeft `ROSTER_ERROR` en nul bruikbare items. Een ontbrekende callback geeft `NO_ROSTER`.

Afwijkingen van §2.4 en §2.5 hangen samen met de lokale C-interface. Eén functieaanroep vervangt de losse aanvragen met volgnummer, scratchvenster en numerieke transportcodes. Het roster komt als lijst. De bewegingsdiagnose geeft `active`, `motion_reason` en `remaining` in seconden omdat de tickfrequentie varieert. Padwoord, voertuigregistratie en directe spelmetingen zijn offline niet beschikbaar. De plugin leest geen speladres. De menuklok kan later de waarde van `game_ms` aanleveren.

### Verticale vloerprobe (50)

`deck_probe(x, y, top, bottom, expected_z)` gebruikt eindige wereldcoördinaten in meters. De lijn loopt omlaag met `top > bottom`. De gekozen bovengrens is 100 m inclusief (`DECK_PROBE_MAX_LENGTH`). §2.5 specificeert geen maximum. Een ongeldige aanvraag geeft `BAD_INPUT` vóór de callback. Een ontbrekende callback geeft `NO_PROVIDER`.

De provider geeft `DECK_LINE_HIT`, `DECK_LINE_CLEAR`, `DECK_LINE_PENDING` of `DECK_LINE_ERROR`. Alleen bij `HIT` zijn `z` en `dz = z - expected_z` geldig. De treffer moet eindig zijn en binnen het gesloten hoogtevenster liggen. Geef de absolute `z` aan `deck_support_update` wanneer `expected_z` de hoogte van de reserveplaat is. Die functie toetst zelf het absolute verschil aan `max_dz` (standaard 0,15 m).

`CLEAR` betekent een voltooide vrije meetlijn. Bij `PENDING` herhaalt de aanroeper de meting in een latere tick. Dit bewaart de onvoltooide status afzonderlijk van de foutcode uit §2.5. Een providerfout, onbekende status of ongeldige treffer geeft `ERROR`. Buiten `HIT` zijn beide hoogtes nul. De provider beheert de meettoestand en eventueel te negeren entiteiten. Waterhoogte en diepte vallen buiten de vloerprobe.

### Loopkaart

De kaart volgt de twee zijgangen van dek 14 uit onze eigen OpenLeonida-meting van sessie 195. De 54 punten op z = 37,79 m vormen inclusief de terugweg een route van circa 32,7 m. Alleen opeenvolgende punten in meetvolgorde zijn verbonden. Een herhaald punt telt als één positie. Zo verbindt de generator geen gangen op grond van hun onderlinge nabijheid.

#### Coördinaten en cellen

We nemen de wereldassen op het meetmoment als uitgangspunt. Voorwaarts is +Y en rechts is +X (aangenomen koers 0°). De oorsprong (252,5 m, −265,0 m) is het halve-meterpunt dat het dichtst bij het midden van de meetgrenzen (252,27 m, −264,84 m) ligt.

1. Bereken in `double` de lokale afstanden `forward = Y - (-265.0)` en `right = X - 252.5`. Geef ze als `float` door aan de API.
2. Verdubbel elke afstand en rond af op het dichtstbijzijnde gehele getal. Op een grens, een oneven veelvoud van 0,25 m, rondt de API van nul af. Zo wordt −0,25 m index −1 en +0,25 m index +1.
3. Trek voor de rij `first_row_h = -24` af en voor het bit `right_bit0_h = -20`. De celmiddens lopen per 0,5 m van −12 tot +12 m voorwaarts (49 rijen) en van −10 tot +10 m naar rechts (41 bits). Per rij staat het laagste van de twee 32-bits woorden vooraan. Hogere bits liggen verder naar rechts. De opvulbits zijn nul.

#### Bereik en beweging

Een cel is beloopbaar als de kleinste euclidische afstand tussen de **gesloten** celrechthoek en de gemeten route hoogstens τ = 0,20 m is. Dat geeft **108 van 2.009 cellen**. Zonder marge (τ = 0) raakt de route 71 cellen. Alle overige ruimte en alles buiten het venster is bewust geblokkeerd.

`deck_constrain` doet per verzoek maximaal 64 pogingen van hoogstens 0,19 m per as. Een diagonale stap vereist een vrij doel en twee vrije tussenpunten, één per as. Bij het volgen van een gemeten lijnstuk liggen die tussenpunten hoogstens 0,19 m van de lijn. De marge van 0,20 m maakt die stappen mogelijk. **τ is een geometrische tolerantie.** De werkelijke gangbreedte is niet gemeten. Bij een blokkade krijgt de vrije as met de grootste gevraagde afstand voorrang, bij gelijkstand de voorwaartse as. Schuiven en afkappen geven `LIMITED`. Zonder vrije as stopt de stap met `BLOCKED`.

De kaart bevat geen positie van de stuurstand, andere dekken, trappen of liften. Er is geen trap aangetoond. De kaart beschrijft één niveau zonder hoogte-informatie. De drie gesloten deuren markeren alleen eindpunten van gelopen trajecten. Er is geen deurstatus en de kaart geeft geen doorgang naar ongemeten ruimte achter de deuren. De koers van het schip is niet aangetoond. Of dek 14 met het schip meebeweegt, is onbekend. De kaart corrigeert niet voor scheepsbeweging.

#### Opnieuw genereren en controleren

Voer deze opdrachten uit in de projectmap. De eerste schrijft de drie afgeleide bestanden. De tweede vergelijkt ze byte voor byte zonder te schrijven. Met `--tolerance-m` is de marge instelbaar.

```sh
python3 tools/gen_dek14_walkmap.py
python3 tools/gen_dek14_walkmap.py --check
PYTHONDONTWRITEBYTECODE=1 /usr/bin/python3 tools/test_gen_dek14_walkmap.py
```

De hosttests controleren alle 54 punten en acht tussenpunten per lijnstuk. Ze spelen de route per segment en aaneengesloten af en testen dwarsbewegingen en de drie deurgrenzen. Een onafhankelijke afstandsberekening in C controleert alle 2.009 cellen. Eén cel valt binnen de afrondingsmarge van 10⁻⁶ m en wordt apart in gehele centimeters gecontroleerd. Bij (voorwaarts −7 m, rechts −4 m) ligt de eerste deur 16 cm naast en 12 cm onder de celhoek, precies 20 cm ervandaan. De cel telt dus mee. Daarnaast toetsen de tests 3.000 reproduceerbare verplaatsingen op kunstmatige kaarten met een onafhankelijke breedtezoektocht met vier buren.

#### Licentie en verspreiding

De loopkaart is uitsluitend afgeleid van onze eigen meting uit OpenLeonida-sessie 195. De build, generator en tests gebruiken geen PandaMart-data. `legacy-pandamart/` bevat het oude afgeleide materiaal en valt buiten de build en tests. `ref/pandamart/` blijft uitsluitend als ontwerpreferentie in de bronboom. **Sluit beide mappen uit van elke herdistributie.** PandaMart combineert GPL- en MIT-materiaal. Controleer de licenties voordat dit materiaal ooit apart wordt verspreid.

### Tijd en plaatsing

Een geldige start normaliseert de richting en bewaart de klokstand. De snelheid ligt boven nul en bedraagt maximaal 2 m/s. Een beginpositie waarbij zelfs 5 cm in de gekozen richting volledig verdwijnt door de precisie van `float`, wordt geweigerd. Gebruik bij simulaties bij voorkeur coördinaten dicht bij de oorsprong. De plaatsingscallback verwacht absolute wereldcoördinaten.

De klok levert `uint32_t` milliseconden. Het verschil wordt zonder teken berekend zodat de teller kan omslaan. Bij nul verstreken tijd blijft de toestand gelijk. Boven 500 ms stopt de beweging met `TIME_JUMP`. De laatste stap gebruikt alleen de resterende duur. De maximale afstand is 0,05 m per plaatsing. Overtollige afstand vervalt, ook bij een trage tick. Bij frequentie `f` in Hz geldt dus `v ≤ 0,05 × f` in m/s. `deck_motion_avg_speed` deelt de toegepaste afstand door de verstreken bewegingstijd. `deck_twavg_get` geeft de som van waarde maal tijd gedeeld door de totale tijd.

### Objectplaatsing

`deck_place_make_slots(entity, x, y, z, slots)` werkt zonder host en verandert geen tellers. De functie weigert een ontbrekende uitvoerbuffer, een Entity met twee nulwoorden en NaN of oneindig op elke as. Bij een fout blijft de buffer ongemoeid. X, Y en Z zijn de IEEE 754-binary32-bitpatronen van de wereldpositie in meters.

| Slot (64 bit) | Inhoud |
|---|---|
| 0 | Volledige `entity.lo` |
| 1 | Volledige `entity.hi` |
| 2 | X in bits 0–31, Y in bits 32–63 |
| 3 | Z in bits 0–31, hoge helft nul |
| 4 | 1 |
| 5–7 | Elk 0 |

`deck_place` gebruikt uitsluitend `ENTITY::SET_ENTITY_COORDS_NO_OFFSET`. De tabel vermeldt JOAAT-hash `0x53E25C7ADC65CCAE` (`DECK_PLACE_HASH`) en PS5-handler `0x6f69ae0` (`DECK_PLACE_HANDLER`) als **kandidaat**. Alleen de hash gaat naar de host. Het adres staat in de header voor documentatie en testcontrole.

Gebruik bij `deck_plugin_configure` de functie `deck_place_callback` als `place` en een blijvend geldige `deck_place_target_t` als `place_user`. Deze bevat de Entity en een vaste wereldhoogte `z`. De aanroeper kan die hoogte vooraf uit een geldige probe halen. Elke toegepaste XY-stap leidt tot één poging, zonder automatische herhaling of terugdraaien van de beweging. De aanroeper bewaakt de identiteit en levensduur van het object.

`deck_place_reason_name` benoemt het resultaat. `deck_place_stats()` telt alle pogingen (`calls`), VISE-successen (`succeeded`) en fouten per reden (`errors[reden]`). De laatste aanroepstatus `last_status` begint op `VISE_ERR_UNAVAILABLE`. Lokale afwijzingen behouden de laatste status van `invoke_native`. Geslaagde init en shutdown wissen de tellers. De void-callback meldt fouten via deze statistiek. Een geslaagd transport bewijst nog geen verplaatsing.

### Draagplaten

De afstanden zijn absolute verschillen per as ten opzichte van het lokale anker van de actieve plaat. Boven 7,7 m voorwaarts of 3,15 m dwars mag `PREPARE` de reserve op de spelerpositie klaarzetten. Alleen bij `out.place` mag de aanroeper `out.target` plaatsen. De bezette plaat blijft liggen. De simulatie veronderstelt dat deze opdracht lukt. Bij terugkeer binnen de grenzen vervalt de voorbereiding.

Boven 8,5 m voorwaarts of 3,7 m dwars vereist de wissel een voorbereide reserve, een speler binnen de opgegeven halve afmetingen en een passend hoogteverschil. De voorlopige tolerantie `max_dz` is 0,15 m. Bij `HOLD` blijven de platen ongewijzigd en moet de aanroeper de voortstuwing stoppen. `SWAPPED` meldt de rolwisseling voor deze update. De volgende meting gebruikt het nieuwe anker.

## VISE-ABI

- [vise.h](ref/VISE-sdk/include/vise.h) en `Host::check()` uit `vise.hpp` vereisen hier major 1, minor ten minste 10 en `size >= sizeof(vise_host_api_v1)`. De plugin vult zelf de grootte, ABI-versie en blijvend geldige tekstvelden van `vise_plugin_info_v1`.
- De plugin geeft `ctx` door aan `query_capability`, `register_tick`, `unregister_tick` en, indien aanwezig, `log`. De vereiste capability is `script_tick`. Er is één instantie per proces. Gebruik dezelfde scriptthread voor de tick en alle API-aanroepen. Vermijd herintreding vanuit callbacks.
- `deck_plugin_configure` kopieert de callbacks voor of na initialisatie. De aanroeper beheert de levensduur van `clock_user` en `place_user`. Als `clock` of `clock_user` tijdens een beweging verandert, neemt de plugin de nieuwe klokstand als vertrekpunt voor de volgende tick. Zo veroorzaakt het verschil tussen de klokken geen `TIME_JUMP`. Alleen de plaatsingscallback of de bijbehorende context wijzigen laat de verstreken tijd intact. Zonder klok telt de plugin de `double dt_seconds` sinds de vorige tick op, inclusief de fractie van een milliseconde. Negatieve waarden en NaN tellen als nul.
- `deck_plugin_start_motion` start de beweging. `place(user, x, y)` ontvangt de absolute positie per toegepaste stap. Zonder callback blijft de plaatsing een simulatie. `deck_plugin_stats` telt ticks en plaatsingen. Afmelden met de oorspronkelijke host wist ook de configuratie.
- Bij init vraagt de plugin via `query_capability(host->ctx, ...)` ook naar `natives` (7 bytes). De uitkomst geldt tot shutdown. Alleen `VISE_OK` met aanwezigheid 1 staat plaatsing toe. Een negatieve of mislukte query geeft bij plaatsing `NO_CAPABILITY`, een ontbrekende functiepointer `NO_INVOKE`. De tick kan in beide gevallen gewoon starten. De hosttabel en `ctx` blijven geldig tot shutdown. Buiten die levensduur geeft plaatsing `NO_HOST`.
- Alleen `deck_place` gebruikt synchroon op de actieve scriptthread `host->invoke_native(host->ctx, DECK_PLACE_HASH, &call)`. Het type `vise_native_ctx_v1` bestaat sinds ABI 1.1 en heeft geen eigen versieveld. `size = sizeof(vise_native_ctx_v1)` (304 bytes), `arg_count = 8`, `flags = 0`, `return_count = 0`. De overige 24 van de 32 argumentwoorden en alle vier retourwoorden beginnen op nul. De host schrijft 0–4 retourwoorden. De adapter levert er bij succes vier. Deze void-native kent daaraan geen betekenis toe. Een andere status dan `VISE_OK` geeft `NATIVE_ERROR`.
- In de ongewijzigde integratie meldt `ol_vise_glue.c` zowel `script_tick` als `natives`. De glue installeert zelf nog haar vijfslotcallback. De runtime geeft de context aan de backend door. Die kopieert `arg_count` slots, vult de rest met nul en stuurt de oorspronkelijke telling mee. Alleen bij `count == 5` én een overeenkomende handler uit de hashlookup verpakt `send_slots` de drie losse floats volgens `ship_deck.c:apply_group` en `fx.c:fx_xy`. De acht slots van de plugin gaan ongewijzigd door naar `ol_action_native`. Een eigen `cfg.send` krijgt de slots al vóór deze omzetting. Een afzonderlijke offline proef met de originele glue, backend en een nep-`ol_action_native` leverde voor beide routes dezelfde acht woorden op.

## Bekende consoleobservaties

Deze eerder gemelde waarnemingen zijn bij deze offline build niet opnieuw getest.

- Handler `0x6f69ae0` verplaatste ook bij directe aanroep geen ped. Gebruik de plaatsingsroute alleen voor objecten en platen. `FREEZE_ENTITY_POSITION` houdt een bevroren Entity op haar plaats bij het schrijven van coördinaten.
- De raycasts `0x5CE1AA79C886F927` en `0xAEF704E212175383` via `native_call` lieten het spel crashen. Ze schrijven via uitvoerpointers en horen in de menutick. De plugin vraagt alleen de callback om een meting.
- Ook `0xA3DF0FC3F6E71CA9` (`_SET_ENTITY_COORDS_AND_HEADING_NO_OFFSET`) en `TASK_GO_TO_COORD_ANY_MEANS` veroorzaakten crashes bij een zelf afgeleide slotindeling. De plugin gebruikt geen van deze routes.

## Nog te verifiëren op de console

1. Koppel het object aan de payload en de loader, laad de configuratie en verbind de klok. Ontwerp §2.4 noemt `game_ms` op `0xeb99610` als bronbevinding [B]. Controleer de doelbuild voordat die lezing gebruikt wordt.
2. Controleer of de geladen adapter `natives` werkelijk meldt en de acht slots zonder dubbele omzetting doorgeeft. Bevestig verplaatsing van een onbevroren OBJECT-entity door de positie terug te meten.
3. Bepaal welke menutick-callback de speler, het roster en de vloerprobe voedt. Controleer objectidentiteit en bevestig werkelijk contact en succesvolle plaatsing vóór een wissel. Meet de tickfrequentie en kalibreer plaatmaten, beide drempelparen, het hoogteverschil tussen speler en vloer en `max_dz`.
4. Loop de 54 punten van sessie 195 in meetvolgorde na en controleer de aanname voorwaarts = +Y en rechts = +X, de oorsprong, de grenzen van de gangen en de drie deurposities. Meet de gangbreedtes afzonderlijk.
5. Voertuigvolging en de koppeling van de platen aan de scheepsbeweging staan nog open.
6. Controleer bij verschillende koersen en posities of dek 14 met het schip meebeweegt. Bepaal zo nodig de omzetting van de actuele wereldpositie naar het assenstelsel van sessie 195.
