# GTA VI · offline native-tabel

GTA6-index 20261129-0653901f-r2 en VISE Xbox 1.0.2.1. De sleutel `joaat-hash` bevat de oorspronkelijke 64-bits native-hash. Alle PS5-adressen komen uit handlers-tsv. VISE-RVA’s staan alleen in opmerkingen.

## Dekking

| Invoer | SHA-256 |
|---|---|
| native_handlers.tsv | 2c6fa16f2d001ced9c6bf3cda53e01d429e9be8e1965fe4c17a89c31419139ee |
| gta6_natives.json | 74233ca908c0826149c5e422e7b7c33679326125f094d9f4044ed6c87beccb9d |
| natives.1.0.2.1.json | 3b6db1b775748ce3fd73008fefb1fd9264aeb4512bc00c2547292ecc4c1f18df |

| Bron | rijen | uniek | dubbel | misvormd | echt | naamloos | leeg | placeholder |
|---|---|---|---|---|---|---|---|---|
| tsv | 6649 | 6649 | 0 | 0 | 111 | 6538 | 0 | 6538 |
| json | 6798 | 6798 | 0 | 0 | 1809 | 4989 | 4989 | 0 |
| vise | 6829 | 6829 | 0 | 0 | 6829 | 0 | 0 | 0 |

- tsv · placeholder bij `0x0010E854B0FA91E5` met waarde `"_0x0010E854B0FA91E5"`.
- json · leeg bij `0x0027EED4D15D9B32` met waarde `""`.

De unie telt **6831 hashes** en 6831 rijen. 6618 hashes staan in alle bronnen. Alleen per bron geldt tsv 2, json 0, vise 2.

| Broncombinatie | Rijen |
|---|---|
| handlers-tsv+gta6-json+vise | 6618 |
| gta6-json+vise | 180 |
| handlers-tsv+vise | 29 |
| vise-only | 2 |
| handlers-tsv-only | 2 |

| Verificatie | Rijen |
|---|---|
| kandidaat | 6825 |
| console-bewezen | 6 |

## Overlap

De naamdoorsnede telt unieke kale namen zonder onderscheid naar hoofdletters. De overige vergelijkingen gebruiken uitsluitend gedeelde hashes. Naamloos omvat één of beide kanten. Namespacevergelijkingen vereisen twee bekende namespaces.

| Paar | hashes | namen | gelijk | anders | naamloos | een_naamloos | beide_naamloos | namespace_verschilt | alleen_namespace |
|---|---|---|---|---|---|---|---|---|---|
| tsv&json | 6618 | 77 | 63 | 18 | 6537 | 1739 | 4798 | 0 | 0 |
| tsv&vise | 6647 | 88 | 71 | 40 | 6536 | 6536 | 0 | 0 | 0 |
| json&vise | 6798 | 1643 | 1643 | 166 | 4989 | 4989 | 0 | 6 | 0 |

| Naam voor TSV-hash | Hashes |
|---|---|
| tsv | 111 |
| json | 1791 |
| vise | 6647 |
| extern | 6647 |
| nergens | 2 |

Extern betekent gta6-json of VISE.

## gta6.gg tegenover de gekozen tabel

gta6-json is de gta6.gg-index, geen extra stem. Nieuwe hashes en namen zijn gemeten ten opzichte van VISE + TSV; naam- en namespacevergelijkingen vereisen twee bekende waarden. De index levert geen PS5-adressen.

| Meting | Aantal |
|---|---|
| in_tabel | 6798 |
| met_handler | 6618 |
| met_naam | 1809 |
| namespaces | 52 |
| naam_gelijk | 1646 |
| naam_anders | 163 |
| namespace_gelijk | 1804 |
| namespace_anders | 5 |
| nieuwe_hashes | 0 |
| nieuwe_namen | 0 |
| tsv_placeholder_met_naam | 1710 |

## Opvallende verschillen

- 2 notitieparen wijken af van de gekozen naam.
- 205 hashes hebben uiteenlopende kale namen.
- 17 namen uit de bronnen verwijzen naar meerdere hashes, 16 ook naar meerdere handlers.
- 40 echte TSV-namen wijken af van VISE op dezelfde hash.
- 4856 meer TSV-hashes krijgen een naam via VISE dan via gta6-json.
- 182 hashes hebben geen PS5-handler.
- 2 TSV-hashes hebben nergens een naam.
- 6 hashes hebben verschillende namespaces in JSON en VISE.

