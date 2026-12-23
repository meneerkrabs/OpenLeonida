# v0.6-menu: pariteit in CI

[De workflow](../.github/workflows/v06-parity.yml) controleert de **portwerkvoorraad**.
Groen betekent dat iedere geïnventariseerde rij bestaat en haar status kan
onderbouwen. Het betekent niet dat alle functies zijn aangesloten of op een PS5
zijn gemeten. De werkvoorraad is geen dump van alle pagina's, koppen en
navigatieregels van het spel.

## Actuele werkvoorraad: 189 geport op de host, 79 geblokkeerd, 0 open, 1 vervallen

De 269 rijen in [v06_rows.csv](../tests/data/v06_rows.csv) behouden hun oorspronkelijke
identiteit. `blocker` noemt de eerstvolgende ontbrekende voorwaarde; `reason` citeert
de C-annotatie. Een ontbrekende consument is niet hetzelfde als een ontbrekend
native-adres. Een veilige weigering telt niet als port.

**Ref 12 (`Give all weapons`) is vervallen (`retired`).** v0.7.1 heeft de massagift
verwijderd na meldingen van geblokkeerde verhaalvoortgang. De rij blijft als
historie in de CSV, staat niet meer in `menu_weapon.c` en `weapon_loadout_tick`
weigert een oude 41/3-aanvraag zonder gift. `Give as pickup` is een andere actie
en is niet geport. Zie [de releaseverschillen](V071-DELTA.md). De tabellen over
eerdere rondes hieronder beschrijven de stand van toen.

| Primaire blokkade | Na #48 (`28d8bd8`) | Ronde 2 | Ronde 3 | Nu (ronde 4) | Nieuwe hostports (ref) |
| --- | ---: | ---: | ---: | ---: | --- |
| `native_missing` | 0 | 0 | 0 | 0 | Geen rij wacht alleen op een adres. |
| `handler_missing` | 32 | 28 | 28 | 26 | 104, 177 |
| `behavior_unknown` | 46 | 31 | 30 | 27 | 23, 102, 103 |
| `ui_model_search` | 1 | 1 | 1 | 1 | — |
| `pose_data` | 1 | 1 | 1 | 0 | 163 |
| `other` | 25 | 25 | 25 | 25 | — |
| **Geblokkeerd** | **105** | **86** | **85** | **79** | **6** |

### Ronde 2: wat de host bewijst

De telling betreft de klassieke v0.6-rijen, **niet** een extra machtiging voor
v0.7.1-MDSL of de afzonderlijke portgen-definitie. De nieuwe schakelaars staan
standaard uit; een opdracht vereist een expliciete actie. Onderstaande beperkingen
zijn bewust: geen claim dat de volledige oorspronkelijke functie is gereconstrueerd.

