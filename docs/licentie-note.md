# Licentie-note: OpenLeonida en de onderdelen onder tools/romp

Stand: 20-12-2026. Dit is een technische lezing van de aanwezige licentiebestanden en van de repo zelf, geen juridisch advies. Er is hier bewust **geen licentie gekozen**: dat is een beslissing van de eigenaar (zie "Beslissingen"). `meneerkrabs/OpenLeonida` is privé en blijft dat tot de punten hieronder zijn afgehandeld.

**Bijwerking 20-12-2026 (deck v2).** Drie punten. Er is hier nog steeds geen licentie gekozen.

1. De deck-wandelkaart is nu **eigen opmeting** (dek 14, OpenLeonida-sessie 195, 54 punten) in `sdk-deck-plugin-v2/` en niet meer afgeleid van PandaMart. Zie "Wandelkaart: eigen opmeting" in sectie 2.
2. `legacy-pandamart/` en `ref/pandamart/` blijven **buiten elke release**, samen met de v1-vloerbestanden die nog uit PandaMart komen. Zie "Releasegrens" in sectie 2.
3. **Geen licentie gekozen.** Ook voor de eigen kaart en de meetdata blijft dat een beslissing van de eigenaar (beslissing 3).

## 1. Wat er nu is

| Onderdeel | Licentiestatus | Bewijs |
|---|---|---|
| `meneerkrabs/OpenLeonida` (deze repo) | geen `LICENSE`; privé; GitHub-API: `license: null` | `ls LICENSE*` leeg; API-controle op 20-12-2026 |
| Werkrepo `openleonida-mcp` (origin `bizkut/OpenLeonidaLoader`) | geen `LICENSE`; de upstream is publiek, geen fork, `license: null` | idem |
| README (werkrepo `openleonida-mcp`) | noemt een "open-source reconstruction of LeonidaLoader" ("Made By AlexZero"), een "closed binary" als origineel en dat het een "reconstruction, not the original source" is | werkrepo-README r.3, r.5, r.97 |
| README (deze repo) | zegt dat dit een private bronmomentopname is, gebaseerd op bizkut/OpenLeonidaLoader op `b546503` (r.3), en «Geen release of bewezen werkende installatie» (r.5); noemt geen reconstructie, gesloten binary of licentie | OL-`README.md` r.1-5 |
| Herkomst van de code | de werkrepo begint met de reconstructie van bizkut (eerste commit `b546503`, 2026-11-29); van de 44 commits zijn er 1 van bizkut, 35 van Sander en 8 van de Codex-pipeline | `git shortlog` in de werkrepo |
| Decompilatie-afhankelijkheid | 187 bestanden verwijzen naar `FUN_<8 hex>`-functies uit de v0.6-decompilatie (1.761 treffers); [A] dat wijst erop dat de code niet clean-room is | scan van deze repo, vóór toevoeging van `tools/romp` |

[A] Zonder licentie geldt standaard auteursrecht: anderen mogen niet kopiëren, wijzigen of verspreiden, afgezien van wat de GitHub-voorwaarden bij een publieke repo toestaan (bekijken en forken binnen GitHub). Het woord "open-source" in de README geeft geen licentie. Onder deze repo liggen drie lagen: de gesloten loader en het menu van AlexZero (waaruit het gedrag is nagebouwd; de README zegt zelf dat de code niet byte-identiek is), de reconstructie van bizkut (geen licentie) en onze eigen bijdragen. Voor de eerste twee kunnen we zelf geen rechten verlenen; voor onze eigen bijdragen kan de eigenaar pas een licentie kiezen als die twee zijn opgehelderd.

## 2. Nieuw onder tools/romp