## Conflicten

Alle echte namen uit de bronnen tellen mee voor omgekeerde zoekacties, inclusief afgewezen aliassen. Standaard geldt VISE, dan gta6-json, dan TSV. De tag dup_name geldt voor de gekozen naam. handler_multi_name vereist verschillende hashes. hash_namespace_conflict telt uitsluitend gelijke kale namen met andere namespaces. Bij een afwijkende naam én namespace telt de hash eenmaal onder hash_name_conflict. Alle gevallen staan in [conflicts.tsv](conflicts.tsv).

| Type | Aantal |
|---|---|
| hash_multi_handler | 0 |
| handler_multi_hash | 0 |
| handler_multi_name | 0 |
| hash_name_conflict | 205 |
| hash_namespace_conflict | 0 |
| name_multi_hash | 17 |
| name_multi_handler | 16 |

`label` is overeenstemming na spellingcontrole of tussen beide externe bronnen. `priority` kiest de sterkste naambron zonder overeenstemming. `open` behoudt het profiel als weergavenaam, niet als oordeel. Geen van de drie is consolebewijs. Omgekeerde aliassen hebben geen unieke keuze.

Zie de [beslisregels](../../../../docs/native-table-status.md) en [signatuurbeoordelingen](../inputs/game_code_reviews.tsv) (SHA-256 `2bd8ef41e739ae0948a005a9496d9300ff12d8f4970fcb19b5307afed55b45a5`). Alleen `json_signature` en `json_namespace_context` geven gta6.gg voorrang op VISE.

| Status | Reden | Hashes |
|---|---|---|
| label | leading_underscore | 18 |
| label | external_agreement | 13 |
| label | namespace_prefix | 4 |
| priority | vise_over_rdr3 | 95 |
| priority | vise_over_unattributed | 17 |
| priority | tsv_alias_in_vise | 2 |
| priority | vise_over_tsv | 15 |
| priority | json_signature | 2 |
| priority | vise_profile | 7 |
| priority | tsv_alias_in_both | 8 |
| priority | vise_namespace_context | 3 |
| priority | vise_over_hand | 2 |
| priority | vise_signature | 5 |
| priority | json_namespace_context | 1 |
| open | ambiguous_polarity | 2 |
| open | ambiguous_effect | 6 |
| open | swapped_alias | 2 |
| open | return_mismatch | 1 |
| open | namespace_boundary | 2 |

### Alle open naamkeuzes

| Hash | Weergavenaam | Reden |
|---|---|---|
| 0x0F2D2B4ABDB00346 | VEHICLE::_SET_ALL_VEHICLE_GENERATORS_ACTIVE_WITHIN_VOLUME | ambiguous_polarity |
| 0x11C1E06D679085AE | CAMERA::_REGISTER_HEADSHOT_EXECUTE_SLOWCAM_PED | ambiguous_effect |
| 0x2570FD4B126A7D4C | PED::RESERVE_AMBIENT_PEDS_TOTAL | swapped_alias |
| 0x3C94A39B6A9AEF07 | LAW::_CREATE_INCIDENT_FOR_ENTITY_FIRE | return_mismatch |
| 0x460656842075A7AA | TASK::_TASK_PUT_PED_DIRECTLY_INTO_COVER_FROM_TARGET | ambiguous_effect |
| 0x9DB8A12CF2B48817 | LAW::_TRY_ADD_ENTITY_TO_GUARD_ZONE | ambiguous_effect |
| 0xA827E8BD9BAD4E2C | ITEMDATABASE::_ITEMDATABASE_GET_DEFAULT_ITEM_SLOT | namespace_boundary |
| 0xAD75FD1766BA5C1D | LAW::_HAS_BULLET_IMPACTED_FOUND_BY_LAW | ambiguous_effect |
| 0xB59B3DEC8EFBB72B | LAW::_SUPPRESS_WITNESSES_FOR_PED | ambiguous_polarity |
| 0xC0B8505228BC3BD6 | LAW::_IS_REGISTERED_WITH_LAW_INCIDENT | ambiguous_effect |
| 0xC6E004E4798B2EC7 | LAW::_SET_WANTED_ACTION_IGNORED_FOR_PED | namespace_boundary |
| 0xD7A5B49889717E51 | PLAYER::_OVERRIDE_SPECIAL_FOCUS_PRESET_FOR_PED | ambiguous_effect |
| 0xE01E29BB0FF71F45 | PED::RESERVE_AMBIENT_PEDS | swapped_alias |

