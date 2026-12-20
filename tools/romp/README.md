# tools/romp: VISE-oplevering van 20-12-2026 (offline)

Drie opleveringen van de gtavi-ports-sessie op de mini (`~/projects/gtavi-ports/from-openleonida/`), hier samengebracht zodat de voortgangscron ze meeneemt. Alles is offline gemaakt. De README van de deck-plugin meldt hosttests (43 testgevallen, 15.655 controles) en de adapter heeft `verify_report.txt`; die zijn bij het overzetten naar deze repo niet opnieuw uitgevoerd. Alleen de native-tabel is herbouwd en kwam byte-identiek terug. Er is **geen consolecontact** geweest: niets hiervan is op de PS5 geladen of gemeten.

| Map | Bestanden | Inhoud | Bouwen en testen |
|---|---:|---|---|
| `sdk-deck-plugin/` | 17 | C11-plugin voor de VISE-runtime: loopraster (vloervenster), plaatbeweging per tick en plaatwissel | `./build_host.sh`, `./build_ps5.sh` (README: 43 testgevallen, 15.655 controles op de host) |
| `sdk-native-backend/` | 10 | Adapter van VISE-nativehash naar PS5-handleradres (max. 8 slots, synchroon op de script-tick), met `verify.py` en `verify_report.txt` | `./build_host.sh`, `./build_ps5.sh` |
| `sdk-native-table/` | 10 | `build_table.py` en `data/`: offline native-tabel (6.831 hashes), zie `docs/native-table-status.md` | `python3 build_table.py` |
| `runtime/` | 5 | Referentiekopie van de PS5-VISE-hostruntime (`ps5_vise_host.c` en `.h`) met hosttest | `./build_host.sh` |

## Niet meegenomen (staat op de mini)
Bewust weggelaten: `build/`, `.omx/`, logs, `events*.jsonl`, prompts en run-scripts van de Codex-runs, en de invoer/referenties:
- `sdk-deck-plugin/ref/` (VISE-SDK-headers, 3 PandaMart-bronbestanden, `design-out2.md`; versies in `ref.sha`)
- `sdk-native-backend/vendor/` en `in/` (VISE-SDK-headers; `in/` is dezelfde runtime als `runtime/`)
- `sdk-native-table/inputs/gta6_natives.json` en `natives.1.0.2.1.json` (checksums in `inputs/SHA256SUMS`) en `inputs/native_handlers.tsv` (gelijk aan `tools/game/native_handlers.tsv`)

De buildscripts verwachten `ref/` en `vendor/`. Kopieer die terug van de mini of geef de paden mee (bijvoorbeeld `PS5_RUNTIME=tools/romp/runtime` en `VISE_INC=<pad naar VISE sdk/include>` voor de deck-plugin).

## Native-tabel herbouwen
```sh
cd tools/romp/sdk-native-table
mkdir -p inputs && cp ../../game/native_handlers.tsv inputs/
# gta6_natives.json en natives.1.0.2.1.json van de mini naar inputs/ kopieren
(cd inputs && shasum -a 256 -c SHA256SUMS) && python3 build_table.py
```
De herbouw is gecontroleerd (Python 3.9.6): `data/` komt byte-identiek terug. Verandert `tools/game/native_handlers.tsv`, dan moet de tabel opnieuw gebouwd worden.

## Let op
- Paden zijn gesaneerd naar `/path/to/home`. `sdk-native-backend/verify.py` heeft bovenin `W` en `S` met zulke paden: pas ze aan voor eigen gebruik.
- Licenties: zie `docs/licentie-note.md`. `sdk-deck-plugin/src/deck_floor_window.inc`, `tests/floor_window_expect.inc` en `tools/window_ascii.txt` zijn afgeleid van PandaMart (`shipwalkmap.rs`; volgens het patroon `apps/larp/src/ship*.rs` in PandaMarts NOTICE een MIT-bestand, niet verder nagelopen); de data van `sdk-native-table` bevat namen en RVA's uit VISE (MIT). Niet publiceren voordat de punten in de licentie-note zijn afgehandeld.
