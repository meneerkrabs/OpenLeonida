# Native-tabel: stand van zaken

Stand: 22-12-2026. **174 → 13 open naamkeuzes** sinds [PR #22](https://github.com/meneerkrabs/Vicewave/pull/22) (`031ff3a`). Van de 174 zijn er vier spellingvarianten en 157 beslissingen op bronprioriteit. Slechts drie weergavenamen veranderen. Alle 205 betwiste hashes blijven kandidaat. Geen consolecontact. [B] = bestand of bestaande consolewaarneming, [A] = afleiding, [O] = open.

## Voor en na

| Onderdeel | PR #22 | Nu |
|---|---:|---:|
| `label`: spelling of overeenstemming | 31 | 35 |
| `priority`: bronkeuze zonder overeenstemming | 0 | 157 |
| `open`: inhoudelijk geen doorslag | 174 | 13 |
| `hash_name_conflict` met expliciete beslissing en reden | 205 van 205 | 205 van 205 |
| `name_multi_hash` / `name_multi_handler` | 17 / 16 | 17 / 16 |
| Ruwe conflictregels | 238 | 238 |
| Unieke 64-bit hashes | 6.831 | 6.831 |
| Met PS5-handler uit `tools/game/native_handlers.tsv` | 6.649 | 6.649 (97,34%) |
| Zonder PS5-handler, wel een naam | 182 | 182 |
| Echte naam / placeholder | 6.829 / 2 | 6.829 / 2 |
| Console-bewezen / kandidaat | 6 / 6.825 | 6 / 6.825 |
| Tegenstrijdige hash-adreskoppelingen | 0 | 0 |

[B] Van de 6.643 kandidaten met handler hebben er twee alleen een placeholder: `0x3F800000FFFFFFFF` en `0xAAAAAAAAAAAAAAAB`. Ook die rijen zijn behouden. Het veld `joaat-hash` is de oorspronkelijke native-hash, niet een joaat van de naam. Koppel uitsluitend op de hash; `vise_rva` is een Xbox-RVA, geen PS5-adres.

## PandaMart v7: vier hashes zonder PS5-handler

**Alle vier ID's staan in de tabel. Geen van de vier heeft een aangetoonde PS5-alias.** [B] Vergelijk de volledige 64 bits in de [samengevoegde tabel](../tools/romp/sdk-native-table/data/native_table.tsv) met kolom twee van de [handlerlijst](../tools/game/native_handlers.tsv). Per ID: één rij, `gta6-json+vise`, `kandidaat`, leeg `ps5_handler`, nul treffers in de handlerlijst. Zoeken op de losse naam, inclusief conflictlabels, levert geen tweede hash op. Ook de lokale gta6.gg-kopie in SQLite heeft per naam alleen die hash en geen adres. Dit zijn vier van de [zes ontbrekende koppelingen](PANDAMART-V7-BEHAVIOUR-PORT.md#binding-index), geen vier ontbrekende namen.

De vendorkopieën in `sdk-integratie` en `sdk-plugin2` geven in [vise_natives.hpp:2086–2089](../tools/romp/sdk-integratie/vendor/VISE/sdk/include/vise_natives.hpp#L2086-L2089) dezelfde vier `MISC`-constanten. Ze bevestigen de ID's, niet de adressen. De `vise_rva` in de tabel hoort bij Xbox en is niet overdraagbaar.

| Naam en hash | Controle op alternatieven [B] en conclusie [A] |
|---|---|
| `GET_FRAME_COUNT` · [`0x030EFF3E882056A7`](../tools/romp/sdk-native-table/data/native_table.tsv#L71) | `_GET_TARGET_FRAME_RATE` (`0x0BB20F74B5A25613`) heeft een handler, maar een beoogde frequentie is geen framenummer. Geen vervanger voor ontdubbeling per frame. |
| `GET_FRAME_TIME` · [`0xEB31C3C7A18DFDD6`](../tools/romp/sdk-native-table/data/native_table.tsv#L6269) | `GET_SYSTEM_TIME_STEP` (`0x51C501E3C0CE8D01`) en `GET_SCRIPT_TIME_WITHIN_FRAME_IN_MICROSECONDS` (`0x3A7999839CDE6897`) missen zelf een handler. Geen bewezen tijdstap van een spelframe. |
| `GET_GAME_TIMER` · [`0x582C0998B0981713`](../tools/romp/sdk-native-table/data/native_table.tsv#L2345) | [TSV-regel 3280](../tools/game/native_handlers.tsv#L3280) noemt `0x7F4740FDD1FC90FB` (`0x6fc63f0`) `_GET_GAME_TIMER_SECONDS`, maar beide externe bronnen noemen dit `GET_REAL_WORLD_TIME`. `_GET_GAME_TIMER_NON_SCALED_CLIPPED` (`0xDEFC528DB7C473AB`) heeft geen handler. Geen bewijs voor dezelfde tijdseenheid, pauzes of tijdschaal. |
| `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` · [`0x9CE61954D5D63565`](../tools/romp/sdk-native-table/data/native_table.tsv#L4144) | [World::get_ground_z](../tools/romp/sdk-integratie/vendor/VISE/sdk/include/vise_game.hpp#L3024-L3065) gebruikt dezelfde hash, vier cellen en een optioneel 16-byte-uitgelijnd normaalresultaat. `_GET_GROUND_Z_AND_MATERIAL_FOR_3D_COORD` (`0x004F7197441A49C1`) heeft geen handler. [GAME_GROUND_PROBE](../LeonidaMenu/src/offsets.h#L145) wijst naar [een waterprobe](../tools/romp/sdk-native-table/data/native_table.tsv#L6007), niet naar een bewezen vloer met normaal. |

[O] Geen handler ingevuld, geen aanroep gedaan. Houd deze vier afhankelijkheden geblokkeerd; de [WP5-vergelijking](PANDAMART-WP5.md) maakt onderscheid tussen een LOS-treffer en een vloer.

## Kruiscontrole gta6.gg

[B] `gta6_natives.json` **is** de gta6.gg-extractie (`20261129-0653901f-r2`), geen vierde bron. Het VISE-profiel `natives.1.0.2.1.json` bevat namen met namespace voor Xbox 1.0.2.1.[1][2] Alle 6.798 gta6.gg-hashes staan al in VISE én in de tabel. Daarvan hebben 6.618 een PS5-handler (97,35%) en 180 niet. De overige 33 tabelhashes komen niet voor in gta6.gg.

| Vergelijking op dezelfde hash | Beide benoemd | Zelfde kale naam | Andere kale naam |
|---|---:|---:|---:|
| gta6.gg tegenover VISE | 1.809 | 1.643 | 166 |
| gta6.gg tegenover de gekozen tabelnaam | 1.809 | 1.646 | 163 |
| gta6.gg tegenover de handler-TSV | 81 | 63 | 18 |
| VISE tegenover de handler-TSV | 111 | 71 | 40 |

De 4.989 lege gta6.gg-namen tellen niet als tegenspraak. Tussen gta6.gg en VISE komen bij de 1.809 namen in 52 namespaces 1.803 namespaces overeen en verschillen er zes: vier keer `INVENTORY` tegenover `ITEMDATABASE`, één keer `PLAYER` tegenover `LAW` en één keer `ENTITY` tegenover `PED`. Alle zes verschillen óók van naam. Ze staan dus niet nogmaals onder `hash_namespace_conflict`. Tegenover de gekozen tabel zijn het nu 1.804 gelijke namespaces en vijf verschillen. Dit meet de naamkeuze, geen betere brondekking.

Van de 1.809 namen hebben er 1.791 een PS5-handler. Daarvan vullen 1.710 een TSV-placeholder in, maar die hashes hadden al een VISE-naam. Ten opzichte van VISE + TSV zijn er dus **0 extra hashes, 0 extra benoemde hashes en 0 extra PS5-handlers**. De overige 18 namen zonder handler zijn geen aanwijzing voor een adres. Zie het [gegenereerde rapport](../tools/romp/sdk-native-table/data/native_table_report.md) en de [JSON-tellingen](../tools/romp/sdk-native-table/data/native_table_report.json).

## Beslisregel voor de 205 hashes

[A] Koppel uitsluitend op hash. Negeer lege namen en hex-placeholders. Neem altijd een **volledige bronnaam inclusief namespace**, nooit een zelf samengestelde variant. De standaardvolgorde is VISE, gta6.gg, TSV. VISE vermeldt canonieke rage.tools-namen voor één GTA VI-build. De TSV is leidend voor PS5-adressen, maar 40 van zijn 111 labels wijken op dezelfde hash af van VISE. De VISE-RVA bevestigt geen naam. Bestaand consolebewijs is een harde controle: wijkt hash, handler of naam af, dan faalt de bouw. Geen van de zes bewijzen valt onder de 205 conflicten.

1. **Verschillende bekende namespaces gaan vóór spelling.** Gebruik de contextregel hieronder. Bij onvoldoende context blijft de keuze `open`.
2. **Spelling en overeenstemming.** Vergelijk kale namen zonder hoofdletterverschil. Verwijder hoogstens één voorloopunderscore. Bij twee verschillende externe namen in dezelfde namespace mag daarna één letterlijk herhaalde `NAMESPACE_` vooraan weg, bijvoorbeeld `_DATABINDING_READ_DATA_BOOL` naast `_READ_DATA_BOOL`. Verwijder geen interne underscores of suffixen. Tegen een afwijkende TSV-naam geldt externe overeenstemming alleen met twee bekende gelijke namespaces en gelijke namen na de eerste stap.
3. **Alleen TSV tegenover VISE.** Kies het buildprofiel. Zoek het kale TSV-label ook op andere hashes, zonder spellingcorrecties. Bij acht labels noemen beide externe bronnen dezelfde andere hash, bij twee alleen VISE. Voorbeeld: `HAS_MODEL_LOADED` hoort volgens beide bij `0x622A2E49ED7C4747`, niet bij `0x8D3BF9249A7145EE`. Voor die laatste hash blijft `STREAMING::_REQUEST_MODEL_ASYNC` de kandidaat. Bij 24 van de 25 ontbreekt de gta6.gg-naam, bij één de hele rij.
4. **Twee inhoudelijk verschillende externe namen in dezelfde namespace.** Bij een wederzijdse verwisseling van de genormaliseerde namen op twee hashes is er geen winnaar. Anders krijgt het buildprofiel voorrang boven vergelijking met `RDR3`, handmatige herkomst of een onbekende basis. Dat is een keuze voor de naam, geen bevestiging van het gedrag. Een onbekende nieuwe basis krijgt geen automatische voorrang.
5. **`game code` is geen bewijs voor een naam.** Zo hebben ook 3.589 naamloze gta6.gg-rijen deze basis. De [23 afzonderlijke beoordelingen](../tools/romp/sdk-native-table/inputs/game_code_reviews.tsv) binnen één namespace toetsen of een expliciet argument, uitvoerpointer of terugkeertype één label beter beschrijft. Bij twee benamingen voor hetzelfde concept behoudt VISE voorrang. Verschillende effecten die de signatuur niet onderscheidt, tegengestelde polariteit of strijdige retourgegevens blijven open. De drie overige `game code`-verschillen tussen de externe bronnen vallen al onder stap 1.

| Status | Reden in `conflicts.tsv` | Aantal |
|---|---|---:|
| `label` | `leading_underscore` / `external_agreement` / `namespace_prefix` | 18 / 13 / 4 |
| `priority` | `tsv_alias_in_both` / `tsv_alias_in_vise` / `vise_over_tsv` | 8 / 2 / 15 |
| `priority` | `vise_over_rdr3` / `vise_over_hand` / `vise_over_unattributed` | 95 / 2 / 17 |
| `priority` | `vise_profile` / `vise_signature` / `json_signature` | 7 / 5 / 2 |
| `priority` | `vise_namespace_context` / `json_namespace_context` | 3 / 1 |
| `open` | `ambiguous_effect` / `ambiguous_polarity` / `return_mismatch` | 6 / 2 / 1 |
| `open` | `swapped_alias` / `namespace_boundary` | 2 / 2 |

### Namespacecontext en drie gewijzigde namen

[A] Sorteer de 1.625 PS5-handlers waarvoor de **volledige** externe namen letterlijk gelijk zijn op adres. Neem het dichtstbijzijnde anker onder en boven het betwiste adres. Alleen als beide binnen `0x800` bytes liggen en dezelfde betwiste namespace aanwijzen, kies je de bron met die namespace. `ns_context` bewaart beide hashes, namespaces en afstanden in bytes. Als controle is elk anker zelf één keer weggelaten: de regel gaf 1.076 keer een keuze, waarvan 1.066 overeenkwamen met de weggelaten namespace. Dit is een aanwijzing voor groepering in deze build, geen garantie of methode om adressen toe te wijzen. Drie gevallen blijven zo bij `ITEMDATABASE`; één gaat naar `ENTITY`.

| Hash | Nieuwe gta6.gg-naam | Doorslag |
|---|---|---|
| `0xD043456D3733248E` | `ENTITY::_IS_TRACKED_ENTITY_VISIBLE` | Beide ankers zijn `ENTITY` (−1.680 en +976 bytes), niet `PED`. |
| `0x10FE878A519C8447` | `PLAYER::_SPECIAL_ABILITY_SET_DISABLED` | `BOOL disabled` drukt een schakelaar uit, anders dan `DEACTIVATE`. |
| `0x60660F2A720A095E` | `VEHICLE::_GET_TRAIN_MODEL_FROM_TRAIN_CONFIG_BY_CAR_INDEX` | `trainCarIndex` benoemt de wagenindex en beperkt de invoer niet tot een boxcar. |

### Wat open blijft

[O] De [volledige lijst van 13 hashes](../tools/romp/sdk-native-table/data/native_table_report.md#alle-open-naamkeuzes) behoudt VISE uitsluitend voor weergave. Bij negen staan de concurrerende effecten en de ontbrekende aanwijzing per hash in de signatuurbeoordelingen. Twee hashes wisselen `RESERVE_AMBIENT_PEDS` en `RESERVE_AMBIENT_PEDS_TOTAL` om (`0x2570FD4B126A7D4C` en `0xE01E29BB0FF71F45`); beide noemen `void(int numPeds)`. De twee grensgevallen hebben verschillende ankers: `ITEMDATABASE` en `LOCALIZATION` bij `0xA827E8BD9BAD4E2C`, `PLAYER` en `LAW` bij `0xC6E004E4798B2EC7`.

De eerste vier kolommen van de [238 ruwe conflictregels](../tools/romp/sdk-native-table/data/conflicts.tsv) blijven identiek. `keuze`, `status` en `reden` horen bij de tag `name_decision[status:reden]`. De 33 omgekeerde zoekconflicten (`ambiguous_source_alias`) blijven apart open zonder keuze op naam. Die zijn geen extra betwiste hashes. Alleen een gedragsmeting kan op de PS5 aantonen wat de handler werkelijk doet, bijvoorbeeld welke waarde de generators inschakelt, welk aantal wordt gereserveerd of welke ped op een stoel wordt gerapporteerd. De twee voertuiglabels hieronder blijven `external_agreement`.

## Reproductie en CI

De [workflow](../.github/workflows/nativedb.yml) pint beide URL's, inclusief de VISE-commit. De TSV komt uit deze repo (laatste bronwijziging `79cf15af0041c530a25db7e7ee8ca417e0b9cee5`). [SHA256SUMS](../tools/romp/sdk-native-table/inputs/SHA256SUMS) en het rapport bevatten de drie volledige invoerchecksums. De gta6.gg-variant met ongebruikt `community`-label is alleen toegestaan met ruwe SHA-256 `63719c69b545fb0287f4a7d682558c59d43c967f5b0635c27400f71eb75abe74` én de oorspronkelijke checksum na verwijdering van dat ene label.

Zet beide gepinde JSON-bestanden in `$BRONNEN`. Draai vanuit de reporoot, zonder netwerk of console:

```sh
python3 -B -m unittest -v tools/test_check_nativedb.py
python3 tools/check_nativedb.py "$BRONNEN"  # optioneel: --db /pad/naar/gta6_natives.db
python3 tools/romp/sdk-integratie/tests/generator_test.py
python3 tools/romp/sdk-plugin2/tests/generator_test.py
```

De controle toetst de builds, het volledige manifest en de SQLite-rijprojectie. `inputs/game_code_reviews.tsv` is een beslisbestand, geen vierde bron. De bouw controleert de hash, beide labels, de basis, het aantal terugkeerwaarden, het retourtype en de exacte signatuur. Ontbrekende, dubbele, ongebruikte of verouderde beoordelingen falen. Het rapport bevat een aparte SHA-256 voor dit bestand.

De CI herbouwt in een tijdelijke map met [build_table.py](../tools/romp/sdk-native-table/build_table.py), weigert ongeldige of dubbele bronrijen en gedeelde adressen, vergelijkt **alle** PS5-paren met de TSV en koppelt de redenen en tellingen terug aan de tabel. De hele `data/`-map, beide SDK-kopieën en beide gegenereerde C-bestanden moeten bytegelijk zijn. De actuele tellingen voor `label`, `priority` en `open` en de tabelchecksum in dit document moeten ook overeenkomen. GitHub toont de tellingen in de jobsamenvatting.

Ten opzichte van `031ff3a` veranderden 174 opmerkingen en drie namen. Actuele tabel-SHA-256: `21ce32023bed023cd9ec460f1123e1fba3865120c38f29f559aa03cb928c3d2b`. In de C-bestanden veranderde alleen de checksumregel.

## Console-bewezen (6)

| Native | Handler | Hash | Bewijs | Waarneming |
|---|---|---|---|---|
| `PLAYER::PLAYER_PED_ID` | `0x707c1d0` | `0x6471F11FF69D8A77` | `COORDINATION.md:51` | `PLAYER_PED_ID` (0x707c1d0) → twee stabiele slots, identiek bij herhaling |
| `ENTITY::GET_ENTITY_COORDS` | `0x6f5d2e0` | `0x6C660BB25792A0F9` | `COORDINATION.md:52` | `GET_ENTITY_COORDS` (0x6f5d2e0) met die slots → plausibele meters |
| `OBJECT::DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS` | `0x701e120` | `0x0BE8DEC0405B71D0` | `COORDINATION.md:53` | `DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS` (0x701e120) → `0` (nog geen object) |
| `ENTITY::GET_ENTITY_TYPE` | `0x6f5ba70` | `0x5B994B1F68096953` | `COORDINATION.md:364` | Kaartlader teruggelezen in het spel (fx14 en fx15):** per rosterentry `GET_ENTITY_TYPE` = 3 en `GET_ENTITY_COORDS` gelijk aan de gevraagde positie |
| `PLAYER::GET_PLAYER_WANTED_LEVEL` | `0x6fb9b40` | `0xF6740262543ACD06` | `COORDINATION.md:375` | live effectcontroles via MCP (fx16, GTA PID 821).** Wanted (p96): rij 4 "Set wanted stars" op waarde 3 en dan activeren -> `GET_PLAYER_WANTED_LEVEL` (0x6fb9b40) = 3; rij … |
| `ENTITY::FREEZE_ENTITY_POSITION` | `0x6f641e0` | `0x294E68AB82610485` | `COORDINATION.md:379` | bevriezen via `0x6f641e0` alleen met de roster-toggle aan; wissen via de gewone spel functie `0x20748c0` (objectpointer). Live: met toggle aan staat de speler op een hand… |

[B] Dit zijn koppelingen tussen naam en adres die met een console-waarneming zijn onderbouwd. De volledige signatuur is niet voor alle zes afzonderlijk bevestigd. `COORDINATION.md` staat alleen in de werkrepo `openleonida-mcp`, niet in deze repo.

## Kandidaat

De overige 6.825 rijen zijn niet op de console bevestigd. 205 kandidaat-rijen dragen `name_conflict[…]` (de bronnen noemen verschillende namen) en 16 dragen `dup_name[n]` (dezelfde naam op meer dan één hash).

## Conflicten die onze eigen code raakt

Historische telling (20-12-2026): grep op de vijf adressen in `LeonidaMenu/src` en `LeonidaMenu/tests` (alle `.c`, `.h`, `.inc`, `.py`), gescheiden in code (define of aanroep) en commentaar.

| Handler | Onze TSV (regel) | Tabel | Gebruik in `LeonidaMenu/src` | Tests |
|---|---|---|---|---|
| `0x703d550` (`0x3F1794613C2B48AB`) | `SET_ENTITY_HEALTH(Entity ped, float health)` (r.1637) | VISE `PED::CHANGE_PED_STAMINA`; JSON `PED::_CHANGE_PED_STAMINA`; kandidaat | geen code; commentaar: self_effects.c:10 | test_self_effects.py:30 |
| `0x70d2750` (`0x8D3BF9249A7145EE`) | `HAS_MODEL_LOADED(Hash model)` (r.3631) | VISE `STREAMING::_REQUEST_MODEL_ASYNC`; kandidaat | geen enkele verwijzing | geen |
| `0x6f721a0` (`0x2142081B5B71B7FE`) | `FREEZE_ENTITY_POSITION(Entity p0, BOOL freeze)` (r.881) | VISE en JSON: `ENTITY::_SET_CARRIABLE_PICKUP_LIGHT`; kandidaat | geen code; commentaar: self_effects.c:11 | test_self_effects.py:30 |
| `0x6eeeb50` (`0xE5D157829F6B52FE`) | `GET_VEHICLE_PED_IS_IN(Entity ped, BOOL includeLast)` (r.5942) | VISE en JSON: `PED::GET_VEHICLE_PED_IS_USING`; kandidaat | 45 code-treffers (26 define, 19 aanroep) in 35 bestanden; commentaar: self_camera.c:18, self_move.c:12, ship_deck.c:703 | 76 verwijzingen in 37 bestanden |
| `0x71a74c0` (`0x011502588BA7C4E6`) | `GET_PED_IN_VEHICLE_SEAT(Entity veh, int seat)` (r.24) | VISE en JSON: `VEHICLE::GET_LAST_PED_IN_VEHICLE_SEAT`; kandidaat | 3 code-treffers (2 define, 1 aanroep) in 3 bestanden; commentaar: ship_deck.c:703 | 9 verwijzingen in 7 bestanden |

### Beoordeling per adres

- **`0x703d550`**: [B] de TSV noemt het `SET_ENTITY_HEALTH`, de tabel `PED::CHANGE_PED_STAMINA`. Er is geen aanroep en geen define. `self_effects.c:10-15` zegt dat het adres niet wordt gebruikt omdat v0.6 er geen aanroepplek voor heeft, en `test_self_effects.py:30` zet het in de `UNPROVEN`-lijst. Health loopt via `0x6f5e690` (`ENTITY::SET_ENTITY_HEALTH`, kandidaat, 10 code-treffers, 7 slots in de v0.6-vorm). Geen impact.
- **`0x70d2750`**: [B] de TSV noemt het `HAS_MODEL_LOADED`, de tabel `STREAMING::_REQUEST_MODEL_ASYNC`. Nergens een verwijzing in code, tests of `COORDINATION.md`. `HAS_MODEL_LOADED` zit op `0x70d0cd0` (`0x622A2E49ED7C4747`, 5 defines), en dat klopt met de tabel. Geen impact; wel een valkuil voor wie op de TSV-naam zoekt.
- **`0x6f721a0`**: [B] de TSV noemt het `FREEZE_ENTITY_POSITION`, de tabel `ENTITY::_SET_CARRIABLE_PICKUP_LIGHT`. Geen aanroep; commentaar in `self_effects.c:11` en de `UNPROVEN`-lijst in `test_self_effects.py:30`. `COORDINATION.md:372` zegt over een andere, daar beschreven handler: «dat is een andere handler dan `0x6f721a0` die de roster-toggle gebruikte». De juiste freeze-handler `0x6f641e0` is console-bewezen (`COORDINATION.md:379`) en staat in 10 code-treffers (o.a. `ship_deck.c:1576`, `:1617`, `:1646`, `map_loader.c:93`, `spooner_spawn.c:344`). Geen impact.
- **`0x6eeeb50`**: [B] de TSV noemt het `GET_VEHICLE_PED_IS_IN(Entity ped, BOOL includeLast)`, VISE én JSON noemen het `PED::GET_VEHICLE_PED_IS_USING` (json_basis: game code). Dit is het breedst gebruikte adres: 45 code-treffers (26 defines, 19 aanroepen) in 35 bestanden, plus 76 testverwijzingen in 37 testbestanden. In 36 van de 45 code-regels staat uitdrukkelijk 3 slots (bijvoorbeeld `{ped.slot[0], ped.slot[1], 0}` in `ship_deck.c:751-752`, de v0.6-aanroepvorm); de overige 9 zijn defines zonder slotaanduiding. In `ship_deck.c` staat het o.a. in `fd_player_vehicle` (r.752) en op r.152, 169, 358, 419, 1315 en 1541-1562. [O] Of `_USING` zich hetzelfde gedraagt als `_IS_IN`, bijvoorbeeld voor een voertuig dat de ped nog maar probeert te betreden, is niet gemeten. `COORDINATION.md:392` noteert alleen de aanroepvorm. Het adres is niet console-bewezen verklaard.
- **`0x71a74c0`**: [B] de TSV noemt het `GET_PED_IN_VEHICLE_SEAT(Entity veh, int seat)`, VISE en JSON noemen het `VEHICLE::GET_LAST_PED_IN_VEHICLE_SEAT`. Volgens de tabel staat `GET_PED_IN_VEHICLE_SEAT` op `0x719caf0` (`0x8F49AC9944BF22DD`), waar onze code nergens naar verwijst. Code: 3 treffers: `fun_effects.c:39` (`FW_GET_PED_IN_VEHICLE_SEAT`, gebruikt bij `fw_vehicle_ok`), `fun_extra.c:13` (`H_SEAT`) en `ship_deck.c:761` (`fd_driver_is`, seat −1 is de bestuurder); 9 testverwijzingen in 7 testbestanden. [A] De tabelnaam suggereert hier een ander gedrag (net als bij `0x6eeeb50`): een "laatste ped op de stoel" kan na het uitstappen nog de oude bestuurder geven. Risico zit in de bestuurderscheck van het dekvoertuig en in `fw_vehicle_ok`. [O] Niet gemeten.

### Conclusie

- Drie van de vijf (`0x703d550`, `0x70d2750`, `0x6f721a0`) zijn [A] waarschijnlijk afwijkende TSV-labels (kandidaat-status, niet gemeten) die onze code al vermijdt; er is niets aan de code te wijzigen.
- Twee van de vijf (`0x6eeeb50`, `0x71a74c0`) zitten wel in de code met een afwijkende naam in de externe bronnen. Dat is een naamconflict, geen bewezen fout. Bevestiging vraagt een consolecheck (niet uitgevoerd): `0x71a74c0` tegenover `0x719caf0` met de ped in en uit het voertuig, en `0x6eeeb50` met de ped te voet, in het voertuig en instappend.
- `tools/game/native_handlers.tsv` is niet aangepast; de TSV-namen pas je pas aan na gedragsbevestiging.

### Aanvullend (niet gevraagd): overige naamconflicten met codegebruik

Naast de vijf raken 31 andere handlers met een inhoudelijk naamconflict (aliassen als `_NAAM` tegenover `NAAM` zijn uitgesloten) code in `LeonidaMenu/src`. De twaalf meest gebruikte:

| Handler | Code-treffers | TSV-naam | Tabelnaam | Status | Opmerking |
|---|---:|---|---|---|---|
| `0x6f641e0` | 10 | `_0x294E68AB82610485` | `ENTITY::FREEZE_ENTITY_POSITION` | console-bewezen | console-bewezen; de naamdubbeling komt door het afwijkende TSV-label op 0x6f721a0 |
| `0x6f5e690` | 10 | `_0x742054EA53D89812` | `ENTITY::SET_ENTITY_HEALTH` | kandidaat | naamdubbeling door het afwijkende TSV-label op 0x703d550 |
| `0x6ef1830` | 6 | `SET_PED_INTO_VEHICLE` | `TASK::TASK_WARP_PED_INTO_VEHICLE` | kandidaat | TSV zegt SET_PED_INTO_VEHICLE; volgens de tabel is dat 0x6eed140 |
| `0x70d0cd0` | 5 | `_0x622A2E49ED7C4747` | `STREAMING::HAS_MODEL_LOADED` | kandidaat | naamdubbeling door het afwijkende TSV-label op 0x70d2750 |
| `0x707c7a0` | 5 | `CHANGE_PLAYER_PED` | `PLAYER::_CHANGE_PLAYER_TO_PED` | kandidaat | bodyguard_more.c, natives.h, playermodel_return.c |
| `0x6eed140` | 5 | `_0x61E3F9C208A4F29D` | `PED::SET_PED_INTO_VEHICLE` | kandidaat | zie 0x6ef1830 |
| `0x713e140` | 3 | `TASK_PLAY_ANIM` | `TASK::PLAY_ENTITY_SCRIPTED_ANIM` | kandidaat | abilities_more.h, anim_effects.h, bodyguard_more.c |
| `0x703c8e0` | 3 | `_0x17CDB10CB8FF5BE9` | `PED::GET_PED_MAX_HEALTH` | kandidaat | bodyguard_effects.c, self_effects.c, weapon_gunmodes.c |
| `0x6f62a10` | 3 | `_0xF6BAC47309907DF6` | `ENTITY::SET_ENTITY_COLLISION` | kandidaat | fun_world2.h, map_loader.c, nearby_more.h |
| `0x7197c60` | 2 | `_0x355B131B1FAD3E4E` | `VEHICLE::IS_VEHICLE_SEAT_FREE` | kandidaat | bodyguard_attack2.c, weapon_gunmodes.c |
| `0x717a720` | 2 | `_SET_INVENTORY_ITEM_COUNT` | `WEAPON::SET_PED_AMMO_BY_TYPE` | kandidaat | consumables_effects.c, weapon_effects.c |
| `0x70826a0` | 2 | `_0x10FE878A519C8447` | `PLAYER::_SPECIAL_ABILITY_SET_DISABLED` | kandidaat | menu_self.c, self_focus.c; eerder `PLAYER::_SPECIAL_ABILITY_DEACTIVATE` |

## Wat dit niet is

Dit is geen gedragsverificatie. Er is niets nieuws op de console gemeten en geen enkele handler is veranderd. Naamconflicten, dubbelzinnige namen en namespaceverschillen vragen gedragsbevestiging per adres; een losse returnwaarde 1 is onvoldoende bewijs.

## Aanvulling 20-12-2026: eigen wandelkaart en twee open naamconflicten

- **Wandelkaart.** De eigen opmeting van dek 14 (sessie 195, 54 punten, `sdk-deck-plugin-v2/`, mini: `~/projects/gtavi-ports/from-openleonida/`) vervangt de PandaMart-afgeleide vloertabel (`deck_floor_window.inc` uit `shipwalkmap.rs`, v1). Die tabel hoorde niet bij de native-tabel (bronnen hier: handlers-TSV, `gta6_natives.json`, VISE `natives.1.0.2.1.json`): de native-tabel heeft geen PandaMart-bron. Licentiekant en releasegrens (`legacy-pandamart/` en `ref/pandamart/` buiten de release, geen licentie gekozen): `docs/licentie-note.md`.
- **De twee naamconflicten die onze code raken blijven te bevestigen** (kandidaat, niet console-gemeten; `tools/game/native_handlers.tsv` is niet aangepast):
  - `0x6eeeb50`: TSV `GET_VEHICLE_PED_IS_IN`, VISE en JSON `GET_VEHICLE_PED_IS_USING`; 45 codetreffers. Consolecheck: ped te voet, in het voertuig en instappend.
  - `0x71a74c0`: TSV `GET_PED_IN_VEHICLE_SEAT`, VISE en JSON `GET_LAST_PED_IN_VEHICLE_SEAT`; 3 codetreffers (`fun_effects.c:39`, `fun_extra.c:13`, `ship_deck.c:761`). Consolecheck: `0x71a74c0` tegenover `0x719caf0` met de ped in en uit het voertuig.
- De andere drie (`0x703d550`, `0x70d2750`, `0x6f721a0`) raken geen code. De eerste plugins in de plugin-host (deck, halfhp) gebruiken geen van de vijf adressen. De consolecheck is niet uitgevoerd.

## Sources

[1] https://gta6.gg/wp-content/uploads/gta6gg-natives/index-20261129-0653901f-r2.json — gta6.gg, index 20261129-0653901f-r2
[2] https://raw.githubusercontent.com/letilav0/VISE/f0e28445c64387e5fc266a31fc62cb4092ddb3ea/profiles/natives.1.0.2.1.json — VISE, profiel Xbox 1.0.2.1 (f0e28445)
