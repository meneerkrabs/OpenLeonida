# Originele blauwe stuurhutvloer: offline review

Bron: alleen bestaande bestanden. Er is niets op de console gedraaid en er is geen geheugen onderzocht.

- Metingen: `docs/metingen/blue213T1.json`, `blue214center.json`, `blue214helm.json`, `blue218ahead.json`, `blue218-heading-check.json`.
- Aanvullend: `blue216ahead/mid/last.json`, `blue217other/port.json`, `blue205.json`, `bluecheck205.json`.
- Mesh-voorstel: `tools/cruise_evidence/floor/vloer_testpunten.json` en `.py`. Dat voorstel is zelf **niet** de originele vloer (zie onder).
- Bridgecode: `LeonidaMenu/src/ship_bridge.c` en `tests/ship_bridge_test.c`. Daar staat geen blauwe-vloergeometrie in, alleen het algoritme `bridge_surface` / `bridge_sweep` op een meegegeven mesh.

Alle blue213/214/216/217/218-runs: sessie 206, "noclip setup only, free release without map", `maps=state=idle total=0`. Er stond dus geen eigen kaart of hulpobject. Elke run eindigde met `save_equals_post_restart=true` en dezelfde back-positie `221.01,-255.52,34.81`.

## 1. Gemeten positie en hoogte

De positie is de speler-root in wereldcoördinaten. De speler hing eerst op doelhoogte (`path`) en werd daarna vrijgelaten (`released`, 3 samples).

| Run | Doel xy | Hoverhoogte (laatste path-z) | Released (eindwaarde) | Uitkomst |
|---|---|---|---|---|
| blue213T1 | 215.785, -260.364 | 31.96 | 215.79, -260.36, **31.81** | steun |
| blue213T1 walk | 215.34,-261.97 → 215.37,-263.52 → 215.57,-265.06 | | z 31.80 bij alle drie | steun tijdens lopen (3 stappen van ~1.55 m) |
| blue216last | 217.54, -259.21 | 31.97 | **31.80** | steun |
| blue216mid | 217.77, -258.965 | 31.97 | **31.80** | steun |
| blue217other | 217.131, -256.612 | 31.96 | **31.81** | steun |
| blue216ahead | 218.0, -258.72 | 31.96 | 219.54, -258.46, **16.79** | val, stabiel op 16.79 |
| blue218ahead | 218.0, -258.72 | **32.74** (bewust hoger) | 220.05, -258.79, **16.79** | val, stabiel op 16.79 |
| blue214helm | 221.01, -255.516 | 32.0 | 220.79, -255.58, **16.79** | val, stabiel op 16.79 |
| blue214center | 225.889, -260.125 | 32.0 | 225.81, -259.97, -3.3 (loopt op uit -4.31) | val door tot ~-4 en verder; idle -0.13 |
| blue217port | 220.496, -269.169 | 31.9 | 220.69, -269.2, -3.79 | val, ook ~-4 |

Wat hieruit volgt, direct uit de data:

- **Rusthoogte speler-root op de steun: 31.80–31.81 m**, herhaald op 5 plekken en op 4 sessies, dus stabiel binnen 0.01 m.
- Alle steunpunten liggen in het wereldbereik x 215.34–217.77, y -265.06 tot -256.61. Alle val-punten hebben x ≥ 218.0.
- De uitkomsten verschillen bij naburige startpunten. De proeven sluiten afglijden of een effect van de loslaathoogte niet uit.
- Er zijn twee valniveaus: 16.79 (een lager oppervlak, voor helm en x≈218–221) en ~-4 (geen oppervlak, voor center en port).

## 2. Vergelijking met het mesh-voorstel (94 driehoeken, yaw 165° CCW = koers 195° CW)

Hergerekend met dezelfde formule als `vloer_testpunten.py` (inverse van `ship_transform_point`, origin 228.602295, -260.785034, 31.912552).

