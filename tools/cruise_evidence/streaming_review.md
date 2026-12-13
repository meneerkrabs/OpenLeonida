# Streaming-review PS5-logs (romp226, rompcontrole227, stern228, sternhold228, midden203)

Bron: alleen bestaande JSON's in `docs/metingen/` (Python-analyse, geen live console, geen deploy). Afstanden zijn 3D-afstand speler→modelpositie uit `midden203.json` (alleen midden203 bevat modelposities).

## 1. Gelijktijdig gemeten modelsets (momentopnamen)

Een "momentopname" = één dict met residentie 0/1 per model, binnen één logveld op één spelerpositie.

| Log | Veld | Plek | Modellen | Residentie (1 = geladen) | Tijdstempel |
|---|---|---|---|---|---|
| midden203 | `samples[0].loaded` | midden (331.78,-300.48,34.79) | 8 | alleen `cruise_td_upperdeck_c_dtl`=1; rest 0 (incl. `po_01_pedbridge_legs_b`) | tick 293075 (andere tickreeks dan 226-228) |
| romp226 | `cold`, `warm`, `repeat`, `after_release` | lobby (253,-265.78,37.79) | 7 | bow, bridge_fakeint, base_bow, bridge =1; base_stern, hull_stern, upperdeck_dtl =0 | `repeat` tick 134980; cold/warm/after_release geen eigen tick |
| rompcontrole227 | `cold`, `warm`, `repeat`, `after_release` | lobby | 3 aliassen (SQUALO, stern, bow) | cold: bow=1; warm/repeat: SQUALO=1, bow=1; after_release: alleen bow=1; stern altijd 0 | `repeat` tick 137103 |
| stern228 | `near` | achter-bovendek (409.41,-306.54,40.79) | 7 | base_stern, hull_stern, upperdeck_dtl =1; bow, base_bow, bridge, bridge_fakeint =0 | geen tick op `near` |
| stern228 | `remote` | terug in lobby | 7 | identiek aan lobby-set uit 226 (bow-kant 1, stern-kant 0) | tick 141502 |
| sternhold228 | `near` / `remote` | idem | 7 | identiek aan stern228 (near stern-kant 1; remote bow-kant 1) | `remote` tick 143595; `near` geen tick |

Echt gemeten complementaire sets (7 modellen, zelfde modellijst in 226/228): lobby = {bow, base_bow, bridge, bridge_fakeint}, achter = {base_stern, hull_stern, upperdeck_dtl}. Binnen elk van de twee posities is de set exact complementair (7/7 modellen eenduidig), in beide tegenovergestelde posities, reproduceerbaar over 226/228/sternhold228.

Nog nooit samen op 1 plek en moment geladen gemeten: bow-kant én stern-kant. In midden203 (8 modellen, dichtstbij upperdeck_dtl 77.9, pedbridge 85.9; overige 109-133) is alleen upperdeck_dtl geladen; dus stern-hull (130.4 / base_stern 109.5) is op midden niet geladen en bow-kant (130-133) ook niet.

## 2. Asynchrone reeksen (niet als gelijktijdige set te gebruiken)

- **romp226/227 cold → warm → repeat → after_release**: opeenvolgende metingen over ~1000 ticks (226: 133982→134980→135881; 227: 136418→137103→137660), speler blijft in lobby (`before`=`after`=253,-265.78). Het zijn tijdreeksen van dezelfde set, geen verschillende posities. Alleen `repeat` heeft een tick; cold/warm/after_release zijn niet exact te dateren.
- **stern228/sternhold228 near → (teleport terug) → remote**: `near` (ter plaatse op bovendek) en `remote` (lobby, tick 141502 / 143595) zijn verschillende momenten en posities, dus een asynchrone reeks van twee momentopnamen; de volgorde is bekend, de latentie na de teleport niet (alleen `tick` van remote; near heeft geen tick, start→remote ≈ 1506 / 1611 ticks).
- **midden203 `track`** (13 punten, geblokkeerd, hoek -0.35): alleen posities, **geen** residentie per punt. Daarom geen asynchrone streamingreeks, alleen beweging; de ene `samples`-regel is de enige residentiemeting. `midden203-landing.json` heeft `samples: []` (geen meting).
- 203 heeft een andere tickreeks (293075) en referentie `preflight-20261212-120906`; 226-228 delen backup `run-20261212-194351`. 203 niet tickmatig vergelijkbaar met 226-228.

## 3. Wat de logs wél/niet bewijzen

- Request/release-effect:
  - 226: request base_stern/hull_stern/upperdeck_dtl vanaf lobby verandert residentie níét (cold=warm=repeat=after_release): remote-request laadt niets.
  - 227: request `SQUALO` zet SQUALO 0→1 (warm/repeat), na release terug 0; `stern`-alias blijft 0. Dat is een controle dat het request-mechanisme op een ander object wél werkt.
  - sternhold228: `requested`/`released` staan gelogd, maar het moment van request is niet vastgelegd. De near-set is identiek aan stern228 zonder request, en `remote` is ook gelijk. Een hold-effect is dus niet aangetoond (geen meting tussen near en remote).
- Residentie is afstandsafhankelijk (4.0 en 51-60 achter: geladen; 77.9 midden: geladen alleen upperdeck_dtl; 109-209: niet geladen) maar niet met 1 drempel te verklaren: base_stern (51.0) en hull_stern (60.1) zijn aan aft geladen, upperdeck_dtl (77.9 vanaf midden) ook; pedbridge (85.9) niet. Tegenstrijdig met pure straal: upperdeck_dtl op 77.9 geladen, pedbridge op 85.9 niet → grens ≥77.9 <85.9 voor deze tiles, onzeker voor andere. Let op: dit zijn drie punten (midden, aft, lobby), geen fijne meting.
- Alle vijf logs: save_equals_post_restart=true, maps idle, geen schade aan origineel (`original_changes` = sdimg_SAVEDATAPlayer, zelfde in elk log).

## 4. Volgende onderscheidende proef (voorstel, niet uitgevoerd)

Doel: onderscheid *afstand/streaming-straal* van *hold/request-effect* en *latentie*, die nu in 228 samenvallen.

1. Vaste ship, één teleport naar achter-bovendek (409.41,-306.54,40.79) zoals 228; **zonder** request. Sample de 8-modelset (incl. `po_01_pedbridge_legs_b`) op tick t0+{0, 250, 500, 1000, 1500}, elk met eigen tick.
2. Zonder terug te gaan, `request` de bow-kant (bow, base_bow, bridge_fakeint, bridge) vanaf het bovendek; sample dezelfde reeks. Dit test of request vanaf >200 eenheden werkt (226 testte alleen stern vanuit lobby).
3. Teleport naar midden (331.78,-300.48,34.79); request alle 8; sample identiek. Midden is het punt waar noch bow- noch stern-kant volledig zijn en dus ontbrekende gelijktijdige set.
4. Elke stap: tick per sample, `before`/`after` positie en save-vergelijking zoals nu. Eén simultane sample per tick (geen losse velden) zodat de set echt gelijktijdig is.

Vergelijk herhaalde metingen op dezelfde positie met en zonder aanvraag. Eén negatieve proef bewijst geen uitsluitend afstandsafhankelijke streaming. De modelwaarden zijn na elkaar gelezen, niet binnen één tick. Zie ook farcontrol231.json: op afstand laadde alleen SQUALO.

Beperkingen: modelposities komen uit 203 alleen; 226/227/228 hebben geen eigen modelposities. Aliassen in 227 (SQUALO/stern/bow) zijn niet gemapt op de 8 namen.