| Ref | Consument, bewijs en begrenzing |
| --- | --- |
| 12, 19 | `weapon_loadout_tick`: één wachtrij, maximaal acht tabelrijen en één transactie per vier ticks (0x3896f–0x38c10). Alleen gewone grants, index `< 0x40` of `0x49`. Het menu controleert eigenaar, model, inventory, ontvangstbewijs en daarna bezit. Geen dubbele gift bij vertraging. Herstel voegt ontbrekende opgeslagen wapens toe; het verwijdert geen extra's. Bij weigering stopt de rij; eerdere geslaagde giften worden niet teruggedraaid. |
| 17 | `weapon_loadout_tick`: begrensde lijst op `+0x3b8`, aantal op `+0x3b4`, eigenaar en bezit opnieuw controleren, volgende geschikte hash kiezen met terugloop. `0x717d7e0` (5 slots) en `0x717ebc0` (8); geen wijziging van de dropvlag. |
| 34, 39–41 | `weapon_gameplay_tick` en `weapon_gravity_filter`: R2-flank, cameratreffer binnen bereik, vasthouden en één impuls bij loslaten. Elke tick opnieuw handle, object en ID toetsen. L1/R1 worden alleen voor het spel gemaskeerd tijdens een actieve greep met afstandsregeling. Bij wisseling, menu of verdwenen doel geen worp. |
| 35–36 | `fx2_hole_tick`: één veld voor twee menu's. Fun heeft voorrang, bij overdracht opnieuw verankeren met de sterkte van Weapons. De proef meet één trekbeweging, geen dubbele kracht. |
| 42–45, 166 | `weapon_gameplay_tick`: te voet, zelfde ped-doel en identiteit, verse gezondheidsdaling, schadevlag voor de lokale speler, meleewapen en maximaal 4,5 m. De proef onderscheidt impuls, explosie en expliciete kill. Geen voertuigscan. `self_powers_tick` bedient de vijf Hulk-woorden en laat andermans instellingen staan. Het is geen bewijs dat een schadevlag in het spel nooit achterblijft. |
| 57 | `teleport_rest_menu_tick` → actie 55/6. Alleen het huidige voertuig; behoud XY en verhoog Z-snelheid tot 15 als die lager is. Lokale keuze naar `vehx` (`0x6f64340`/`0x6f61490`), niet de onbekende oorspronkelijke scalar. Geen voertuig of ongeldige snelheid: geen setter. |
| 99 | `vehsub_spawn_height`: klassebyte `+0xd`, `(flags & 5) == 4` en instappen vereist. Z +400 i.p.v. Z −0,9 voor een geïndexeerd vliegtuig. Niet voor XML, een los model of de UFO. |
| 121 | `fx2_nearby_gravity`: maximaal 16 peds en 16 voertuigen, geen eigen ped/auto of losse objecten. Controle van handle, object, ID en fysica-adressen vóór herstel. Bij Off of buiten bereik alleen de eigen vlag en nog geforceerde scalar terugzetten. |
| 149 | `viceonline_menu_tick`: uitsluitend opdracht 57/4 buiten een sessie, via de bestaande lokale gebruikersfunctie `0x478880`. Filteren, speler opnieuw controleren en pas dan de bijnaam overnemen. Geen automatische probe, geen netwerkverzoek. Een ongeldige naam vervangt niets. |
| 172 | `self_possess_hold_tick`: één poging via de bestaande wissel na 30 aaneengesloten scriptmonsters. Na menu, toetsenbord of L3-combinatie eerst loslaten. Dit is lokaal beleid, niet het v0.6-promptvenster. |

### Ronde 3: de Forcefield deelt de Pinball-machine

| Ref | Consument, bewijs en begrenzing |
| --- | --- |
| 168 | `fun_pinball_tick`: de v0.6-poort `0xed0b..0xed34` kiest moduswaarde en tabelindex. Forcefield wint wanneer die niet Off is; Pinball alleen loopt als waarde 1 met index 1. Forcefield **Push** (waarde 1) loopt nu met index 0 door dezelfde twee gelopen: `.rodata 0xd4780` geeft (9 m)² en `0xd49a0` schaal 1.0, tegen 6 m en 1.7 voor Pinball. Voertuigen één slot op vier met budget 8 en de negen bekende modellen buiten schot; peds: dood of met vlag `0x70374d0` elke tick snelheid, levende maximaal één struikelblast per 20 frames per slot (budget = de moduswaarde). Speler, eigen voertuig en tweede personage blijven buiten de loops; bij Off of een andere speler één keer herstel van de drie vastgelegde velden. **Destroy en Push + Destroy (waarde ≥ 2) blijven inert**: die tak schrijft stat 7 = f7 en heeft geen getranscribeerde blast- of kill-aanroep; er is geen destructieve standaard. De objectloop en de staart (`0x1002f..`, `0x10380..`) zijn voor geen van beide rijen geport. De hosttest `Pinball.test_forcefield_push_runs_the_walks_at_index_zero` controleert de 9 m-grens, schaal 1.0 voor beide loops, het budget, de voorrang boven Pinball en het eenmalige herstel bij Destroy en Off; de oude poort laat de proef falen. Geen PS5-effect gemeten. |

### Ronde 4: de pose van Superman, het tapijt en de vermomde auto