| Onderdeel | Herkomst en licentie | Wat nodig is |
|---|---|---|
| `sdk-deck-plugin/` eigen C-code | gemaakt in Codex-runs van de gtavi-ports-sessie (prompts en logs staan op de mini); [O] of logica uit PandaMart-Rust is overgenomen is niet nagelopen | nalopen; bij overname: attributie (MIT-delen) of niet publiceren (GPL-delen) |
| `sdk-deck-plugin/src/deck_floor_window.inc`, `tests/floor_window_expect.inc`, `tools/window_ascii.txt` (v1; dezelfde `.inc` staat in `sdk-integratie/`) | **vervallen, vervangen door de eigen kaart (v2).** Afgeleid van `shipwalkmap.rs` (FLOOR-tabel) uit PandaMart. [B] `NOTICE.txt` r.5-21 van PandaMart zet `apps/larp/src/ship*.rs` bij de eigen MIT-bestanden (Copyright (c) 2026 Leering). Het bestand zelf waarschuwt: "PandaMart is GPL/MIT mixed: check licence before redistributing" (`deck_floor_window.inc` r.1; deck-README r.135) | buiten de release houden; in `tools/romp/sdk-deck-plugin/` en `sdk-integratie/` vervangen door de v2-bestanden |
| `sdk-deck-plugin-v2/` (`data/dek14-twee-zijgangen-195.json`, `tools/gen_dek14_walkmap.py`, `src/deck_floor_window.inc`, `tests/dek14_walkmap_expect.inc`, `tools/dek14_walkmap_ascii.txt`) | **eigen opmeting** van dek 14 (sessie 195, 54 punten); generator en `.inc` dragen de regel "No PandaMart data." [B] | herkomst van de meting vastleggen (sessie 195); voor de kaartdata is geen PandaMart-notice meer nodig [A]; de VISE-notice (MIT, letilav0) geldt nog voor `vise.h` |
| `sdk-native-backend/` adapter | eigen werk; gebruikt `vise.h` (VISE, MIT, Copyright (c) 2026 letilav0) | MIT-notice voor VISE bij hergebruik van headers |
| `sdk-native-backend/src/ps5_vise_host.c`, `include/ps5_vise_host.h`, `runtime/` | identiek (bytegewijs vergeleken) aan `ps5-runtime/` van de gtavi-ports-sessie op de mini. [O] Er staat geen licentie- of copyrightregel in (grep op spdx, copyright en licen gaf niets) | herkomst vaststellen |
| `sdk-native-table/` data | namen en `vise_rva=`-waarden uit VISE `natives.1.0.2.1.json` (MIT, 6.829 namen); namen uit `gta6_natives.json` ("GTA6-index 20261129-0653901f-r2", json_basis RDR3 of game code). [O] herkomst en licentie van de GTA6-index zijn niet vastgesteld | VISE-notice opnemen; GTA6-index uitzoeken of de tabel zonder die kolom herbouwen |

### Wandelkaart: eigen opmeting (dek 14)

- **Herkomst.** `sdk-deck-plugin-v2/data/dek14-twee-zijgangen-195.json`: sessie 195, 54 xyz-punten op z = 37,79 m (inclusief terugweg, route circa 32,7 m, drie gesloten deuren als eindpunten). `tools/gen_dek14_walkmap.py` (alleen de Python-standaardbibliotheek) schrijft `src/deck_floor_window.inc`, `tests/dek14_walkmap_expect.inc` en `tools/dek14_walkmap_ascii.txt`; `--check` vergelijkt byte voor byte. [B] Op 20-12-2026 op de mini (alleen lezen) gedraaid: rc 0, 49 rijen x 41 bits, 108 van 2.009 cellen beloopbaar (marge 0,20 m), 71 zonder marge.
- **Geen PandaMart-data.** [B] Een grep op `pandamart|shipwalkmap` buiten `ref/` en `legacy-pandamart/` geeft drie bestanden: de README (alleen om de uitsluiting te beschrijven), `gen_dek14_walkmap.py:178` en `deck_floor_window.inc:9` (beide: "No PandaMart data.").
- **Niet aangetoond.** [O] De assen (voorwaarts = +Y, rechts = +X) en de oorsprong zijn aannames; de 54 punten en de drie deurposities zijn niet op de console nagelopen. `deck_plugin.c` is bytegelijk aan de v1-versie (sha256 `c74c3e8b9f32edc4…`) en is niet op overgenomen PandaMart-logica nagelopen.
- **Overgenomen in de eindtoestand (20-12-2026).** [B] `tools/romp/sdk-deck-plugin/` (v3/ops), `tools/romp/sdk-integratie/` en `tools/romp/sdk-plugin2/` bevatten de eigen kaart (sha256 `6f84ea07e38a7e2f…`, 3.076 bytes). `tools/romp/sdk-sluitstuk/logs/mapcheck.log` meldt 0 legacy-hashmatches in 4.062 bestanden.

### Releasegrens: wat buiten elke release blijft

Geen publieke repo, release-archief of gedeelde map met onderstaande paden. Stel een release samen uit een positieve lijst (de eigen v2-bestanden en de MIT-delen met notice) en kopieer geen hele mappen: zo komt er niets mee dat PandaMart-materiaal bevat.

| Pad | Inhoud | Reden |
|---|---|---|
| `sdk-deck-plugin-v2/legacy-pandamart/` (28 K, mini) | oude generator `extract_floor_window.py`, `window_ascii.txt`, twee `*.pandamart.bak`-bestanden, README | afgeleid van `shipwalkmap.rs`; de README van de map zegt zelf: niet verspreiden voordat de licentie is gecontroleerd |
| `sdk-deck-plugin-v2/ref/pandamart/` en `sdk-deck-plugin/ref/pandamart/` (68 K in v2, mini) | `shipwalkmap.rs`, `shopcruisefloor.rs`, `shopcruisenative.rs` (hashes in `ref.sha`) | bronbestanden uit PandaMart (GPL en MIT gemengd), alleen ontwerpreferentie; staan niet in deze repo |
| `tools/romp/sdk-deck-plugin/` (deze repo) | v3/ops-versie met de eigen dek-14-kaart (`6f84ea07e38a7e2f…`); oude v1-vloerdata is vervangen | geen actie meer |
| `sdk-integratie/` (mini) | bevat nog de oude v1-vloerdata (`7eebdfac…`); in `tools/romp/sdk-integratie/` is de eigen kaart overgenomen | bijwerken of niet gebruiken voor metingen |
| `sdk-deck-plugin-v2/ref/design-out2.md` | ontwerptekst die PandaMart 29 keer noemt | [O] apart beoordelen |

