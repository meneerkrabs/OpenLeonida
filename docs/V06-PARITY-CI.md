# v0.6-menu: pariteit in CI

[De workflow](../.github/workflows/v06-parity.yml) controleert de **portwerkvoorraad**.
Groen betekent dat iedere geïnventariseerde rij bestaat en haar status kan
onderbouwen. Het betekent niet dat alle functies zijn aangesloten of op een PS5
zijn gemeten. De werkvoorraad is geen dump van alle pagina's, koppen en
navigatieregels van het spel.

## Actuele werkvoorraad: 139 geport op de host, 130 geblokkeerd, 0 open

De 269 rijen in [v06_rows.csv](../tests/data/v06_rows.csv) hebben elk hoogstens
één **primaire** blokkade. `blocker` is de beoordeelde eerstvolgende stap voor
`blocked`; `reason` blijft het letterlijke bewijs uit de C-annotatie. Het is geen
zoekactie op het eerste hexgetal. Voor ref 128 telden vóór deze stap alle 76
rijen als ontbrekende actieconsument (`consumable spawn path in game code`).

| Blokkade | Vóór (4ca8db4) | Na | Afbakening |
| --- | ---: | ---: | --- |
| `native_missing` | 0 | 0 | Een geïdentificeerde, ontbrekende dispatcher-native is de enige blokkade. Geen rij toont dat aan. |
| `handler_missing` | 111 | 41 | Uitvoerende menuroute, producent of consument ontbreekt of is onvolledig; niet hetzelfde als een ontbrekend adres in de PS5-tabel. |
| `behavior_unknown` | 55 | 55 | Onder meer ABI, identiteit, selectie, grenzen en veilig herstel zijn niet bewezen. |
| `ui_model_search` | 1 | 1 | 160: modelzoeker en omkeerbaar bitbeheer. |
| `pose_data` | 1 | 1 | 163: pose en gedeelde Jetpack-besturing. |
| `other` | 32 | 32 | Brondata (3), loader, sensoren en replay (60–83), opslag (129), sessie (150–153, 157) en consoleproef (195). |
| **Totaal** | **200** | **130** | Geen nieuwe of verwijderde rijen. |

### Ref 128 — Inventory, niet Ground

De bestaande give/use/refill-code was er al, maar de pad-route postte ook
vóór validatie. De pad en MDSL gebruiken nu dezelfde categorietoets. Actie 61
accepteert één geldige opdracht tegelijk, bewaart de handkeuze en weigert een
nieuwe opdracht tot ook het vertraagde gebruik klaar is. Bij een geweigerde
transactie volgen geen gebruik of refill; bij een andere speler of inventory
worden geen taken gewist. De munitietelling telt alleen uitgevoerde setters.
Dit zijn bewuste veiligheidsgrenzen, geen claim van identiek foutgedrag.

De C-hostproef doorloopt alle 76 echte tabelrijen, de switchtak uit `pad.c`
en de tick met een spion aan de spelgrens. Hij controleert per index de give,
hoeveelheid, hand na elf ticks of verwachte refill en het uitblijven van een
tweede effect. De registry-digest staat los van de C-tabel. **70** rijen tellen
mee: Food 22, Drinks 31, Medical & armor 8 en Other 9. De zes sixpacks (31–36)
krijgen alleen de inventarisgift, niet het draagobject; ze blijven geblokkeerd.
`Spawn to = Ground` heeft voor **alle 76** nog geen wereldobject en telt niet
als port van die modus. De keuze zelf is geen actie-61-rij. Geen PS5-effect gemeten.

De tien hand-, pantser- en munitiehandlers zijn aan hun exacte hash gekoppeld
in zowel `native_handlers.tsv` als `native_table.tsv`. De scanner herkent de
wrapper en de rechtstreekse dispatcher en meldt `candidate` alleen voor een
uniek, uitgelijnd adres/hash-paar in beide bestanden. De naam bewijst geen ABI.
Ped-create `0x1d07e80`, de wapengift `0x1edc2b0`, de objectmaker `0x1fd8210`
en de inventarisgift `0x3afc1e0` zijn gewone gamefuncties; `0x5f39c` is een
menu-offset. Geen daarvan is een PS5-native uit de tabel.

Met een eigen referentie-ELF en LLVM kan de controle ook de instructies toetsen:

