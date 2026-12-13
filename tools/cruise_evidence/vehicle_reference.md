# Voertuigarchitectuur: Flatdeck versus passagiersvliegtuig (JET / Jet2)

Status: offline bronanalyse van bestaande PS5-meetbestanden. Er is niets gemeten, gedeployd of op de console gedaan; geen geheugenonderzoek. Alle paden zijn relatief aan `docs/metingen/` in deze repo, tenzij anders vermeld.
Bronnen: de JSON-bestanden hieronder en `/path/to/home/projects/gta6-cruiseschipmod/README.md`.

## 1. Kernconclusie (voorzichtig)

- **Flatdeck** is gemeten als `boat=1` met een groot, boot-achtig volume (15,9 × 61,1 × 11,8 m). Er is **één meting** (`flatpair205.json`) waarin de speler na neerzetten op/bij een bewegend Flatdeck-slot `on_vehicle=1` kreeg en lokaal vrijwel stil bleef staan. Dat is een aanwijzing voor "meegevoerd dek", geen bewijs.
- **JET / Jet2** zijn alleen als **model** gemeten (afmetingen, streaming, seats). Er is **geen enkele gedragsmeting** met een speler op of in een vliegtuig. Een passagiersvloer is niet aangetoond: de modelnamen voor vloer/interieur (`jet_walkway_floor*`, `*_interior_bounds`) zijn ongeldig.
- De yachtmod-README zegt zelf: *"geen in het spel geverifieerde PS5-mod"* en *"exacte plaatsing op het schip in de spelwereld is niet bevestigd"*. Die README levert dus géén voertuigbewijs, alleen ontwerpmaten van de eigen stuurhut.

## 2. Bewijsmatrix

Legenda: **G** = geverifieerd in bronbestand, **B** = beperkt/aanwijzing, **—** = niet gemeten.

| # | Kenmerk | Flatdeck | JET / Jet2 | Status | Bron |
|---|---|---|---|---|---|
| 1 | Modelhash | `0xc5bd523449a93c6f` | JET `0x719e595bd68e4625`; Jet2 `0xc4b9356855245200` | G | `bootreferentie204.json`; `vliegtuig/afmetingen-233750.json` |
| 2 | Is voertuig / boot (native) | boat=1 | JET: vehicle=1, boat=0; Jet2: vehicle=1, boat=0 | G (Flatdeck: boat; Flatdeck-vehicle-vlag niet in `voertuigklasse203.json`) | `bootreferentie204.json`; `voertuigklasse203.json` |
| 3 | Lokale bounds / afmeting (m) | min (−7,92; −31,18; −2,61) max (7,95; 29,89; 9,20); extent 15,872 × 61,07 × 11,812 | JET extent 66,276 × 72,412 × 19,451; Jet2 44,082 × 47,131 × 15,163 | G (alleen modelbounds) | `bootreferentie204.json`; `vliegtuig/afmetingen-233750.json` |
| 4 | Stoelen volgens modelmetadata | 1 | JET 2; Jet2 2 | G, maar alleen metadata; geen passagiersstoelen | `vliegtuig/stoelcapaciteit205.json` |
| 5 | Model geladen/streambaar | loaded=1 | JET loaded 1 (`stoelcapaciteit205`/`voertuigklasse203`), maar 0 in `streaming-236714.json`; Jet2 wisselend (0/1) | G, instabiel tussen sessies | `vliegtuig/stoelcapaciteit205.json`; `vliegtuig/streaming-236714.json`; `voertuigklasse203.json` |
| 6 | Entiteit in pool gevonden | slot 121 (`referentiepool204.json`), 226 (`board204.json`), 559/560 (`flatcourse204.json`, `flatpair205.json`), 318 (`flatpier205.json`, `flatrest205.json`), 23/122 (`passageC205.json`) | JET: slot −1, model 0 (niet gevonden); Jet2: slot 327 (`pool-239837.json`) en 307 (`jet2-241416.json`) | G; slotnummer ≠ uniek voertuig-ID en wisselt per run | genoemde bestanden |
| 7 | Beweegt zonder speler | Ja: 5,3–5,5 m/s over 8 s, slot 318/559 | Jet2: ≈3082 m horizontaal over 4 positie-samples (ticks 242041→242863), dz −3,34 m; fysiek onwaarschijnlijk, mogelijk geen echte voertuigbeweging | G voor beweging; Jet2-snelheid niet omgerekend (ticks ≠ seconden, niet gevalideerd) | `flat205.json`, `flatpier205.json`, `flatrest205.json`; `vliegtuig/jet2-241416.json` |
| 8 | Looprichting = voertuig-as | Dot-product eindbasis met reisrichting ≈ (0,00; 1,00): lokale Y is reisrichting | — | B: vier vensters, zelfde model-slot, geen uniek ID; niet passagier of cruise-romp | `flatdeck-assen205.json` |
| 9 | Speler meegevoerd (`on_vehicle`) | `flatpair205.json`: drop/idle/walk alle `on_vehicle=1`, `sitting=0`; lokaal ≈ (−0,35; −5,2; 5,2) in drie fasen, speler ~2,1–2,3 m/s mee met voertuig (2,27 m/s) | — | B: 1 run, 3 samples, `clip_off=true` (spelerscollision uit, exacte betekenis niet vastgelegd in bestand) | `flatpair205.json` |
| 10 | Landing op Flatdeck zonder meevoeren | `flat205.json`: land/idle `on_vehicle=0`, z −2,57 → −0,16 (interpretatie ontbreekt in het bestand) | — | G voor de waarde; interpretatie niet bewezen | `flat205.json` |
| 11 | Stilstaand dek als vloer | Voertuig stilstaand (speed 0) in `flatcourse204.json`, `passageC205.json`; geen landings/loopmeting | — | — (geen vloerdetectie) | idem |
| 12 | Passagiersvloer/interieurcollision | — | `jet_walkway_floor`, `_mid`, `_hi`, `jet_interior_bounds`, `jet2_interior_bounds`: valid=0, cdimage=0; walkway-bounds nul-buffer ("inconclusive") | G dat deze namen niet bestaan/bruikbaar zijn; interieur dus **niet aangetoond** | `vliegtuig/vloerregistratie203.json`; `vliegtuig/afmetingen-233750.json` |
| 13 | Instappen/zitten/seat-gedrag | `sitting=0` overal | — | — | `flatpair205.json` |
| 14 | Controle/vergelijking (andere boten) | DINGHY 7,99 m, DIBNAH 25,6 m lang; Flatdeck dus ruim 2× DIBNAH | — | G | `bootreferentie204.json` |
| 15 | Cruiseschip-hulpmodellen niet voertuig | `cruise_bridge*`, `cruise_hull_bow`: vehicle=0, boat=0, loaded=1 | idem | G: de cruise-romp is **geen** voertuig/boot-klasse | `voertuigklasse203.json` |

