# Native-tabel: stand van zaken

Stand: 22-12-2026. **31 van de 205 naamverschillen zijn als label herleid; 174 blijven inhoudelijk open.** De offline vergelijking levert geen nieuwe PS5-adressen of namen voor voorheen naamloze hashes op. Geen consolecontact. [B] = bestand of bestaande consolewaarneming, [A] = afleiding, [O] = open.

## Voor en na

| Onderdeel | 20-12 | 22-12 |
|---|---:|---:|
| Unieke 64-bit hashes | 6.831 | 6.831 |
| Met PS5-handler uit `tools/game/native_handlers.tsv` | 6.649 | 6.649 (97,34%) |
| Zonder PS5-handler, wel een naam | 182 | 182 |
| Echte naam / placeholder | 6.829 / 2 | 6.829 / 2 |
| Console-bewezen / kandidaat | 6 / 6.825 | 6 / 6.825 |
| Ruwe conflictregels | 238 | 238 |
| `hash_name_conflict` met expliciete beslissing en reden | 0 van 205 | 205 van 205 |
| `name_multi_hash` / `name_multi_handler` | 17 / 16 | 17 / 16 |
| Tegenstrijdige hash-adreskoppelingen | 0 | 0 |

[B] Van de 6.643 kandidaten met handler hebben er twee alleen een placeholder: `0x3F800000FFFFFFFF` en `0xAAAAAAAAAAAAAAAB`. Ook die rijen zijn behouden. Het veld `joaat-hash` is de oorspronkelijke native-hash, niet een joaat van de naam. Koppel uitsluitend op de hash; `vise_rva` is een Xbox-RVA, geen PS5-adres.

## Kruiscontrole gta6.gg

[B] `gta6_natives.json` **is** de gta6.gg-extractie (`20261129-0653901f-r2`), geen vierde bron. Het VISE-profiel `natives.1.0.2.1.json` bevat namen met namespace voor Xbox 1.0.2.1.[1][2] Alle 6.798 gta6.gg-hashes staan al in VISE én in de tabel. Daarvan hebben 6.618 een PS5-handler (97,35%) en 180 niet. De overige 33 tabelhashes komen niet voor in gta6.gg.

| Vergelijking op dezelfde hash | Beide benoemd | Zelfde kale naam | Andere kale naam |
|---|---:|---:|---:|
| gta6.gg tegenover VISE | 1.809 | 1.643 | 166 |
| gta6.gg tegenover de gekozen tabelnaam | 1.809 | 1.643 | 166 |
| gta6.gg tegenover de handler-TSV | 81 | 63 | 18 |
| VISE tegenover de handler-TSV | 111 | 71 | 40 |

De 4.989 lege gta6.gg-namen tellen niet als tegenspraak. Bij de 1.809 namen in 52 namespaces komen 1.803 namespaces overeen en verschillen er zes: vier keer `INVENTORY` tegenover `ITEMDATABASE`, één keer `PLAYER` tegenover `LAW` en één keer `ENTITY` tegenover `PED`. Alle zes verschillen óók van naam. Ze staan dus niet nogmaals onder `hash_namespace_conflict`.

Van de 1.809 namen hebben er 1.791 een PS5-handler. Daarvan vullen 1.710 een TSV-placeholder in, maar die hashes hadden al een VISE-naam. Ten opzichte van VISE + TSV zijn er dus **0 extra hashes, 0 extra benoemde hashes en 0 extra PS5-handlers**. De overige 18 namen zonder handler zijn geen aanwijzing voor een adres. Zie het [gegenereerde rapport](../tools/romp/sdk-native-table/data/native_table_report.md) en de [JSON-tellingen](../tools/romp/sdk-native-table/data/native_table_report.json).

## Beslisregel voor de 205 hashes

[A] Voor de **weergavenaam** heeft VISE voorrang: het profiel bevat de canonieke, van een namespace voorziene labels voor één GTA VI-build. gta6.gg is de tweede keus en vermeldt ook vergelijkingen met andere games als herkomst. De eigen TSV is leidend voor PS5-adressen, maar pas de derde naambron: 40 van zijn 111 labels wijken op dezelfde hash af van VISE.[1][2] Lege namen en hex-placeholders stemmen niet mee. Bij bestaand consolebewijs moeten hash, adres en gekozen naam blijven kloppen, anders faalt de bouw.

De voorkeur is niet hetzelfde als een inhoudelijk oordeel. `build_table.py` vergelijkt eerst de kale naam zonder onderscheid naar hoofdletters. Voor de beoordeling mag alleen **één** voorloopunderscore weg; interne underscores en achtervoegsels blijven staan. Een verschil tussen bekende namespaces gaat altijd voor. Alle 205 hashes hebben een handler en blijven kandidaat.

