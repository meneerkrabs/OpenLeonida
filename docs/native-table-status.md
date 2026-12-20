# Native-tabel: stand van zaken

Stand: 20-12-2026. Bron: `tools/romp/sdk-native-table/` (`build_table.py`, `data/`). De tabel is volledig offline afgeleid uit drie bestaande bronnen; er is geen consolecontact geweest. Labels: [B] vastgesteld in een bestand of console-waarneming, [A] afleiding, [O] open.

## Samenvatting

| Onderdeel | Aantal |
|---|---:|
| Unieke native-hashes in de tabel | 6.831 |
| Met PS5-handleradres (uit `tools/game/native_handlers.tsv`) | 6.649 |
| Zonder handleradres (alleen een naam via VISE/JSON) | 182 |
| **Console-bewezen** | **6** |
| Kandidaat (naam uit VISE/JSON via de hash gekoppeld, gedrag niet gemeten) | 6.825 (waarvan 6.643 met handler) |
| Conflictregels in `data/conflicts.tsv` | 238: 205 `hash_name_conflict`, 17 `name_multi_hash`, 16 `name_multi_handler` |
| Tegenstrijdige adres/hash-koppelingen (`hash_multi_handler`, `handler_multi_hash`, `handler_multi_name`) | 0 |

[B] De conflicten zitten in de naamlaag. Elk handleradres hoort bij precies één hash en omgekeerd. Wat botst zijn namen tussen de bronnen: de handlers-TSV heeft 111 echte namen, de GTA6-JSON 1.809 en VISE 6.829. De 205 `hash_name_conflict`-regels zijn hashes waarvoor de bronnen verschillende namen geven (ook aliassen als `_NAAM` tegenover `NAAM`); `name_multi_hash` en `name_multi_handler` zijn namen die op meer dan één hash of adres staan.

Gebouwd tegen (sha256): handlers-TSV `2c6fa16f…` (gelijk aan `tools/game/native_handlers.tsv` op 20-12-2026), `gta6_natives.json` `74233ca9…`, `natives.1.0.2.1.json` `3b6db1b7…` (VISE Xbox 1.0.2.1). `data/native_table.tsv` in deze repo (paden gesaneerd) heeft sha256 `accd37b1e66d8a154e0f08c89ef4680cbe7b276c26b1fa743dbc01426fa79db8`; het origineel op de mini (met absolute paden in `opmerkingen`) heeft `f95cfc53…`. Een herbouw (Python 3.9.6) op de gesaneerde bestanden gaf byte-identieke `data/`.

Let op: kolom `joaat-hash` bevat de oorspronkelijke 64-bit native-hash en is geen joaat van de naam (steekproef: 0 van 50 treffers). `vise_rva=` in `opmerkingen` is een Xbox-RVA uit VISE en nooit een PS5-adres.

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

Alles anders: de naam komt uit VISE of de GTA6-JSON en is via de 64-bit hash aan een adres uit onze handlers-TSV gekoppeld. Gedrag is niet op de console bevestigd. 205 kandidaat-rijen dragen `name_conflict[…]` (de bronnen noemen verschillende namen) en 16 dragen `dup_name[n]` (dezelfde naam op meer dan één hash).

## Conflicten die onze eigen code raakt

Methode: grep op de vijf adressen in `LeonidaMenu/src` en `LeonidaMenu/tests` (alle `.c`, `.h`, `.inc`, `.py`), gescheiden in code (define of aanroep) en commentaar.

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

Dit is geen verificatie. Er is niets op de console gemeten en geen enkele handler is veranderd. Naamconflicten, dubbelzinnige namen en namespaceverschillen vragen gedragsbevestiging per adres; een losse returnwaarde 1 is onvoldoende bewijs.

## Aanvulling 20-12-2026: eigen wandelkaart en twee open naamconflicten

- **Wandelkaart.** De eigen opmeting van dek 14 (sessie 195, 54 punten, `sdk-deck-plugin-v2/`, mini: `~/projects/gtavi-ports/from-openleonida/`) vervangt de PandaMart-afgeleide vloertabel (`deck_floor_window.inc` uit `shipwalkmap.rs`, v1). Die tabel hoorde niet bij de native-tabel (bronnen hier: handlers-TSV, `gta6_natives.json`, VISE `natives.1.0.2.1.json`): de native-tabel heeft geen PandaMart-bron. Licentiekant en releasegrens (`legacy-pandamart/` en `ref/pandamart/` buiten de release, geen licentie gekozen): `docs/licentie-note.md`.
- **De twee naamconflicten die onze code raken blijven te bevestigen** (kandidaat, niet console-gemeten; `tools/game/native_handlers.tsv` is niet aangepast):
  - `0x6eeeb50`: TSV `GET_VEHICLE_PED_IS_IN`, VISE en JSON `GET_VEHICLE_PED_IS_USING`; 45 codetreffers. Consolecheck: ped te voet, in het voertuig en instappend.
  - `0x71a74c0`: TSV `GET_PED_IN_VEHICLE_SEAT`, VISE en JSON `GET_LAST_PED_IN_VEHICLE_SEAT`; 3 codetreffers (`fun_effects.c:39`, `fun_extra.c:13`, `ship_deck.c:761`). Consolecheck: `0x71a74c0` tegenover `0x719caf0` met de ped in en uit het voertuig.
- De andere drie (`0x703d550`, `0x70d2750`, `0x6f721a0`) raken geen code. De eerste plugins in de plugin-host (deck, halfhp) gebruiken geen van de vijf adressen. De consolecheck is niet uitgevoerd.