| Punt | Lokaal x,y (m) | Driehoek | Gemeten |
|---|---|---|---|
| 213 steun | 12.49, 2.91 | 59 | steun |
| 216last | 11.09, 1.34 | 59 | steun |
| 216mid | 10.94, 1.04 | 59 | steun |
| 217other | 12.16, -1.06 | 58 | steun |
| 213 walk-eind | 11.48, 7.50 | 66 | steun |
| **218 / 216ahead** | 10.78, 0.75 | **59** | **val** |
| 214helm | 8.70, -3.12 | 44 | val |
| 214center | 2.79, 0.06 | 47 (0.90 m van de rand) | val |
| 217port | 5.66, 10.20 | 55 | val |

- De yaw 165° CCW-projectie in `blue218-heading-check.json` bevestigt dit: alle 8 punten liggen binnen het mesh.
- **Driehoek 59 bevat zowel steunpunten als een valpunt** (218). Het mesh-voorstel voorspelt daar overal vlakke vloer. Dat is gemeten niet zo.
- Het mesh voorspelt vloer onder helm, center en port (driehoeken 44, 47, 55). Gemeten viel de speler daar door.
- Yaw 195° CCW (de verkeerde richting) werkt niet: dan valt 213 walk-eind en 217other-lijn deels buiten het mesh, en de bbox past niet. Yaw 15° en 345° leveren overal "buiten mesh" op. 165° blijft de enige consistente oriëntatie voor het *voorstel*, maar dat zegt niets over de *originele* vloer.
- `distance_to_nearest_triangle_edge` in het heading-check-bestand is de afstand tot de dichtstbijzijnde driehoeksrand, ook interne randen. Het is dus geen afstand tot de buitenrand en geen bewijs voor ondersteuning. Dat bestand zegt zelf "not collision attribution".

Hoogte: mesh-top ligt op wereld-z 30.6288 (blue205 `mesh_z` 30.62890, vloer 30.6279–30.6293). Gemeten speler-root rust op 31.80–31.81. Verschil ≈ 1.17 m. Dit is **niet** als offset bewezen: er is geen kalibratie van root-tot-voet op bekend, vlakke grond in deze meetreeks.

## 3. Wel bewezen

1. Onder de originele (kaartloze) wereld staat op minstens vijf punten in x 215.3–217.8, y -265.1…-256.6 iets dat de speler draagt, op root-z 31.80–31.81 (hoogte vast binnen 0.01 m).
2. Een speler die zich op x ≥ 218.0 bevindt (4 punten: 218.0,-258.72 tweemaal; 221.0,-255.5; 225.9,-260.1; en 220.5,-269.2) valt door tot 16.79 of ~-4. Hoogte 31.9–32.74 maakt voor 218.0,-258.72 niets uit.
3. De startpunten liggen circa 0,33 m uiteen. Dat begrenst de rand niet: in blue218ahead verschuift de speler van x=218,00 naar 220,05 vóór de eerste meting na loslaten. De horizontale positie bij passage van vloerhoogte ontbreekt.
4. Het mesh-voorstel is in zijn huidige vorm **niet** de gemeten collisionvloer, want driehoek 59 en de driehoeken 44/47/55 worden gemeten tegengesproken.
5. Lopen over de steun werkt over minstens 3 m langs y (215.34,-261.97 → 215.57,-265.06) zonder hoogteverandering (31.80).

## 4. Niet bewezen

- De vorm, oriëntatie en lengte van de rand tussen steun en val. Zeker één punt per zijde is niet genoeg voor een lijn.
- Of het draagvlak de *blauwe stuurhutvloer* zelf is, of een ander collisionelement (rand van romp, tussenwand, trap, stuk gang) dat toevallig op 31.8 ligt. De blauwe materiaalvloer is nooit gekoppeld aan deze collision (`original_blue_material_verified=false`).
- Of de "val" bij helm/center/port echt ontbrekende vloer is, of een late collisionlaad/streaming-effect. De waarde 16.79 is hetzelfde bij 3 runs, wat tegen toeval pleit. -4 komt uit twee onafhankelijke runs. Toch is er geen herhaling per punt buiten 218.0,-258.72.
- De rooffset tussen spelerroot (31.80) en vloeroppervlak (≈30.63 uit mesh, 30.8 bij een gangbare ~1.0 m ped-offset). Elke waarde tussen 30.6 en 30.8 is dus mogelijk. Gebruik root-z, niet vloer-z, als er geen kalibratie is.
- De veronderstelling dat de vloer een enkelvoudige hoogte heeft. Alleen 31.80/31.81 is waargenomen op een smalle strook.
- De koersrichting van de originele vloer (195° CW / 165° CCW is alleen de oriëntatie van het voorstel). Zie `ship_bridge.c` commentaar: "world yaw 165 CCW = mesh 195 CW = bow bearing 285 CW". Dat is code voor het *voorstelmesh*.
- Of de randpositie afhankelijk is van het schip, de scene, of de laadstatus. Alle metingen zijn bij dezelfde ligplaats.

