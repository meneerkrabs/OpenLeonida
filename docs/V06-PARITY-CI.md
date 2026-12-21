# v0.6-menu: pariteit in CI

[De workflow](../.github/workflows/v06-parity.yml) controleert de **portwerkvoorraad**.
Groen betekent dat iedere geïnventariseerde rij bestaat en haar status kan
onderbouwen. Het betekent niet dat alle functies zijn aangesloten of op een PS5
zijn gemeten. De werkvoorraad is geen dump van alle pagina's, koppen en
navigatieregels van het spel.

## Uitvoeren

Gebruik Python 3.9 of nieuwer met `clang` en `cc` op het pad. CI gebruikt macOS
met de Command Line Tools. Er zijn geen pip-pakketten, console, SDK, lokale
inventarisatiebestanden of referentie-ELF nodig.

```sh
python3 tests/test_v06_parity.py -v
# Met Markdown-rapport:
V06_REPORT=v06-parity.md python3 tests/test_v06_parity.py -q
# Alleen de negatieve controles en parsertests:
python3 tests/test_v06_parity.py GateTests
```

Bij een relevante push naar `main`, een pull request of een handmatige run
verschijnt het rapport in de job summary en als artifact `v06-parity`.
Bij rood zijn de aantallen die van de **verwachte** inventaris; het log noemt
het mislukte rijcontract of de falende hostmodule.

## Waarom 269 in plaats van 198?

De publieke [CSV](../tests/data/v06_rows.csv) koppelt `ref`, de eengebaseerde
positie in `v06-worklist.csv` (zonder kopregel), aan `state` in de overeenkomstige
rij van `v06-status.json`. Bestandsnaam, C-tabel en volgorde van de annotaties
lossen ontbrekende labels op. Het actuele C-label is leidend, bijvoorbeeld
`Add my car (I take another)` bij ref 187. Er staan geen exportadressen,
privépaden, meetgegevens of interne batchnotities in de fixture.

| Startinventaris | Geport | Geblokkeerd | Open | Totaal |
| --- | ---: | ---: | ---: | ---: |
| Historische scannerhits | 67 | 131 | 0 | 198 |
| Afzonderlijke rijen, zonder groepsregel of inleidingen | 67 | 126 | 0 | 193 |
| Inclusief alle concrete consumables | 67 | 202 | 0 | 269 |

- Refs 10, 59, 84 en 105 citeren `effect: needs` in de bestandsinleiding van
  respectievelijk Weapon, Patches, Vehsub en Fun. Dat zijn geen menu-items.
- Ref 57 had geen tabelnaam maar hoort bij `kTeleportRestVehicles` → `Launch vehicle up`.
- Ref 128 beschrijft één blokkade voor alle 76 `CONSUMABLES_MENU_SPAWN`-acties
  in `menu_consumables.c`. Iedere actie krijgt haar eigen test, inclusief argument.
  De drie instellingen en vier navigatierijen zijn geen spawnacties.

## Wat de tests bewijzen

[`test_v06_parity.py`](../tests/test_v06_parity.py) maakt een aparte unittest
per CSV-rij. [`v06_parity.py`](../tests/v06_parity.py) leest de actieve
`const MenuItem`-initializers met de JSON-AST van Clang. Alleen de
platformspecifieke attributen worden weggelaten. Een vermelding in een commentaar,
een uitgeschakelde initializer of een gelijknamige kop telt niet mee.
`file`, `table` en `label` moeten samen precies één keer voorkomen. `binding`
pint het type en de niet-nulvelden van `MenuItem` in veldvolgorde, behalve het
label. Dit omvat onder meer actie, argument, waardeveld en keuzelijst.

De bronannotatie (`marker`) en de portstatus zijn verschillende zaken:

- `blocked`: `effect: needs ...` en een niet-lege `reason` die letterlijk in de
  bijbehorende opmerking staat. De blokkade kan ook na een deelimplementatie gelden.
- `open`: `effect: open ...` met dezelfde verplichte reden, zonder handlerclaim.
- `ported`: een echte, niet-lege functiedefinitie in `src/<module>.c` én een
  geslaagde `Class.test_method` in `tests/test_<module>.py` onder `LeonidaMenu`.
  Veel oude rijen zeggen nog `needs` voor integratie of consolecontrole; de
  voertuigextra's zeggen `deels (fun_vehicle)` (`partial`). De test controleert
  die bronmarkering afzonderlijk. Een hosttest bewijst alleen de geteste logica,
  niet de volledige dispatch of het effect in het spel.

De geselecteerde C-hosttests draaien asynchroon in maximaal vier Python-processen
tegelijk. Elke module draait eenmaal. De tien voertuigextra's delen bijvoorbeeld
één worker met aparte C-controles. Een skip, time-out of fout maakt de gekoppelde
rijen rood. De suite gebruikt geen `tools/v06_port.py --verify` of
`tools/v06_row_metadata.py`: die lezen een externe ELF. Ook een vermelding in de
[native-tabel](native-table-status.md) is geen bewijs van een werkende menu-handler.

## Nieuwe rij of bestaande blokkade oplossen

1. Voeg de echte initializer in `LeonidaMenu/src/tables/menu_*.c` toe. Zet de
   annotatie direct erachter of op de regel ervoor, bijvoorbeeld
   `/* effect: open waiting for a source of altitude; v06-parity */`.
   De test zoekt ook buiten de CSV naar rijen met `needs`, `open`, de
   voertuigmarkering of `v06-parity`. Gebruik de tag ook bij direct geporteerde
   nieuwe rijen. Een ongemarkeerde nieuwe rij buiten de CSV valt niet onder die scan.
2. Voeg een CSV-regel toe met een nieuw uniek nummer boven 198. Behoud het oude
   nummer bij een statuswijziging. Kopieer de sleutel en `binding` uit de bron;
   met onderstaand commando zie je de genormaliseerde waarden voor één bestand.

   ```sh
   PYTHONPATH=tests python3 -c 'from v06_parity import SRC, read_table
   for row in read_table(SRC / "tables/menu_self.c"):
       print(row.table, row.label, row.binding, row.marker)'
   ```

3. Bij `open` of `blocked` blijven `module,handler,case` leeg. Schrijf vóór het
   porteren een hosttest op de relevante invoer en verwachte uitkomst. Zet na
   implementatie `status` op `ported`, maak `reason` leeg, vul de module zonder
   `.c`, functienaam en testnaam in en werk `marker` bij volgens de bron. Voorbeeld:

   ```csv
   158,menu_self.c,kSelf,First person (on foot),type=2 value=&g_selfFirstPerson,needs,ported,,self_camera,self_camera_tick,Camera.test_phase_3_applies_third_to_first
   ```

4. Draai de volledige suite. Als negatieve proef kun je bij een geblokkeerde
   rij alleen `status` in `ported` veranderen: de test moet mislukken. Draai de
   wijziging daarna terug. `GateTests` toetst zulke inconsistenties ook in geheugen.