### hash_name_conflict

| Sleutel | Waarden | Bronnen |
|---|---|---|
| 0x008104EC861E1AEE | vise=WEAPON::MAKE_PED_RELOAD,json=WEAPON::_MAKE_PED_RELOAD | gta6-json+vise |
| 0x010C80883550D433 | vise=OBJECT::_SET_OBJECT_FLAGS_WITH_EXPIRY,json=OBJECT::_SET_OBJECT_INTERACTION_PRESET | gta6-json+vise |
| 0x011502588BA7C4E6 | vise=VEHICLE::GET_LAST_PED_IN_VEHICLE_SEAT,json=VEHICLE::GET_LAST_PED_IN_VEHICLE_SEAT,tsv=GET_PED_IN_VEHICLE_SEAT | handlers-tsv+gta6-json+vise |
| 0x0368842118780FA2 | vise=INVENTORY::_INVENTORY_GET_ITEM_QUANTITY_WITH_ITEMID,json=INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID | gta6-json+vise |
| 0x04319582B1596E77 | vise=PLAYER::_SET_PLAYER_SHOT_INACCURACY_MODIFIER,json=PLAYER::_SET_PLAYER_LOCAL_ACCURACY_FLOOR_MODIFIER | gta6-json+vise |
| 0x0449C28DF1540E7D | vise=IK::_INVERSE_KINEMATICS_DISABLE_FOR_PED,json=IK::_INVERSE_KINEMATICS_SET_DISABLED_FOR_PED | gta6-json+vise |
| 0x05EF7715930F2528 | vise=ENTITY::GET_ENTITY_PROOFS,json=ENTITY::_GET_ENTITY_PROOFS | gta6-json+vise |
| 0x093C2D7884DFB077 | vise=PERSCHAR::_FLAG_PERSCHAR_FOR_DESPAWN,json=PERSCHAR::_FORCE_DESPAWN_PERSCHAR | gta6-json+vise |
| 0x09D5557CAEFDE2C9 | vise=MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME,json=MISC::_GET_NEXT_WEATHER_TYPE_HASH_NAME,tsv=GET_NEXT_WEATHER_TYPE_HASH_NAME | handlers-tsv+gta6-json+vise |
| 0x0A2C87B322A9F541 | vise=MISC::_GET_WEATHER_OVERRIDE,json=MISC::_GET_FORCED_WEATHER | gta6-json+vise |

### name_multi_hash

| Sleutel | Waarden | Bronnen |
|---|---|---|
| CHANGE_PLAYER_PED | 0x0AB768C90340657C,0xF4F8302A9720DDC6 | 0x0AB768C90340657C=handlers-tsv-only,0xF4F8302A9720DDC6=vise-only |
| CLEAR_OVERRIDE_WEATHER | 0x9001C33C7F5C670E,0xD887F29B1E4B71CB | 0x9001C33C7F5C670E=gta6-json+vise,0xD887F29B1E4B71CB=handlers-tsv-only |
| CLEAR_PED_TASKS_IMMEDIATELY | 0x834CDF67555CB075,0x8A0947B3918CD635 | 0x834CDF67555CB075=gta6-json+vise,0x8A0947B3918CD635=handlers-tsv-only |
| DELETE_ENTITY | 0x18DF83E9A16B15F6,0x42E65B68B32C7387 | 0x18DF83E9A16B15F6=handlers-tsv-only,0x42E65B68B32C7387=gta6-json+vise |
| FREEZE_ENTITY_POSITION | 0x2142081B5B71B7FE,0x294E68AB82610485 | 0x2142081B5B71B7FE=handlers-tsv-only,0x294E68AB82610485=gta6-json+vise |
| GET_PED_IN_VEHICLE_SEAT | 0x011502588BA7C4E6,0x8F49AC9944BF22DD | 0x011502588BA7C4E6=handlers-tsv-only,0x8F49AC9944BF22DD=gta6-json+vise |
| GET_PED_MAX_HEALTH | 0x17CDB10CB8FF5BE9,0x49EC11AA34BD501D | 0x17CDB10CB8FF5BE9=gta6-json+vise,0x49EC11AA34BD501D=handlers-tsv-only |
| HAS_MODEL_LOADED | 0x622A2E49ED7C4747,0x8D3BF9249A7145EE | 0x622A2E49ED7C4747=gta6-json+vise,0x8D3BF9249A7145EE=handlers-tsv-only |
| IS_VEHICLE_SEAT_FREE | 0x355B131B1FAD3E4E,0xB24186B0315E971B | 0x355B131B1FAD3E4E=gta6-json+vise,0xB24186B0315E971B=handlers-tsv-only |
| PLAYER_ID | 0x26A8372BB81C7A4F,0xBE0F39BFDF49C015 | 0x26A8372BB81C7A4F=handlers-tsv-only,0xBE0F39BFDF49C015=vise-only |