| Status | Reden in `conflicts.tsv` | Aantal | Beoordeling |
|---|---|---:|---|
| `label` | `leading_underscore` | 18 | Alle bronnen geven na die ene spellingcorrectie dezelfde naam, zoals `MAKE_PED_RELOAD` en `_MAKE_PED_RELOAD`. |
| `label` | `external_agreement` | 13 | VISE en gta6.gg komen in naam en namespace overeen tegen de TSV in: 12 letterlijk, één na normalisatie (`CHANGE_PED_STAMINA` tegenover TSV `SET_ENTITY_HEALTH`). |
| `open` | `external_disagreement` | 143 | De externe namen verschillen inhoudelijk bij dezelfde namespace. |
| `open` | `namespace_disagreement` | 6 | Zowel naam als namespace verschilt. |
| `open` | `tsv_disagreement` | 25 | VISE en TSV spreken elkaar tegen; gta6.gg geeft 24 keer geen naam en mist één hash. |

[O] Bij de 149 inhoudelijke verschillen tussen externe bronnen noemt gta6.gg als basis `RDR3` (103), `game code` (26), `hand` (2) of niets (18). Dat veld bewijst niet welk label het gedrag beschrijft. Bij 10 van de 25 TSV-verschillen staat het TSV-label elders in VISE, bij acht daarvan ook in gta6.gg. Dat maakt het label verdacht, maar bevestigt de functie van de betwiste handler niet. Zo is `HAS_MODEL_LOADED` bij `0x70d2750` nog open.

De [ruwe conflicten](../tools/romp/sdk-native-table/data/conflicts.tsv) blijven controleerbaar. De eerste vier kolommen zijn identiek; `keuze`, `status` en `reden` zijn toegevoegd. De tabel herhaalt de beoordeling als `name_decision[status:reden]`. De 33 omgekeerde zoekconflicten (`ambiguous_source_alias`) blijven apart open, zonder keuze op naam. Die regels zijn geen 33 extra betwiste hashes. De twee voertuiglabels hieronder vallen onder `external_agreement`, maar het verschil in gedrag moet nog op de console worden gemeten.

## Reproductie en CI

De [workflow](../.github/workflows/nativedb.yml) pint beide URL's, inclusief de VISE-commit. De TSV komt uit deze repo (laatste bronwijziging `79cf15af0041c530a25db7e7ee8ca417e0b9cee5`). [SHA256SUMS](../tools/romp/sdk-native-table/inputs/SHA256SUMS) en het rapport bevatten de drie volledige invoerchecksums. De gta6.gg-variant met ongebruikt `community`-label is alleen toegestaan met ruwe SHA-256 `63719c69b545fb0287f4a7d682558c59d43c967f5b0635c27400f71eb75abe74` én de oorspronkelijke checksum na verwijdering van dat ene label.

Zet beide gepinde JSON-bestanden in `$BRONNEN`. Draai vanuit de reporoot, zonder netwerk of console:

```sh
python3 -B -m unittest -v tools/test_check_nativedb.py
python3 tools/check_nativedb.py "$BRONNEN"  # optioneel: --db /pad/naar/gta6_natives.db
python3 tools/romp/sdk-integratie/tests/generator_test.py
python3 tools/romp/sdk-plugin2/tests/generator_test.py
```

De controle toetst de builds, het volledige manifest en de SQLite-rijprojectie. Ze herbouwt in een tijdelijke map met [build_table.py](../tools/romp/sdk-native-table/build_table.py), weigert ongeldige of dubbele bronrijen en gedeelde adressen, vergelijkt **alle** PS5-paren met de TSV en koppelt de redenen en tellingen terug aan de tabel. De hele `data/`-map, beide SDK-kopieën en beide gegenereerde C-bestanden moeten bytegelijk zijn. GitHub toont de tellingen in de jobsamenvatting.

De tabel-SHA-256 ging van `accd37b1e66d8a154e0f08c89ef4680cbe7b276c26b1fa743dbc01426fa79db8` naar `f44cdb36859d4567d52a4b8517c01b9167e547d69dabb727537afe1cfbe0c9d6`. Alleen de opmerkingen bij 205 rijen veranderden. In de C-bestanden veranderde alleen de checksumregel; de oude uitzondering voor een checksum van vóór padsanering is vervallen.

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
| `0x70826a0` | 2 | `_0x10FE878A519C8447` | `PLAYER::_SPECIAL_ABILITY_DEACTIVATE` | kandidaat | menu_self.c, self_focus.c |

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