### PandaMart in het kort (uit de bestanden op de mini)

- `PandaMart-v7/LICENSE` is de volledige GNU GPL v3. `PandaMart/PandaMartDLL/` bevat `LICENSE-PandaMart-MIT.txt`, `LICENSE-GPL-3.0.txt`, `LICENSE-VODKA.txt` en `NOTICE.txt`.
- [B] Volgens `NOTICE.txt` (r.5-21) zijn de door PandaMart toegevoegde bestanden (o.a. `apps/larp/src/shop*.rs` en `ship*.rs`) MIT, Copyright (c) 2026 Leering. Door PandaMart gewijzigde VODKA-bestanden blijven GPL-3.0-or-later. Volgens `docs/astra-pandamart-triage.md` §2a op de mini (die `NOTICE.txt:52-55` aanhaalt) is de gecombineerde release-DLL GPL-3.0-or-later.
- [A] Alleen de expliciet MIT-gemerkte bestanden zijn bruikbaar, met copyrightregel en volledige MIT-tekst. Code uit VODKA of de `larp-*`-crates (GPL-3.0-or-later) hoort er niet in: GPL zou voor de hele combinatie gelden, en dat past niet bij een basis waarvan we de rechten niet hebben. De drie PandaMart-bronbestanden uit `ref/` zijn bewust niet meegekopieerd.
- VISE (`VISE/LICENSE` op de mini): MIT, Copyright (c) 2026 letilav0.

## 3. Nodig vóór publicatie (publiek maken of delen)

1. **Rechtenketen opklaren.** Toestemming van AlexZero of een gedragen juridische onderbouwing voor het publiceren van een reconstructie van de gesloten loader en het v0.6-menu. Een licentie van bizkut voor de basisrepo (de upstream heeft er geen). Pas daarna kan de eigenaar voor de eigen bijdragen een licentie kiezen die binnen die twee past.
2. **Waarschijnlijk niet clean-room [A].** 187 bestanden verwijzen naar de v0.6-decompilatie. Beslis of die code herschreven, onderbouwd of weggelaten wordt; wijzig de README-tekst ("open-source") pas nadat een licentie is gekozen.
3. **Derdenmateriaal.** `THIRD_PARTY_NOTICES` met de MIT-tekst voor VISE (letilav0). De PandaMart-notice (Leering) is alleen nog nodig als v1-bestanden in een release blijven; met de eigen kaart (v2) en de releasegrens vervalt dat. Nalopen of `deck_plugin.c` logica uit PandaMart-Rust overneemt. Geen GPL-code (VODKA, `larp-*`).
4. **Onbekende herkomst.** `gta6_natives.json` (en de daaruit afgeleide kolommen in de tabel) en `ps5_vise_host.*`: herkomst vaststellen, of weglaten en de tabel zonder die bron herbouwen. De `vise_rva=`-opmerkingen zijn VISE-data: attributie of verwijderen.
5. **Hygiëne.** De git-geschiedenis (tot en met `e58abbc`, 84 commits) bevat in 3 commits een tailnet-hostnaam en in 81 commits een lokale `.local`-hostnaam in het auteursadres: begin voor publicatie met een nieuwe repo of een squash. De boom heeft 16 treffers voor privé-IPv4-adressen in 8 bestanden (o.a. `tools/ensure_awake.py`, `tools/deploy_menu.py`) en 6 vermeldingen van de lokale gebruikersnaam in 3 bestanden. De cron `tools/push_progress.py` hoort niet in een publieke repo.
6. **Pas daarna** `LICENSE`, `NOTICE` en eventueel SPDX-regels toevoegen. Tot dan: repo privé laten en niets naar `bizkut/OpenLeonidaLoader` pushen.

## Beslissingen voor de eigenaar

| # | Vraag | Status |
|---|---|---|
| 1 | Mag een reconstructie van AlexZero's gesloten loader en menu openbaar, en onder welke voorwaarden? | open |
| 2 | Licentie of toestemming van bizkut voor de basisrepo | open |
| 3 | Welke licentie voor onze eigen bijdragen en onder welke naam het copyright staat | open, hier niet gekozen |
| 4 | Herkomst en licentie van `gta6_natives.json` en `ps5_vise_host.*` | open |
| 5 | PandaMart: kaartdata vervangen door eigen meting (gedaan in `sdk-deck-plugin-v2/`, `tools/romp/sdk-deck-plugin`, `tools/romp/sdk-integratie` en `tools/romp/sdk-plugin2`); nog te bevestigen dat `deck_plugin.c` geen PandaMart-logica en geen GPL-code bevat | deels afgehandeld |
| 6 | Geschiedenis opschonen en LAN-adressen en hostnamen uit `tools/` halen | open |
| 7 | Releasegrens: `legacy-pandamart/`, `ref/pandamart/` en de v1-vloerbestanden buiten elke release; release uit een positieve lijst samenstellen | vastgelegd, afdwingen bij het samenstellen nog te doen |