### name_multi_handler

| Sleutel | Waarden | Bronnen |
|---|---|---|
| CHANGE_PLAYER_PED | 0x707c7a0,0x7104050 | handlers-tsv,0x0AB768C90340657C=handlers-tsv-only,0xF4F8302A9720DDC6=vise-only |
| CLEAR_PED_TASKS_IMMEDIATELY | 0x712e960,0x7135e20 | handlers-tsv,0x834CDF67555CB075=gta6-json+vise,0x8A0947B3918CD635=handlers-tsv-only |
| DELETE_ENTITY | 0x6f5b2c0,0x6f6ca10 | handlers-tsv,0x18DF83E9A16B15F6=handlers-tsv-only,0x42E65B68B32C7387=gta6-json+vise |
| FREEZE_ENTITY_POSITION | 0x6f641e0,0x6f721a0 | handlers-tsv,0x2142081B5B71B7FE=handlers-tsv-only,0x294E68AB82610485=gta6-json+vise |
| GET_PED_IN_VEHICLE_SEAT | 0x719caf0,0x71a74c0 | handlers-tsv,0x011502588BA7C4E6=handlers-tsv-only,0x8F49AC9944BF22DD=gta6-json+vise |
| GET_PED_MAX_HEALTH | 0x703c8e0,0x703dd00 | handlers-tsv,0x17CDB10CB8FF5BE9=gta6-json+vise,0x49EC11AA34BD501D=handlers-tsv-only |
| HAS_MODEL_LOADED | 0x70d0cd0,0x70d2750 | handlers-tsv,0x622A2E49ED7C4747=gta6-json+vise,0x8D3BF9249A7145EE=handlers-tsv-only |
| IS_VEHICLE_SEAT_FREE | 0x71978b0,0x7197c60 | handlers-tsv,0x355B131B1FAD3E4E=gta6-json+vise,0xB24186B0315E971B=handlers-tsv-only |
| PLAYER_ID | 0x5634250,0x707c550 | handlers-tsv,0x26A8372BB81C7A4F=handlers-tsv-only,0xBE0F39BFDF49C015=vise-only |
| SET_ENTITY_COLLISION | 0x6f54310,0x6f62a10 | handlers-tsv,0x3BF3E1677C6F8AE2=handlers-tsv-only,0xF6BAC47309907DF6=gta6-json+vise |

## Controle van de notities

Een ontbrekende verwachte hash is aangegeven met een streep. De controle gebruikt de gekozen naam. De zoekactie op naam toont de gekozen koppeling als het genoteerde adres afwijkt.

