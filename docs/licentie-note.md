# Licentie-note: OpenLeonida en de onderdelen onder tools/romp

Stand: 20-12-2026. Dit is een technische lezing van de aanwezige licentiebestanden en van de repo zelf, geen juridisch advies. Er is hier bewust **geen licentie gekozen**: dat is een beslissing van de eigenaar (zie "Beslissingen"). `meneerkrabs/OpenLeonida` is privé en blijft dat tot de punten hieronder zijn afgehandeld.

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
| `sdk-deck-plugin/src/deck_floor_window.inc`, `tests/floor_window_expect.inc`, `tools/window_ascii.txt` | afgeleid van `shipwalkmap.rs` (FLOOR-tabel) uit PandaMart. [B] `NOTICE.txt` r.5-21 van PandaMart zet `apps/larp/src/ship*.rs` bij de eigen MIT-bestanden (Copyright (c) 2026 Leering). Het bestand zelf waarschuwt: "PandaMart is GPL/MIT mixed: check licence before redistributing" (`deck_floor_window.inc` r.1; deck-README r.135) | MIT-tekst en copyrightregel meeleveren; nalopen of de FLOOR-tabel ingesloten derdenmateriaal bevat |
| `sdk-native-backend/` adapter | eigen werk; gebruikt `vise.h` (VISE, MIT, Copyright (c) 2026 letilav0) | MIT-notice voor VISE bij hergebruik van headers |
| `sdk-native-backend/src/ps5_vise_host.c`, `include/ps5_vise_host.h`, `runtime/` | identiek (bytegewijs vergeleken) aan `ps5-runtime/` van de gtavi-ports-sessie op de mini. [O] Er staat geen licentie- of copyrightregel in (grep op spdx, copyright en licen gaf niets) | herkomst vaststellen |
| `sdk-native-table/` data | namen en `vise_rva=`-waarden uit VISE `natives.1.0.2.1.json` (MIT, 6.829 namen); namen uit `gta6_natives.json` ("GTA6-index 20261129-0653901f-r2", json_basis RDR3 of game code). [O] herkomst en licentie van de GTA6-index zijn niet vastgesteld | VISE-notice opnemen; GTA6-index uitzoeken of de tabel zonder die kolom herbouwen |

### PandaMart in het kort (uit de bestanden op de mini)

- `PandaMart-v7/LICENSE` is de volledige GNU GPL v3. `PandaMart/PandaMartDLL/` bevat `LICENSE-PandaMart-MIT.txt`, `LICENSE-GPL-3.0.txt`, `LICENSE-VODKA.txt` en `NOTICE.txt`.
- [B] Volgens `NOTICE.txt` (r.5-21) zijn de door PandaMart toegevoegde bestanden (o.a. `apps/larp/src/shop*.rs` en `ship*.rs`) MIT, Copyright (c) 2026 Leering. Door PandaMart gewijzigde VODKA-bestanden blijven GPL-3.0-or-later. Volgens `docs/astra-pandamart-triage.md` §2a op de mini (die `NOTICE.txt:52-55` aanhaalt) is de gecombineerde release-DLL GPL-3.0-or-later.
- [A] Alleen de expliciet MIT-gemerkte bestanden zijn bruikbaar, met copyrightregel en volledige MIT-tekst. Code uit VODKA of de `larp-*`-crates (GPL-3.0-or-later) hoort er niet in: GPL zou voor de hele combinatie gelden, en dat past niet bij een basis waarvan we de rechten niet hebben. De drie PandaMart-bronbestanden uit `ref/` zijn bewust niet meegekopieerd.
- VISE (`VISE/LICENSE` op de mini): MIT, Copyright (c) 2026 letilav0.

## 3. Nodig vóór publicatie (publiek maken of delen)

1. **Rechtenketen opklaren.** Toestemming van AlexZero of een gedragen juridische onderbouwing voor het publiceren van een reconstructie van de gesloten loader en het v0.6-menu. Een licentie van bizkut voor de basisrepo (de upstream heeft er geen). Pas daarna kan de eigenaar voor de eigen bijdragen een licentie kiezen die binnen die twee past.
2. **Waarschijnlijk niet clean-room [A].** 187 bestanden verwijzen naar de v0.6-decompilatie. Beslis of die code herschreven, onderbouwd of weggelaten wordt; wijzig de README-tekst ("open-source") pas nadat een licentie is gekozen.
3. **Derdenmateriaal.** `THIRD_PARTY_NOTICES` met de MIT-tekst voor VISE (letilav0) en de PandaMart-eigen bestanden (Leering). Nalopen of `shipwalkmap.rs` ingesloten derdenmateriaal bevat en of `deck_plugin.c` logica uit PandaMart-Rust overneemt. Geen GPL-code (VODKA, `larp-*`).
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
| 5 | PandaMart: MIT-notice opnemen, FLOOR-tabel laten nalopen, bevestigen dat geen GPL-code is overgenomen | open |
| 6 | Geschiedenis opschonen en LAN-adressen en hostnamen uit `tools/` halen | open |