```sh
LEONIDA_V06_ELF="$REFERENCE_ELF" python3 tests/test_v06_parity.py Consumables -v
python3 tools/v06_port.py --elf "$REFERENCE_ELF" --verify LeonidaMenu/src/consumables_effects.c
# Vereist: de tien CONS_NATIVE_* in sites en een lege mismatches-lijst.
```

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

## W01 Self na de startinventaris

**7 van 9 geport op de host; 160 en 163 geblokkeerd.** Refs 159 en 175
zijn toegevoegd aan de geporteerde rijen (hele CSV bij deze stap: 69 geport,
200 geblokkeerd, 0 open). Geen van deze wijzigingen levert PS5-bewijs.

`python3 tests/test_v06_parity.py SelfW01 -v` draait de aanvullende controles
ook los van de inventaris. Ze gebruiken `self_menu_item()` met de echte tabel,
`change()` uit `pad.c` en de effectticks. De host vervangt de spelgrens en de
UI-feedback; hij simuleert niet de hele pad-hook. De integratietest controleert
de aanroepplekken in de bron. De tests voor de twee blokkades tellen niet als
port. De volledige pariteitsrun voert deze selectie ook uit.

Met `LEONIDA06_MENU_ELF` ingesteld toetst dezelfde selectie ook de acht
focusoperanden en het beginwoord van de camera aan de externe v0.6-menu-ELF.
Alleen dispatcheroperanden krijgen de adrescorrectie. De sprong op `0xa66d`
slaat de nul op `0xa50e` over: bij een gevonden component is de deler `+0x54`.
De losse `test_self_effects.py` kan de externe slottabel via `V06_SHAPES` lezen.
Geen van beide bestanden hoort in git of op de CI-runner.

### PS5-meetstappen (nog niet uitgevoerd)

Leg per ref de build en spelversie, hashes, beginstand, actie, onafhankelijke
meting en herstel vast volgens het [plan](V06-TESTDRIVEN-PLAN.md#definition-of-done-per-feature-row).
Meet in vrij spel; een menubevestiging is geen effectmeting.

| Ref | Voor, actief en na uitschakelen |
| --- | --- |
| 158 | Start afzonderlijk in eerste en derde persoon. Controleer het camerabeeld te voet, in de auto en na uitzetten; herstel alleen de overgenomen modus. |
| 159 | Begin met een deels gevulde meter. Log meter, maximum en deler tijdens verbruik en na uitzetten. Herhaal met een personagewissel: geen herstel van het oude niveau op het nieuwe personage. |
| 160 | Niet activeren. Bewijs eerst de modelzoeker en omkeerbare eigendom van de bits op `+0xb9`; vergelijk daarna beide modellen en het herstel per bit. |
| 161–162, 164 | Meet rennen en zwemmen apart over gelijke intervallen per snelheid, met vrije en geblokkeerde route. Herhaal na uitzetten zonder extra verplaatsing. |
| 163 | Eerst pose en Jetpack in één vluchtpad koppelen. De geteste No clip-variant is geen posebewijs. Meet daarna pose, hoogteverschil met R1/L1 en L3, botsingen en herstel na wissel en uitzetten. |
| 167 | Vergelijk detectie en achtervolging op dezelfde route met dezelfde NPC's, ook na uitzetten. De aparte wanted-reset is niet aangesloten. |
| 175 | Vergelijk Off → Crouch → Action mode → Off in beeld en via de controllerstatus. Herhaal bij instappen, wisselen en een al gehurkt personage. Verander geen andere eigenaar. |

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

3. Vul `blocker` alleen voor `blocked` in (zie tabel bovenaan). Bij `open` of `blocked` blijven `module,handler,case` leeg. Schrijf vóór het
   porteren een hosttest op de relevante invoer en verwachte uitkomst. Zet na
   implementatie `status` op `ported`, maak `reason` leeg, vul de module zonder
   `.c`, functienaam en testnaam in en werk `marker` bij volgens de bron. Voorbeeld:

   ```csv
   158,menu_self.c,kSelf,First person (on foot),type=2 value=&g_selfFirstPerson,needs,ported,,self_camera,self_camera_tick,Camera.test_phase_3_applies_third_to_first,
   ```

4. Werk de beoordeelde aantallen bij in `GateTests` en `tests/portgen/test_portgen.py`. Draai de volledige suite. Als negatieve proef kun je bij een geblokkeerde
   rij alleen `status` in `ported` veranderen: de test moet mislukken. Draai de
   wijziging daarna terug. `GateTests` toetst zulke inconsistenties ook in geheugen.