| Ref | Consument, bewijs en begrenzing |
| --- | --- |
| 163 | `self_superman_pose_tick` (self_noclip.c, direct na `self_noclip_tick`): de v0.6-posemachine FUN_0019a193 uit abilities_more.c (`am_superman_pose`) draait op de ped die de Superman-fallback laat vliegen. Volgorde: woordenboek `0x7acdb4fa` aanvragen (bestaat: `0x70d1830`, dan `0x70d12e0`), op frame `% 15 == 2` laden (`0x70d1940`), clip uit het animatieregister van het spel (voorkeur `0x44e21c90`, anders de eerste clip), `IS_ENTITY_PLAYING_ANIM` en met ruimte in de scriptcontext `PLAY_ENTITY_SCRIPTED_ANIM` met het 0x98-byte blok (loop). Uit: alleen op dezelfde ped `CLEAR_PED_TASKS` (te voet) en het woordenboek vrijgeven; een vervangende ped krijgt de herstart, nooit het herstel van de vorige. Het framewoord 0x1823a8 is hier een lokale teller. **De v0.6-vluchtblok 0x3feb3 (zwaartekrachtlatch, sonde, plaatsing van self_air.c) wordt niet gebruikt**: de beweging blijft de op de console gemeten No-clip-fallback met R1/L1/L3. De hosttests controleren de aanroepvolgorde, de slots, het blok, wachten zonder ruimte of clip, de voertuiginstap en de personagewissel. Geen PS5-effect gemeten. |
| 177 | `self_air_surface_tick` (deels): het tapijtwoord 0x18234c kiest alleen al vliegmodus 2 van het gedeelde oppervlakteblok (v0.6 0x415b0/0x416c7, luchtoffset 0x42dd3) en plaatst de ped op de zweefhoogte; stilstaan geeft geen plaatsing, uit geeft niets. **De plank (model, aanhechten, losmaken) is niet geport**: de rij is de luchthelft van "air + board". `Air.test_surface_carpet_alone_hovers_in_air_and_off_stops`. Geen PS5-effect gemeten. |
| 102, 103, 104 | `nearby_more_funny_tick` (hooks.c, na `vehsub_parts_tick` en de Spooner-spawner): de getranscribeerde machine 0x43dc2..0x44f8a (`nm_funny_tick`) draait op de bouwstenen die de port al heeft. Disguise kiest de prop-hash uit de getranscribeerde tabel 0xfb260 via de indexkaart 0x1024bc; Height (cm) gaat als cm/100 in de 14-slot-aanhechting en haakt het eigen prop opnieuw aan als de schuifregelaar wijzigt (0x43f01..0x43f39); Disguise my car is de schakelaar. Volgorde: auto vragen (0x43dc2), alleen een **zichtbare** auto verbergen (0x43e21/0x440fc: een onzichtbare auto is van iemand anders, één weigering per auto), de prop aanvragen bij de Spooner-creator (`spooner_spawn_request_loose_at`, het pad van spawn_moving.c en fun_ufo.c; v0.6's eigen wachtrij FUN_001649b1 en antwoordring 0x146640 zijn niet geport, het resultaat van de aanvraag is de ring), aanhechten met de UFO-volgorde (DETACH, SET_ENTITY_COLLISION, 14-slot ATTACH), opnieuw aanhechten bij een andere hoogte, en op elke uitweg (uit, andere auto) DETACH en de auto weer tonen (0x9af15). **Afwijkingen, bewust**: de spawnbasis (6 m achter de auto, 0,9 m lager) neemt "achter" uit de forward van de zittende speler (+0x50/+0x54, het leespad van de Spooner-creator), niet uit 0x9af4f; bij loslaten blijft de prop als Spooner-object in de wereld (de Spooner-verwijderrijen halen hem weg); de v0.6-tekst "Stap in een voertuig" klinkt hier één keer per schakelperiode in plaats van elke tick; een prop die niet meer bestaat wordt direct losgelaten en opnieuw aangevraagd; uit tijdens het wachten toont de auto meteen. Te voet blijft de vermomming op de auto staan (0x43ecf). `Funny.test_hide_spawn_attach_reheight_and_release`, `Funny.test_off_and_on_foot_touch_nothing_and_refuse_once`, `Funny.test_other_car_leaving_the_car_and_a_dead_prop`, `Funny.test_busy_spooner_waits_and_gives_up_once_per_period`. Geen PS5-effect gemeten. |
| 23 | `aim_point` (weapon_aimbot2.c, FUN_00168371), deels: de keuze Head/Body zet het richtpunt op 0,65 of 0,20 van de hoogte van de doelmatrix (`kAimFraction`, tabel 0xd4af0, v0.6 0x683a2). Dat is v0.6's eigen terugvalpad op 0x6846a; **de skelettak 0x683a7..0x68465 (botnaamcache FUN_0015b716) is niet geport**, dus de port richt altijd op de matrixfractie, nooit op een bot. `Aimbot2.test_aim_at_fraction_switches_the_pitch` controleert de 0,65-fractie tegen de 0,20 van de standaardkeuze. Geen PS5-effect gemeten. |

`Rest.test_native_pairs` controleert nu 71 constanten voor 51 unieke paren,
waarvan 19 constanten voor 16 paren in ronde 2, de zeven pose-constanten van
`abilities_more.h` en de zeven Funny-car-constanten van `nearby_more.h` in ronde 4. `tools/v06_port.py:candidates`
accepteert 6.647 unieke, uitgelijnde koppelingen uit de 6.649 adressen van de
6.831 hashes. Het controleert niet de argumenten. In de lokale referentie-ELF
gaven de volgende modules samen **98 geannoteerde instructies, 0 afwijkingen**:

```sh
for f in abilities_more.h loose_rows.h weapon_funguns.c weapon_funguns2.c \
         weapon_loadout.c inventory_more.c fun_extra2.h self_possess.c \
         self_powers.c teleport_rest_effects.c; do
  python3 tools/v06_port.py --elf "$REFERENCE_ELF" --verify "LeonidaMenu/src/$f"
done
```

Alleen dispatcheroperanden krijgen `+0x400000`. `weapon_gameplay.c` heeft geen
rechtstreeks herkenbare `v0.6 0x…`-annotaties; de host controleert daar de
werkelijke aanroepvolgorde en slots, niet een denkbeeldige extra ELF-match.
De grant op `0x3d14bf0` is een gewone gamefunctie, geen dispatcheradres.

### Inventaris per gebied

De bronbuildkolom telt overeenkomende actieve C-initializers. `—` betekent
niet op de console gemeten; dit is geen telling van mislukte effecten.

| C-tabelbestand | v0.6-werkvoorraad | Rijen in de bronbuild | Hostports | Geblokkeerd | Spelwerking gemeten |
| --- | ---: | ---: | ---: | ---: | --- |
| `menu_spooner.c` | 9 | 9 | 3 | 6 | — |
| `menu_weapon.c` | 46 | 45 (+1 vervallen) | 39 | 6 | — |
| `menu_teleport_rest.c` | 1 | 1 | 1 | 0 | — |
| `menu_tp_move.c` | 1 | 1 | 1 | 0 | — |
| `menu_patches.c` | 24 | 24 | 6 | 18 | — |
| `menu_vehsub.c` | 20 | 20 | 18 | 2 | — |
| `menu_fun.c` | 22 | 22 | 16 | 6 | — |
| `menu_consumables.c` | 76 | 76 | 70 | 6 | — |
| `menu_playermodel.c` | 20 | 20 | 0 | 20 | — |
| `menu_viceonline.c` | 9 | 9 | 1 | 8 | — |
| `menu_self.c` | 25 | 25 | 21 | 4 | — |
| `menu_bodyguard.c` | 16 | 16 | 13 | 3 | — |
| **Totaal** | **269** | **268 (+1 vervallen)** | **189** | **79** | — |

### Historisch: de 25 toevoegingen van #48 (139 → 164)

**13 navigatierijen zijn alleen-lezen.** De port geldt voor het openen van de
lijst, niet voor het toepassen van een item. Er zijn geen nieuwe MCP-opdrachten,
geen consoleproeven en geen nieuwe claims over gedrag op de PS5.

| Ref | Pad en geteste grens |
| --- | --- |
| 1–2 | Spooner → 180/181: de bestandsclient toont begrensde lijsten onder `xml/maps` en `xml/vehicles`. Alleen verversen; geen XML lezen, schrijven of laden. |
| 3 | Spooner → 178/179: 17 categorieën, 1.664 modellen, los van Model Changer. Geen spawnactie. |
| 76–81 | Mission Replay → 107: de zes groepen tonen ieder van de 111 records precies één keer. Labelcache met recordnummer als terugval; geen voortgang verzinnen, replay starten of save wijzigen. |
| 85–88 | Paint → 41: `vc_collect` filtert op de vier v0.6-categoriehashes voor 114/115/84/116. De lijst controleert token en categorie opnieuw; geen actie 28 of index 116 in `kVehCat[111]`. Dit vervangt de onbewezen koppeling van 114/115 aan hele-auto-lijsten. Die generieke lijsten blijven buiten Paint apart. |

**12 rijen hebben een effect- of toestandsconsument.** `Rest` controleert de
script-tick, de afzonderlijke hostproeven en 38 constanten voor 31 unieke
hash/handler-paren in **beide** tabellen via `tools/v06_port.py:candidates`.
Dit is geen bewijs voor een ABI. De lokale `--verify`-controle op `xhair_style.c`,
`fun_ufo.c`, `fun_pinball.c`, `fun_bloodgore.c`, `fun_extra2.h`, `weapon_aimbot2.c`,
`self_powers.c` en `inventory_more.c` vond 55 toetsbare instructies en nul afwijkingen
(dispatcher + `0x400000`). Dat is broncontrole over hele modules, niet het aantal
nieuwe natives. Zo wordt de losse L2-route van `weapon_aimbot2` niet aangezet.

| Ref | Pad en geteste grens |
| --- | --- |
| 11 | `xhair_style_tick` gebruikt het scriptframe voor de widget en herstelt de opgeslagen stijl. |
| 16, 18 | `weapon_loadout_tick` bewaart beide draaglimieten en herstelt alleen bij dezelfde eigenaar en intacte geforceerde waarden. Actie 58/774 leest 111 wapens via `0x770BD74372134FD0` → `0x71791b0` (vijf slots). Alleen een niet-lege, stabiele snapshot vervangt de vorige. Geen grants of restore. |
| 27–28 | `weapon_handling_tick` bewaart, wist en herstelt begrensde velden en afzonderlijke registry-halfwoorden. Tests lezen de hostarena terug en wisselen de eigenaar. Geen doel- of schotselectie. |
| 119–120 | `fun_pinball_tick` en `fun_bloodgore_tick`: filters, begrensde scans, herstel bij uitschakelen; hosttests controleren ook het eigen voertuig en herhaalde treffers. |
| 124–126 | `fx2_hole_tick` gebruikt maximaal 24 nabije peds en 24 voertuigen, maximaal 16 kandidaten per tick. Geen losse objecten. Eigen ped/auto en dubbele handles vallen af; sterkte 1–10, cameraray en terugval, reset bij Off of ontbrekende speler. Niet de volledige objectpool van v0.6. |
| 127 | `fun_ufo_tick` na de voertuigspawner: neemt geen bezette aanvraag over; de host controleert model, aanhechting en afbouw bij teleport. |
| 165 | `self_powers_ghost_tick` stuurt de vuurvlag, effecten en wielsporen aan zonder de Hulk-knoppen te activeren. |

### Definitief geblokkeerd voor deze ronde (`final-blocked`)

Alle 79 resterende rijen blijven `blocked`, ook waar een helper, een
kandidaatnaam of een hostdubbel bestaat. Ronde 3 heeft iedere rij opnieuw
afgezet tegen de bron: alleen 168 bleek een al getranscribeerde, nog niet
aangesloten ingang van een geporte machine. Ronde 4 vond er zes: in Self de
posemachine van Superman (163), al getranscribeerd in abilities_more.c en alleen
nog niet gekoppeld aan de vlucht, en het tapijt (177), dat al door het
oppervlakteblok van self_air.c vloog; in Vehicle de Funny-car-rijen (102, 103,
104), waarvan de machine (`nm_funny_tick`) en de aanhechthelpers al stonden te
wachten op de bouwstenen die de UFO en de Spooner-creator sinds #48 bewezen
hebben; in Weapon de matrixfractie van Aim at (23), die al als v0.6's terugvalpad
in weapon_aimbot2.c stond. De overige rijen missen een
onbekende native, een loadervermogen, een renderer, een sensor, een klok of
netwerkstate; die zijn niet verzonnen. `reason` in de CSV verwijst naar de
specifieke C-annotatie. Hieronder staan de beslissingen na vergelijking met de
[native-tabel](native-table-status.md), de menu-ELF en de lokale consumenten.
De adressen hieronder zijn **zoekresultaten, geen toestemming voor een aanroep**.
Dit is onafhankelijk van de versiegebonden `final-unresolved`-lijst van portgen.

| Groep | Overgebleven refs | Bevinding en ontbrekend bewijs |
| --- | --- | --- |
| Handler | 4, 9, 114 | `_CREATE_PED_WITH_FLAGS` (`0x705e460`) is geen bewezen vervanger voor de meerdelige ped-job (`0x2ec0430`/`0x1d07e80` met extra argumenten). Geen productieprovider voor invoer, dieren of zombies met een geldige voltooiing. |
| Handler | 5, 174 | `DELETE_PED` (`0x7033b20`) kent de eigenaar niet. Zonder eigen dieren- of kloonlijst met generatiecontrole kan een andere ped worden verwijderd. |
| Handler | 8 | `CREATE_PICKUP` (`0x7019370`) levert geen bewijs voor een stashtas, de inhoud, de opdrachtgever of het antwoord van de taswachtrij. |
| Handler | 101 | `SET_VEHICLE_MOD_KIT` (`0x7196de0`) vervangt niet de tokenpool van `0x63de9`, de 117 categorieën in vaste volgorde en de uitsluiting van XML-herstel. |
| Handler | 109 | De vier slots van `0x717a0b0` horen bij de context van `bodyguard_more.c`. `0x71860f0` bewijst evenmin de opties, peduitsluitingen en voltooiing voor actie 45/1. Geen algemene NPC-gift. |
| Handler | 116–118, 138 | `_REMOVE_OUTFIT_KIT_FROM_PED` (`0x6fac210`) vereist een bekende kit, geen bewezen complete garderobewis. Ook geen selectie en herstel voor dichtstbijzijnde, nabije of doorlopend bijgewerkte peds. |
| Handler | 128 (zes sixpacks) | `0x6f68e40` leest een draagstatus, maar creëert geen gekoppeld object. De zes giften missen de tweede stap (`0x14cc2`/`0x14cfc`); zie hieronder. |
| Handler | 130, 139, 144–145 | Uitlezen (`0x6faeaa0`) of variant maken (`0x7059cb0`) levert geen herstelbare garderobe, geldige random-selectie of bevestigde doelwissel naar Jason/Lucia op. |
| Handler | 154 | Hoofdpositie/projectie (`0x703d7c0`/`0x6f87400`) zonder bewezen uitparameters, zichtbaarheid en tekstbeheer is geen naamlabel. `g_voTagOn` publiceert alleen de aanvraag. |
| Handler | 155–156 | `session_overlay.c` levert kleur en formattering, geen blijvende HUD-laag met aan/uitbeheer. Netwerktijd (`0x7021ba0`) is noch pakketleeftijd noch ghost-fout. |
| Handler | 190 | `_CREATE_VEHICLE_FROM_SETUP_ASYNC` (`0x7198bf0`) en taak `0x712b5b0` bewijzen geen groep-8-paar van auto en bestuurder met compensatie bij een bezette stoel of mislukte spawn. |
| Gedrag | 6–7 | `REMOVE_BLIP` (`0x7113d60`) of `DELETE_ENTITY` (`0x6f5b2c0`) selecteert niet veilig eigen objecten, peds en voertuigen. Geen brede verwijdering op afstand alleen. |
| Gedrag | 13–15 | De lijst van 17 heeft geen oude transformaties of oorspronkelijke bezitsset. `0x718c220` wist per categorie en bewijst geen omkeerbare reset. |
| Gedrag | 33, 37–38 | Geen betrouwbare modelkeuze, streaming en voltooide ped-/voertuigspawn bij een schot. De cameraray maakt een geprojecteerd eindpunt niet tot een geldige grondtreffer. |
| Gedrag | 100 | `spawn_nearby` kent de timers, niet de geldige stijltokens. |
| Gedrag | 115, 173, 191 | Geen beheer van de zombielijst. De kloonkandidaten `0x7038160`/`0x7056230` zijn asynchroon; geen bewezen voltooiing of overname van uiterlijk en relatie. |
| Gedrag | 131–135 | Geen accessoiremasker, volgorde voor wapenherstel bij modelwissel, diergebonden R2-filter of gecontroleerd herstel van animatiesets. Ref 19 weigert juist een ander model. |
| Gedrag | 136–137, 140–143 | Ontbrekende slotindeling, eerder uiterlijk en bevestiging van een modelwissel. `CLEAR_PED_DECORATIONS` (`0x7063680`) selecteert niet uitsluitend tatoeages en is geen outfit-ABI. |
| Gedrag | 146–148 | Geen stabiele levensduur of terugdraaiing van de gekopieerde modelgegevens, gang en stem van beide protagonisten. |
| Gedrag | 179 | De impuls van 42 bewijst noch de Smash-doelfilters noch de afzonderlijke lift- en slamwaarden van de aanvraag `0x104`; `self_air_smash_request` zet alleen het fasewoord en geen tick verbruikt het. Geen destructieve standaard. |
| UI en modelzoeker | 160 | Eerst de modelzoeker (menu 0x67a0e) met omkeerbaar bitbeheer op component +0xb9; de port kan geen menu-interne v0.6-code aanroepen. |
| Overig | 60–70 | `patches_extra2` en de keuzewoorden zijn niet de loader. Bootbits, buildcontrole, exclusieve patchkeuze en teruglezing van oorspronkelijke bytes ontbreken per CSV-rij. Geen loaderwijziging. |
| Overig | 71–75 | `GET_FRAME_COUNT` en `GET_FRAME_TIME` hebben geen gekoppeld PS5-adres. Een pad- of scriptcounter is geen onafhankelijke renderklok. Temperatuurnamen betreffen het weer, geen CPU/GPU of ventilator. |
| Overig | 82–83, 129 | Een missienaam bewijst geen gespeelde missie of herstelbare replaybackup. `playermodel_more` kan een buffer schrijven, maar bewaart niet bewezen alle bestaande `outfits.cfg`-velden. Geen savewijziging. |
| Overig | 150–153, 157 | Geen bewezen rolwisseling, levenscyclus en afstandsbeheer van gespiegelde peds/auto's, schade-eigendom of onderhandelde sessiestatus. Geen fictieve online toestand. |
| Overig | 195 | `0x7133f10` is een rijtaak, niet het bewijs dat de chauffeur op de juiste plek start, instapt en naar het waypoint rijdt. De vereiste consoleproef valt buiten deze ronde. |

Twee deels-poorten tellen niet meer als geblokkeerd maar missen nog wel een deel: de plank van het tapijt (177) heeft geen modelhash of levenscyclus in de port, en de skelettak van Aim at (23) blijft ongepoort omdat botindex en wereldpositie (`0x703c5b0`/`0x6f6f5e0`) geen twee gevalideerde botsleutels zijn. Beide staan in de ronde-4-tabel hierboven met hun begrenzing.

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

**8 van 9 geport op de host; alleen 160 geblokkeerd.** Refs 159 en 175
zijn toegevoegd aan de geporteerde rijen (hele CSV bij die stap: 69 geport,
200 geblokkeerd, 0 open); ronde 4 voegde de pose van Superman (163) toe en
telde de luchthelft van het tapijt (177) als deels-poort. Geen van deze
wijzigingen levert PS5-bewijs.

`python3 tests/test_v06_parity.py SelfW01 -v` draait de aanvullende controles
ook los van de inventaris. Ze gebruiken `self_menu_item()` met de echte tabel,
`change()` uit `pad.c` en de effectticks. De host vervangt de spelgrens en de
UI-feedback; hij simuleert niet de hele pad-hook. De integratietest controleert
de aanroepplekken in de bron. De test voor de ene resterende blokkade (160)
telt niet als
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
| 163 | De pose draait nu op de ped van de No-clip-fallback (self_superman_pose_tick). Meet in beeld of de vliegclip speelt zonder te haperen, het hoogteverschil met R1/L1 en L3, botsingen en of de taak en het woordenboek na wissel en uitzetten zijn vrijgegeven. De v0.6-vluchtblok zelf blijft ongepoort. |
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
