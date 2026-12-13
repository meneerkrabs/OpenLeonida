# Review stuurberekening `koersinput.py` + `stuurproef225.json`

Offline gedaan. Geen console, deploy, geheugenonderzoek of codewijziging. De enige schrijfactie is dit bestand.
Wel gebouwd en gebruikt: `LeonidaMenu/src/ship_steer.c` + `ship_bridge.c` als tijdelijke dylib in `$TMPDIR`, voor `bridge_drive_drawable`.

## Wat is wat

| Laag | Status |
|---|---|
| **Simulatie (Mac)**: `Pilot.step/targets`, `heading`, `speed`, `predicted_targets`, `command_pivot` | Berekening. Geen romp is verplaatst. |
| **PS5 (echt gemeten)**: `sit_edge`/`stand_edge` (knop), `lx/ly`-samples uit Remote Play, `yaw_readback` (speler), zitcontrole `seat_before_after` | Alleen invoer en spelerstatus. Geen rompposities. |

`stuurproef225.json` bevat zelf geen enkele gemeten rompcoördinaat. Alle waarden in `predicted_targets` zijn uitvoer van `Pilot.targets()`. De bestandsnaam `stuurproef` en de sleutel `commands` kunnen de indruk wekken van een rompproef. Het is bewijs van stickinvoer plus een zelfberekende pose.
Het eigen `scope`-veld zegt dit wel ("no hull movement"), maar de sleutelnamen `predicted_targets` / `stopped` / `save` suggereren meer.

## Reproductie (lokaal)

- `python3 -m unittest test_hull_commands` (met `HELM_LIB` = zelfgebouwde dylib): **OK**. Deze test leest alleen `stuurproef203.json`, niet `…225.json`.
- Eigen replay van alle 3 commando's uit `stuurproef225.json` met `Pilot.step`:
  - Koers wijkt max. 0,0005° af en snelheid max. 1e-4 m/s.
  - `predicted_targets` wijken max. 0,0007 m af.
  - De afwijking komt door de 4-decimaal afgeronde tijden in het log.
  - `command_pivot` == `Pilot.origin` == gemiddelde van de boeg- en achtersteven-origin, `[333.78, -287.58, 8.486]`.
- De berekening is dus intern consistent en reproduceerbaar. De bevindingen hieronder gaan over de aannames, niet over rekenfouten.

## Koersconventie — consistent, met één vooraf-zwakke plek

- `ship_steer.h`: 0 = +Y, 90 = +X, met de klok mee. Gecontroleerd: boeg→achtersteven-peiling uit `midden203.json` is **285,00001°**. Dat klopt met `bearing() = pose.heading + 90 = 285` bij `heading = 195`.
- Rechterstick (x>0) geeft koers omhoog (282,30 → 284,75). Dat is met de klok mee en consistent met de rotatie in `targets()` (`a = 195 − heading`).
- Er zijn drie conventies in omloop: mesh-yaw 195° cw, bridge-koers +90 = 285° cw, speler-yaw 75° (`yaw_request` 1,309 rad). De laatste staat nergens in de code onderbouwd.
  - 75° en 285° komen uit de vergelijking 165 ccw / 195 cw in `ship_bridge.c`.
  - Dat het spelerzicht (`yaw_readback` z=1,30899692) daadwerkelijk naar de boeg wijst, is nergens gemeten. De readback bewijst alleen dat de waarde is gezet.
- **Fout (klein)**: `bearing()` en `step()` hebben geen eigen documentatie over de +90-offset. Die zit verstopt in de C-functie (`helm.heading += 90`). Op de PS5 is het hemellichaam/ kompas niet vergeleken met de berekende peiling.

## Eenheden

- Stick: ruwe ±32768 → alleen drempel `|v|>7000` (digitaal). Replay met stickwaarden 8000, 21299 en 32767 geeft identiek 288,4992° na 9 stappen.
  - **Fout**: `stuurproef225.json` suggereert met `-.65,-.7` / `.8` analoge sturing. De berekening is volledig binair; de grootte wordt genegeerd.
- Snelheid in m/s, begrensd op [-1, 2]. Een cruiseschip van 256,7 m met 2 m/s (≈ 3,9 kn) en **12°/s draaisnelheid** is niet fysiek: bij vol roer zwiept de boeg met **≈ 27 m/s** zijwaarts.
  - Dat is een parameter van het hostmodel (`6° per m`), niet gemeten. De 225-log zegt hier niets over.
  - Over 1,05 s draait het model ~2,7°, in lijn met het log.
- Snelheid ligt in het log één sample achter: eerste sample is `speed 0` terwijl de stick al vol staat.
- Tijd: `now-last` is monotonic seconden. De `age_ms <= ms+100` check laat stick-staten tot 1150 ms oud door. Dat is geen versheidscontrole, het is bijna altijd waar.
  - Samples komen met ~0,10–0,12 s tussenpozen (rp_controller-latency), niet met de 45 ms slaap.
  - Dt wordt wel gemeten, dus de integratie klopt, maar de resolutie is grof.

## Pivot — **hoofdfout**