| Notitie | Hash | Handler | Klopt | Op hash | Op handler | Op naam |
|---|---|---|---|---|---|---|
| TASK_GO_STRAIGHT_TO_COORD | 0xB0E190742894A84B | 0x71308a0 | ja | 0xB0E190742894A84B TASK::TASK_GO_STRAIGHT_TO_COORD 0x71308a0 | 0xB0E190742894A84B TASK::TASK_GO_STRAIGHT_TO_COORD 0x71308a0 | 0xB0E190742894A84B TASK::TASK_GO_STRAIGHT_TO_COORD 0x71308a0 |
| TASK_FOLLOW_NAV_MESH_TO_COORD | 0xB1BB46ECEA2C5862 | 0x7137080 | ja | 0xB1BB46ECEA2C5862 TASK::TASK_FOLLOW_NAV_MESH_TO_COORD 0x7137080 | 0xB1BB46ECEA2C5862 TASK::TASK_FOLLOW_NAV_MESH_TO_COORD 0x7137080 | 0xB1BB46ECEA2C5862 TASK::TASK_FOLLOW_NAV_MESH_TO_COORD 0x7137080 |
| TASK_ENTER_VEHICLE | 0xB92F63573DF1AF55 | 0x6eecbe0 | ja | 0xB92F63573DF1AF55 TASK::TASK_ENTER_VEHICLE 0x6eecbe0 | 0xB92F63573DF1AF55 TASK::TASK_ENTER_VEHICLE 0x6eecbe0 | 0xB92F63573DF1AF55 TASK::TASK_ENTER_VEHICLE 0x6eecbe0 |
| GET_ENTITY_COORDS | 0x6C660BB25792A0F9 | 0x6f5d2e0 | ja | 0x6C660BB25792A0F9 ENTITY::GET_ENTITY_COORDS 0x6f5d2e0 | 0x6C660BB25792A0F9 ENTITY::GET_ENTITY_COORDS 0x6f5d2e0 | 0x6C660BB25792A0F9 ENTITY::GET_ENTITY_COORDS 0x6f5d2e0 |
| REQUEST_MODEL | 0x9DB903CF05D701C5 | 0x70d1e10 | ja | 0x9DB903CF05D701C5 STREAMING::REQUEST_MODEL 0x70d1e10 | 0x9DB903CF05D701C5 STREAMING::REQUEST_MODEL 0x70d1e10 | 0x9DB903CF05D701C5 STREAMING::REQUEST_MODEL 0x70d1e10 |
| PLAYER_PED_ID | — | 0x707c1d0 | ja | — | 0x6471F11FF69D8A77 PLAYER::PLAYER_PED_ID 0x707c1d0 | 0x6471F11FF69D8A77 PLAYER::PLAYER_PED_ID 0x707c1d0 |
| HAS_MODEL_LOADED | — | 0x70d0cd0 | ja | — | 0x622A2E49ED7C4747 STREAMING::HAS_MODEL_LOADED 0x70d0cd0 | 0x622A2E49ED7C4747 STREAMING::HAS_MODEL_LOADED 0x70d0cd0 |
| HAS_MODEL_LOADED | — | 0x70d2750 | nee | — | 0x8D3BF9249A7145EE STREAMING::_REQUEST_MODEL_ASYNC 0x70d2750 | 0x622A2E49ED7C4747 STREAMING::HAS_MODEL_LOADED 0x70d0cd0 |
| GET_MODEL_DIMENSIONS | — | 0x6fc7d40 | ja | — | 0x2FAB58182347222A MISC::GET_MODEL_DIMENSIONS 0x6fc7d40 | 0x2FAB58182347222A MISC::GET_MODEL_DIMENSIONS 0x6fc7d40 |
| ATTACH_ENTITY_TO_ENTITY | — | 0x6f63bb0 | ja | — | 0x54F86920946442C7 ENTITY::ATTACH_ENTITY_TO_ENTITY 0x6f63bb0 | 0x54F86920946442C7 ENTITY::ATTACH_ENTITY_TO_ENTITY 0x6f63bb0 |
| SET_ENTITY_COORDS | — | 0x6f5e540 | ja | — | 0xF9F5FD94F97BC258 ENTITY::SET_ENTITY_COORDS 0x6f5e540 | 0xF9F5FD94F97BC258 ENTITY::SET_ENTITY_COORDS 0x6f5e540 |
| FREEZE_ENTITY_POSITION | — | 0x6f721a0 | nee | — | 0x2142081B5B71B7FE ENTITY::_SET_CARRIABLE_PICKUP_LIGHT 0x6f721a0 | 0x294E68AB82610485 ENTITY::FREEZE_ENTITY_POSITION 0x6f641e0 |

SET_ENTITY_COORDS staat als hex-placeholder in deze handlerlijst. De letterlijke naam ontbreekt zoals in COORDINATION.md regel 81. De koppeling komt van de andere bronnen. De skill meldt op regel 97 een 1 bij 0x70d0cd0 en uitval op 0x70d2750. Beide blijven kandidaat. Dezelfde TSV-naam bij een ander adres bewijst geen werking.