## 5. Onderscheidende toets zonder hulpobject

Doel: zien of de steunrand (a) een wereld-uitgelijnde lijn is, (b) een lijn onder 15° die het gedraaide stuurhutmesh volgt, of (c) iets anders (puntvormig, rondom, dynamisch). Dat splitst "originele blauwe vloer" van "willekeurige andere collision".

Methode: dezelfde als blue213–218 (noclip alleen voor positioneren, vrijlaten zonder kaart, `maps total=0`). Geen prop, geen map-object, geen geheugenpatch. Alleen opnieuw dezelfde lees- en loggeluiden, met herhaalde positie.

Stappen:

1. **Herhaling (determinisme)**: 217.77,-258.965 en 218.0,-258.72 elk 3× opnieuw, steeds met een verse start. Verwacht steun en val. Als dit wisselt, is alles hieronder zinloos (streaming of timing).
2. **Bisectie over de rand**, op drie y-waarden: -256.6, -258.9, -262.0 (en optioneel -265.0). Neem x in stappen van 0.05 m, startend bij het laatst bekende steun/val-paar, tot ≤0.05 m breed. Per punt twee releases (hoover 31.96 en 32.74).
3. Noteer de drie (of vier) randposities `x_edge(y)`.

Voorspellingen:

| Hypothese | `x_edge(y)` |
|---|---|
| (a) wereld-uitgelijnde rand | vrijwel constant ≈ 217.9, helling < 0.05 m over 8 m |
| (b) rand volgt het 165°-gedraaide mesh | helling dx/dy ≈ 0.27 (≈ 15°): ~0.7 m verschuiving tussen y -256.6 en y -259, ~1.4 m tot y -262 |
| (c) geen rechte rand (punt of rond) | niet-monotoon of niet passend op een lijn |

Aanvullende, goedkope controle op "is dit de blauwe vloer": laat de speler op 217.0,-261.0 los (ruim binnen het gemeten steungebied). Loop daarna in kleine stappen (0.5 m) in lokale +x-richting (-0.966, +0.259 wereld) tot de val. Als de rand daar op ≈ 217.3 ligt, past dat bij hypothese (b). Dat is tevens een onafhankelijke controle zonder dezelfde punten opnieuw te gebruiken.

Interpretatie:
- (a) of (b) met hoogte constant 31.80 ±0.01: dan is er een rechte rand met bekende oriëntatie, genoeg voor een nieuw mesh-voorstel.
- (b) alleen bij een mesh dat de vloer bevat als rand: dan is het voorstelmesh voor deze rand mogelijk goed, maar de binnenste driehoeken (44/47/55) zijn en blijven gemeten onjuist, want ze vallen door.
- (c): conclusie "niet de blauwe vloer".

Beperking: dit blijft een console-meting. Dit document voert hem niet uit.

## 6. Conclusie

De originele collision draagt de speler op root-z 31.80–31.81 in een strook x ≤ 217.77, maar niet op x ≥ 218.0. De geometrie die als blauwe vloer is voorgesteld (94 driehoeken) wordt door de metingen tegengesproken en mag niet als bewezen gelden. Bewezen is alleen: steunpunten, hoogte, en een overgang binnen 0.33 m. Randvorm en identiteit van het element zijn open; de toets hierboven beslist dat zonder hulpobject.
