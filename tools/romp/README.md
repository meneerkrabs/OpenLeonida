# tools/romp: VISE-oplevering, eindtoestand 20-12-2026 (offline)

Alle eindonderdelen van de gtavi-ports-sessie op de mini (`~/projects/gtavi-ports/from-openleonida/`), hier bijeengebracht zodat de voortgangscron ze meeneemt. Alles is offline gemaakt; er is **geen consolecontact** geweest: niets hiervan is op de PS5 geladen of gemeten. De hosttests zijn op de eindtoestand opnieuw gedraaid; de cijfers staan hieronder en in `sdk-sluitstuk/logs/resultaten.txt`.

## Eindcijfers

| Onderdeel | Resultaat |
|---|---|
| Menubuild (`PADTICK=1 TICKDIV=10 VISE=1` + `-DOL_VISE_ON=1`) | 2.469.600 bytes, sha256 `baf4b8695f63124f7a96d090a150ccdccd401efd8680aa45da2ab08caa5eee57`, 0 undefined, 4 warnings |
| `g_viseOn` | sectie `.data`, symbool `0x21f638`, 4 bytes, waarde 1 (`01 00 00 00`) |
| Loader (`NOPATCH=1 LOCKHOOK=1`) | 2.624.104 bytes, sha256 `9bb0039c9e923317bca8b3e71d12c3898cb262830daa36e2d642594495bd3523` |
| Blobcheck | rc 0 `GELIJK`, blob op offset `0x1c100` (2.469.600 bytes) |
| Loader-buildregel/lock hook | strings `loader build %s %s, pid %d, flags: BRIDGE NOPATCH LOCKHOOK` en `lock hook geplaatst`; bron `main.c:962-999`, `LOG` r. 996 |
| integratie2 (sdk-plugin2) | 33.868/33.868 integratie, 7.338/7.338 multi, 68/68 shim, 44 deckgevallen met 20.583 controles, 12/12 mutaties, 13 runtime- en 273 backendcontroles |
| sdk-integratie | 33.868/33.868 integratie, 48 deckgevallen met 20.592 controles, 8/8 mutaties, 13 runtime- en 273 backendcontroles |
| Eigen dek-14-kaart | 3.076 bytes, sha256 `6f84ea07e38a7e2f4f73fba67a3f6178aa6d64291213dd13a9acea3d46370052`; 0 legacy-hashmatches in 4.062 bestanden |

## Inhoud

| Map | Bestanden | Inhoud | Bouwen en testen |
|---|---:|---|---|
| `sdk-integratie/` | 41 | VISE-SDK-integratie in het menu (runtime, adapter, glue, tests, tools, vendor) met de eigen dek-14-kaart | `./build_host.sh`, `./tests/mutation_check.sh` |
| `sdk-deck-plugin/` | 13 | Deck-plugin met ops 49/50/plaatsing (`deck_sample`, `deck_probe`, `deck_place`) en de eigen dek-14-kaart; README: 73 testgevallen, 20.937 controles, object 26.176 bytes | `./build_host.sh`, `./build_ps5.sh` |
| `sdk-plugin2/` | 49 | Twee-plugin-integratie (integratie2: deck + halfhp) met de eigen dek-14-kaart | `./build_host.sh`, `./tests/mutation_check.sh` |
| `sdk-sluitstuk/` | 44 | `README-sluitstuk.md` en `logs/`: resultaten.txt, menu-proof.log (g_viseOn-bewijs), loader-build.log, loader-lockhook.log, blobcheck.log, host- en mutatielogs, menu-tests | niet bouwen; naslag en bewijs |
| `menu-vise-integratie/` | 5 | Menu-kant: `LeonidaMenu/src/vise/vise_glue.c/.h`, `menu-vise.patch`, hosttest en runner | `sh tests/run_glue.sh` (in de workmap met `../deck-plugin` en `../sdk-integratie`) |
| `runtime/` | 5 | Referentiekopie van de PS5-VISE-hostruntime met hosttest | `./build_host.sh` |
| `sdk-native-backend/` | 10 | Adapter van VISE-nativehash naar PS5-handleradres (max. 16 slots) met `verify.py` en `verify_report.txt` | `./build_host.sh`, `./build_ps5.sh` |
| `sdk-native-table/` | 10 | `build_table.py` en `data/`: offline native-tabel, zie `docs/native-table-status.md` | `python3 build_table.py` |

## Herhalen

```sh
export MENU_SRC="$(cd ../.. && pwd)"          # repo-root met LeonidaMenu/src (native_call.c, natives.h)
export PS5_PAYLOAD_SDK="$HOME/ps5-payload-sdk-install"
export LLVM_CONFIG=/opt/homebrew/opt/llvm@22/bin/llvm-config
( cd sdk-plugin2 && ./build_host.sh && ./tests/mutation_check.sh )
( cd sdk-integratie && ./build_host.sh && ./tests/mutation_check.sh )
```

De PS5-builds gebruiken de SDK onder `$PS5_PAYLOAD_SDK` (op de mini `~/ps5-payload-sdk-install`). De menu- en loaderbouw staan in `sdk-sluitstuk/README-sluitstuk.md`; de menu-ELF's zelf zijn niet in deze repo opgenomen (geen binaries).

## Niet meegenomen

Bewust weggelaten: `build/`, `.omx/`, ELF's, logs van de Codex-runs (`events*.jsonl`, prompts, run-scripts), en de invoer/referenties:
- `sdk-deck-plugin/ref/` en `sdk-deck-plugin/legacy-pandamart/` (VISE-SDK-headers, PandaMart-bronnen, oude vloerdata; oude versies in `ref.sha` op de mini)
- `sdk-integratie/`, `sdk-plugin2/` en `menu-vise-integratie/` zonder hun `build/` en zonder `legacy-pandamart/` of `ref/pandamart/`
- `sdk-native-table/inputs/` op de twee grote JSON-bronnen na (zie `inputs/SHA256SUMS` en `docs/native-table-status.md`)

De README's van `sdk-integratie` en `sdk-sluitstuk` verwijzen naar `../artifacts-prod/`, `../menu-orig-ref/` en `../verificatie/` op de mini; die bewijsbestanden staan daar, niet in deze repo. De buildscripts van de deck-plugin verwachten `ref/` (VISE-headers en runtime); kopieer die terug van de mini of geef `PS5_RUNTIME` en `VISE_INC` mee.

## Let op

- Paden zijn gesaneerd: `/Users/sander` is vervangen door `/path/to/home` (o.a. in `sdk-integratie/data/native_table.tsv`, `sdk-plugin2/data/native_table.tsv` en de logs).
- Licenties: zie `docs/licentie-note.md`. De eigen dek-14-kaart (`sdk-deck-plugin`, `sdk-integratie`, `sdk-plugin2`) komt uit sessie 195 en is geen PandaMart-data meer. De repo blijft privé zolang de open punten in de licentie-note niet zijn afgehandeld.

## Native-tabel herbouwen

```sh
cd sdk-native-table
mkdir -p inputs && cp ../../game/native_handlers.tsv inputs/
# gta6_natives.json en natives.1.0.2.1.json van de mini naar inputs/ kopieren
(cd inputs && shasum -a 256 -c SHA256SUMS) && python3 build_table.py
```
De herbouw is gecontroleerd (Python 3.9.6): `data/` komt byte-identiek terug. Verandert `tools/game/native_handlers.tsv`, dan moet de tabel opnieuw gebouwd worden.