## Consolebewijs

De build vertrouwt de handmatig beoordeelde fragmenten in native_verification_evidence.tsv. Hij controleert het paar, de gekozen naam, de vorm van de verwijzing en de citaatlengte. De oorspronkelijke documenten worden bij een herbouw niet opnieuw ingelezen. Controleer bij wijzigingen elk citaat letterlijk op de vermelde regel en beoordeel het effect opnieuw.

Alleen expliciete bestaande waarnemingen gelden. Er was geen consolecontact. COORDINATION.md regel 49 plaatst de regels eronder op de PS5. Bij GET_ENTITY_TYPE is de naam eenduidig gekoppeld. De freeze-meting betreft de aangegeven handler, zie ook COORDINATION.md regel 372. Deze observaties bewijzen geen volledige signatuur.

| Naam | Hash | Handler | Vindplaats | Letterlijk fragment |
|---|---|---|---|---|
| OBJECT::DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS | 0x0BE8DEC0405B71D0 | 0x701e120 | /path/to/home/projects/openleonida-mcp/COORDINATION.md:53 | - `DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS` (0x701e120) → `0` (nog geen object) |
| ENTITY::FREEZE_ENTITY_POSITION | 0x294E68AB82610485 | 0x6f641e0 | /path/to/home/projects/openleonida-mcp/COORDINATION.md:379 | bevriezen via `0x6f641e0` alleen met de roster-toggle aan; wissen via de gewone spel functie `0x20748c0` (objectpointer). Live: met toggle aan staat de speler op een handmatig geplaatst blok |
| ENTITY::GET_ENTITY_TYPE | 0x5B994B1F68096953 | 0x6f5ba70 | /path/to/home/projects/openleonida-mcp/COORDINATION.md:364 | Kaartlader teruggelezen in het spel (fx14 en fx15):** per rosterentry `GET_ENTITY_TYPE` = 3 en `GET_ENTITY_COORDS` gelijk aan de gevraagde positie |
| PLAYER::PLAYER_PED_ID | 0x6471F11FF69D8A77 | 0x707c1d0 | /path/to/home/projects/openleonida-mcp/COORDINATION.md:51 | - `PLAYER_PED_ID` (0x707c1d0) → twee stabiele slots, identiek bij herhaling |
| ENTITY::GET_ENTITY_COORDS | 0x6C660BB25792A0F9 | 0x6f5d2e0 | /path/to/home/projects/openleonida-mcp/COORDINATION.md:52 | - `GET_ENTITY_COORDS` (0x6f5d2e0) met die slots → plausibele meters |
| PLAYER::GET_PLAYER_WANTED_LEVEL | 0xF6740262543ACD06 | 0x6fb9b40 | /path/to/home/projects/openleonida-mcp/COORDINATION.md:375 | live effectcontroles via MCP (fx16, GTA PID 821).** Wanted (p96): rij 4 "Set wanted stars" op waarde 3 en dan activeren -> `GET_PLAYER_WANTED_LEVEL` (0x6fb9b40) = 3; rij 5 "Clear wanted level" -> 0. |


PLAYER_ID en GET_PED_MAX_HEALTH hebben tegenstrijdige adreslabels (COORDINATION.md regels 50 en 375). GET_MODEL_DIMENSIONS heeft een maatvoorbeeld in de skill op regel 67 zonder expliciete PS5-vermelding bij die meting. Een werkende parameterindeling of een losse 1 is onvoldoende bewijs.

## Joaat

Positieve controles dict = 0x1715cbb7, cped = 0x94821659.

Uit 1654 gesorteerde kale namen in minstens twee bronnen zijn 50 namen getrokken met seed 20261220. Bij aliassen bepaalt de bronprioriteit de hash. Voor 50 is de namespace bekend.

| Vergelijking | Treffers |
|---|---|
| kaal_64 | 0 |
| kaal_laag | 0 |
| kaal_hoog | 0 |
| volledig_64 | 0 |
| volledig_laag | 0 |
| volledig_hoog | 0 |

Geen overeenkomst in deze steekproef. Dit ondersteunt de repo-notitie en identificeert de hashfunctie niet.