## 3. Wat dit wél en niet zegt voor de architectuur

- Flatdeck = voertuigklasse **boot** met eigen beweging; speler-meevoer (rij 9) lijkt via voertuigframe te lopen. Dit is een mogelijk precedent voor een vloer die meebeweegt, maar bewezen voor één model-slot, in één sessie.
- Vliegtuig (JET/Jet2) = voertuigklasse **vehicle, geen boot**, 2 stoelen metadata, geen aangetoonde loopvloer. Het is niet vergelijkbaar met een passagierscabine tot gedrag is gemeten.
- De cruise-romp (`voertuigklasse203.json`) is geen voertuig; een Flatdeck-achtig meevoergedrag zou daar dus niet automatisch gelden.

## 4. Ontbrekende bewijzen

1. Stabiel entiteit-ID i.p.v. poolslot (slots 121/226/318/559/560 wisselen; rij 6).
2. Herhaling van `flatpair205` (n=1): ook zonder `clip_off`, met herstart en andere slots.
3. Betekenis van `on_vehicle` en `clip_off` (native/definitie niet in de meetbestanden vastgelegd).
4. Controlegeval: dezelfde meting op een **stilstaand** Flatdeck en op een niet-meebewegend object (negatieve controle).
5. Voor JET/Jet2: bestaan van een bruikbare vloer/collisie (alleen bounds + validiteitschecks; geen speler-test); JET niet in pool gevonden; Jet2 `loaded` wisselt.
6. Verband tussen `Flatdeck seats=1` en daadwerkelijke dekruimte (metadata ≠ bezetting).
7. Conversie van ticks naar seconden voor Jet2-snelheid (rij 7).
8. Geen passagierstest met Flatdeck in rust met speler lopend over het dek (rij 11).
9. Yachtmod-README: geen in-game verificatie; geen koppeling naar Flatdeck of vliegtuig.

## 5. Concrete volgende gedragsproef (alleen als nieuwe meetsessie; nu niet uitgevoerd)

**Proef "Flatdeck-meevoer, herhaald + negatieve controle"**
- Doel: bewijzen dat `on_vehicle=1` aan meebewegen van het dek gekoppeld is, en niet aan collision-uit of nabijheid.
- Opzet (3 runs, elk met savegame-referentie `preflight-…` en herstel van de startpositie zoals in `flatpair205.json`):
  1. **A** Flatdeck rijdend, speler op dek, `clip_off` aan (herhaling van `flatpair205`, ander slot).
  2. **B** Zelfde, `clip_off` uit.
  3. **C** Flatdeck stilstaand, speler op dek (negatieve controle), en daarnaast speler boven een ander stilstaand/rijdend object (bv. DIBNAH, `board204.json`).
- Per run vastleggen: voertuigmatrix (4×3) en speler-wereldpositie op ≥3 tijdstippen met echte klok (niet alleen ticks), speler-lokale coördinaat via inverse voertuigmatrix, `on_vehicle`, `sitting`, voertuig-slot + modelhash voor én na elke sample (zoals `pool-239837.json`).
- Pass-criteria vooraf: lokale positie varieert < 0,5 m over ≥8 s bij voertuigsnelheid ≥2 m/s (A/B), en in C blijft wereldpositie speler gelijk. Falen = meebewegen niet aangetoond; dan blijft rij 9 "aanwijzing".
- Vervolg pas daarna: dezelfde meting voor Jet2 (alleen als er een geldige vloer/landing aangetoond kan worden); anders concluderen "geen passagiersvloer".

## 6. Verificatie van dit document

Alle getallen in rijen 1–15 zijn uit de genoemde JSON-bestanden overgenomen (bestanden gelezen op 2026-12-12). Interpretaties staan expliciet als "B" of "—". Rij 7 (Jet2, ~3082 m) is een ruwe waarde uit een tickvenster en niet als snelheid gevalideerd.