- `Pilot.origin` = gemiddelde van de **model-origins** van `cruise_hull_bow` en `cruise_hull_stern` (de code zegt zelf "provisional"). Er is niet gemeten dat dit het draaipunt van het schip is, noch het zwaartepunt, noch het midden van de romp (origin ≠ geometrisch midden).
- Het helmpunt (221,01, -255,52) ligt **117,2 m** van dit pivot. Bij draaien met het model beweegt het helmpunt mee:

  | Commando | Berekende helm-verplaatsing | Speler in log |
  |---|---|---|
  | 1 | 5,56 m | blijft op `[221.01, -255.52]` |
  | 2 | 1,01 m | idem |
  | 3 | 0,73 m | idem |

  De speler wordt bevroren (`Freeze position`) en `valid()` toetst afstand tot een **vaste** `m.helm` (<0,45 m). Zou de romp echt bewegen, dan zou de speler niet meebewegen en `valid()` onterecht kloppen of juist afbreken. Het is onbewezen dat speler en romp consistent blijven; dit is alleen veilig omdat de romp niet beweegt.
- `bind_geometry` accepteert elke twee `cruise_hull_*` punten met horizontale afstand ≥ 1 m en controleert niet of ze bij elkaar horen (naamhash/volgorde). `midden203.json` heeft ook `cruise_hull_base_bow/stern` en `cruise_bridge*`. Welke twee de as vormen, is een keuze.
- Het pivot is 2D (x/y); z wordt vastgehouden. Rol/stampen bestaan niet. OK voor een kadeproef, maar het moet worden benoemd.

## Stationaire kade — test is tautologisch

- `targets()` transformeert alleen sleutels die met `cruise_` beginnen. Alles anders (o.a. `po_01_pedbridge_legs_b`) wordt ongewijzigd teruggegeven.
  - `test_hull_commands.py` asserteert `t[pier]==initial[pier]` en dat de rompspan gelijk blijft. Dat volgt uit de code, niet uit een meting: de test kan niet falen en bewijst niets over de kade.
  - Ook de rigiditeit (span 256,678 m) is een eigenschap van de rotatie.
- Er is **één** kadepunt, niet twee. `hull_validator.py` vereist twee vaste kadepunten A en B plus een bron `ps5_console`. Dit materiaal heeft geen A/B en geen rompmeting en kan de validator niet passeren. Het mag dus niet als consolebewijs gelden.
- Dat `po_01_pedbridge_legs_b` de kade is, staat nergens. Het is de naam van een voetgangersbrug-poot. Hij ligt 32,6 m dwars en 51,9 m langs vanaf de boeg ten opzichte van de romp-as, op z=4,08.
- Simulatie-doorsnijding: bij 20 s hard roer komt de berekende romp-as tot **0,41 m** van dat punt. Er is geen botsing/kadecontrole in `Pilot`. De bijbehorende simulatie zou dus door de kade gaan zonder dat iets het afvangt.
- Het slotstuk: `Pilot.pose` blijft tussen commando's staan. Alleen `speed` wordt gereset. Commando 2 start op 282,296° (einde commando 1), niet op 285°.
  - Het log vermeldt dat niet. `predicted_targets` zijn cumulatief, geen onafhankelijke proeven.
  - De uiteindelijke koers (284,754°) wijkt af van het berth (285°), terwijl `restored: true` en `off: true` een volledige reset suggereren. Die gaan over speler/instellingen, niet over de Pilot.

## Overige opmerkingen

- `bridge_drive_drawable` en `Pilot.step` zijn gelijk (replay bevestigt). `bridge_drive` verwerpt `blocked != 0` en `occupied != wheel`. In `step()` is `blocked` altijd 0 — er wordt dus geen obstakel-/kadeblokkade doorgegeven.
- `seat_before_after: true` is hardcoded in het log (`dict(... seat_before_after=True ...)`) nadat `valid()` vóór de sample liep. Het is niet per sample gemeten tijdens het commando.
- `entry` z = 37,78 terwijl de proefstart 37,83 vraagt: kleine afwijking, geen gevolg.
- Bij de `stuurproef225.json`-sessie (206, ref `run-20261212-194351`) hoort `ref`/`session` bij dit log; in `midden203.json` zit sessie 203. De geometrie is dus uit een eerdere sessie gebruikt; dat is geen meting van sessie 206.

## Conclusie

- **Simulatie**: rekenkundig correct en reproduceerbaar; koersconventie (285° cw) klopt met de geometrie.
- **Fouten / ontbrekend bewijs**:
  1. Pivot is aangenomen (gemiddelde origins), niet gemeten; 117 m van het helmpunt.
  2. Stick wordt digitaal verwerkt, ook al lijkt het log analoog.
  3. Kadetest is tautologisch (kade wordt nooit getransformeerd); één kadepunt, geen A/B, niet bewezen dat het de kade is.
  4. Pose cumuleert tussen commando's en wordt niet gelogd/gereset.
  5. Fysieke parameters (12°/s, 2 m/s, 27 m/s boegzwaai) zijn modelaannames.
  6. `age_ms`-filter is geen versheidscontrole.
- **PS5**: alleen stick-invoer, knop-edges en zitcontrole zijn gemeten. Er is geen rompbeweging, geen kadebehoud en geen peiling gemeten. Geen enkele bewering "romp stuurt" of "kade stilstaand" is door `stuurproef225.json` gedekt.
