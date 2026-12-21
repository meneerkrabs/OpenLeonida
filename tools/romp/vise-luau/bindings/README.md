# VISE voor Luau op de host

De host registreert alle functies die de twee aangeleverde scripts rechtstreeks aanspreken. **Geen van beide originelen bereikt een tick.** ViceCam heeft een moduleloader en zestien modules nodig. De Web Swing-template bevat een lege toekenning. De rookproeven laten apart zien welke paden met vervangende invoer werken.

## Dekking

De referentie is VISE `plugins/luau/src/plugin.cpp`. `inventory.sh` leest de functienamen uit de registraties met grep en vergelijkt die met de werkelijk geregistreerde functies in een Luau-VM. De telling omvat 250 expliciet benoemde `vise.*`-functies en `vise.wait` (debugnaam `WAIT`). Metadata, constanten en globals tellen niet mee. Alle **251/251** namen zijn geregistreerd. De host voegt drie namen toe. De inventaris controleert aanwezigheid. Onder implementaties tellen ook de exacte VISE-resultaten bij een ontbrekende backend. Die leveren geen toegang tot het spel. Geen naam uit de lijst is in de referentie als legacy of deprecated gemarkeerd.

| Bereik | Geïmplementeerd | Stub | Niet geregistreerd | Totaal |
|---|---:|---:|---:|---:|
| Bestaande VISE-functies | 34 | 44 | 0 | 78 |
| Toegevoegde functies | 47 | 126 | 0 | 173 |
| VISE totaal | **81** | **170** | **0** | **251** |

De 126 nieuwe stubs vragen de vermelde capability op en geven altijd `nil, "unavailable"`. De host publiceert 254 functies inclusief de drie uitbreidingen.

| VISE-leden onder `vise` | Host | Gedrag en grenzen |
|---|---|---|
| `log` | Geïmplementeerd | INFO met expliciete lengte, zonder logger geen actie |
| `on_tick`, `on_unload` | Geïmplementeerd | Maximaal acht per soort. Tick krijgt seconden, unload krijgt `reload` of `shutdown` |
| `timer.after`, `every`, `cancel`, `clear` | Geïmplementeerd | 64 timers per VM. Vertraging in ms. Cancel geeft een boolean, clear het aantal verwijderde timers |
| `time.clock` | Geïmplementeerd | Geïnjecteerde `now_us(clock_ctx)` gedeeld door 1 000 000. Zonder klok `nil, "unavailable"` |
| `joaat`, `joaat_lit`, `mm3_64` | Geïmplementeerd | Jenkins met ASCII-kleine letters of letterlijk, beide als u32-getal. MurmurHash3 x64_128 met seed 0, laagste 64 bits als `0x` en 16 hoofdletterhexcijfers. Normaliseert ASCII-hoofdletters en backslashes |
| `input.is_key_down`, `is_down`, `just_pressed` | Geïmplementeerd | Capability `keyboard`, provider voor VK-codes 0–255 en naamomzetting. Zonder invoer false |
| `input.pad_axis`, `pad_is_down`, `pad_just_pressed`, `pad_connected`, `pad_type`, `pad_name`, `pad_backend` | Geïmplementeerd | Lokale capability `gamepad` en providers. Zonder invoer 0, false of bij metadata `nil, "unavailable"` |
| `storage.get`, `set`, `remove`, `clear`, `keys` | Geïmplementeerd | Geheugen per VM, gekopieerde data en gesorteerde sleutels. Geen opslag op schijf of overdracht bij reload |
| `events.on`, `off`, `emit` | Geïmplementeerd, lokaal | Maximaal 32 luisteraars per VM. Exacte naam, synchrone levering van een datakopie. Geen wildcard, wachtrij, andere VM of hostbus |
| `hot.keep`, `take` | Geïmplementeerd | Manager verzorgt de momentopname. Zonder provider doet keep niets en geeft take nil |
| `native.available`, `call`, `handle_valid` | Geïmplementeerd, beperkt | Capability `natives` en invoke-callback. Namen vereisen ook `resolve_native_name`. Handle is 16 bytes met minstens één niet-nulbyte |
| `ui.*` (30 functies) | Stub | Vraagt `ui` op. `available()` geeft false, `viewport_size()` geeft 0, 0. Overige functies, waaronder `on_hud`, `draw_line`, `draw_rect`, geven `nil, "unavailable"`. Geen callbacks of rendering |
| `audio.*` (11 functies) | Stub | Vraagt `audio` op. Play, play_at, move, stop, playing, listener, bank_register, bank_loaded, bank_unregister, engine_bind en engine_unbind geven `nil, "unavailable"` |
| `gameui.available`, `status`, `phone.is_open` | Stub | De eerste twee rapporteren de capability `gameui`. Zonder telefoonbridge geeft `is_open()` altijd false, zoals de VISE-fallback |
| `version`, `platform`, `stats` | Geïmplementeerd | VISE 0.2.0, ABI uit `vise.h` (1.10), engine `luau`. Platform `windows`, `linux` of `unknown`. Statistieken voor één VM |
| `perf.now_ms`, `reset`, `stats` | Geïmplementeerd | Klok in ms, tickaantal, laatste, gemiddelde en maximale dt in ms. Lege lijst `scripts` |
| `time.now`, `date`, `diff` | Geïmplementeerd | Luau `os.time` en `os.date`. Diff trekt direct af, tweede argument standaard nul |
| `exports.provide`, `revoke`, `has`, `list`, `call` | Geïmplementeerd | Gesorteerd register van 64 functies per VM, aanroepdiepte 8 |
| `memory.read`, `read_string` | Geïmplementeerd | Capability `memory` en optionele provider. Luau-buffer van 1–4096 bytes of string tot 4096 bytes |
| `native.resolve` | Geïmplementeerd | Capability `natives` en `host->resolve_native_name`. Geeft `0x` met 16 hoofdletterhexcijfers of nil |
| `anim.hash` | Geïmplementeerd | Geheel u32-getal, hexstring met 1–8 cijfers of JOAAT van een naam. Negeert spaties en tabs aan beide uiteinden |
| `weapon.*` (5) | Zonder backend | `weapon`. Beschikbaarheid false. Catalogi geven `available=false`, `count=0`, `capacity=0` en een lege lijst `weapons` of `ammo`. Find en default_ammo geven nil |
| `vehicle_addons.list`, `has` | Zonder backend | `vehicle_addons`. Zonder pakketmap een lege lijst en false |
| `item.*` (4) | Zonder backend | `item`. Beschikbaarheid en registratie false, lege lijst. Register_wheel_item geeft `false, "item catalog unavailable"` |
| `shop.*` (6) | Zonder backend | `shop`. Beschikbaarheid false, nul collecties, lege lijst. Add_item, remove_item en clear geven `false, "shop catalog unavailable"` |
| `spawn.*` (10) | Zonder backend | `spawn`. Available, is_enabled en remove geven false, stats nil, clear 0. Set_enabled, add_rule en de drie on-functies geven `false, "spawn interception bridge unavailable"` |
| `gameui.generation`, `menu.poll_cmd` | Zonder backend | `gameui` geeft generatie 0, `menu` geeft nil |
| Overige `gameui.*` (82) | Stub | `gameui`, inclusief save_get/set, beide phone-contactnamen, map, pause, phone, radio en settings |
| Overige `anim.*` (26) | Stub | `anim`, inclusief graph en pose |
| `native.interface_call`, `story.*` (9), `wardrobe.*` (4) | Stub | `natives` |
| `menu.sync`, `subtitle.show`, `subtitle.clear`, `wait` | Stub | Respectievelijk `menu`, `subtitle` en `script_tick`. Geen coroutine-yield |
| `register_tick`, `camera.available`, `camera.status` | Hostuitbreiding | Alias voor `on_tick` en twee capability-stubs. In VISE heet alleen de interne C++-functie `register_tick` |

## Voorbeeldscripts

- ViceCam gebruikt 14 functies. Bestaand waren log, hot.keep/take, input.pad_axis/pad_is_down en native.available/call/handle_valid. Toegevoegd zijn events.on, on_tick, on_unload, gameui.phone.is_open, ui.on_hud en ui.viewport_size. De laatste drie zijn stubs. De naam `vise.mods.restore_all` op regel 471 is een eventstring. Regels 164–166 gebruiken de alias `gameui`. De manager heeft geen `require`, de bestanden uit regels 13–28 ontbreken en de lokale eventbus ontvangt geen externe restore. Echte camera-, pad- en HUD-werking is niet aangetoond.
- Web Swing gebruikt 19 functies. Bestaand waren log en native.call. Toegevoegd zijn on_tick, on_unload, time.clock, joaat, mm3_64, input.is_down/is_key_down/just_pressed, ui.on_hud/viewport_size/draw_line/draw_rect en audio.play_at/playing/move/stop/listener. Alle negen UI- en audiofuncties zijn stubs. De generator moet DICTS, CARRIER, STRANDS en FAN invullen. Het echte script vereist verder een klok, naamresolver, native backend en invoer.
- Timer en storage komen in deze twee bestanden niet rechtstreeks voor. Hun tests staan in `tests/extended.luau` en `loader/tests/test.c`. De inventaris omvat uitsluitend de aangeleverde bronbestanden.

## Aansluiten en afwijkingen van VISE

Gebruik één `vise_lua_bindings_t` per VM, initialiseer met `vise_lua_bindings_init` en registreer eenmaal via `vise_lua_bindings_register` vóór het bevriezen van de globals. Houd state, host en providercontexten geldig tot na `lua_close`. De providertabellen worden gekopieerd. Alle gepubliceerde tabellen zijn alleen-lezen. Zie de C-header `src/vise_lua_bindings.h` en de loader.

De manager vraagt `script_tick` en registreert één hostcallback voor alle scripts. De meegeleverde host biedt die capability zelf. Elders moet de host haar expliciet aanbieden. Een ontbrekende of falende query geldt als afwezig. Bij ontbrekende tickondersteuning geeft de losse registratie of planning `nil, "unavailable"` en weigert de manager te starten. Hashes, lokale events, storage en de geïnjecteerde klok hebben geen externe dienst nodig. Een positieve UI- of audiocapability installeert geen backend.

De manager roept `vise_lua_bindings_tick` en `vise_lua_bindings_unload` beschermd aan. Buiten de manager moet de integrator dat zelf doen. Een globale `on_tick` blijft de fallback als geen handler is geregistreerd. Registreer tijdens initialisatie. Er is geen coroutine-wachtfunctie. De manager deelt één budget per scriptstap. Een fout in een tickhandler stopt die stap en telt voor de watchdog. Unload draait in omgekeerde volgorde na geslaagde vervanging of bij shutdown. Een mislukte kandidaat vervangt de oude VM niet.

Timers gebruiken de verstreken ticktijd, onafhankelijk van de klokprovider. Ongeldige of negatieve dt wordt nul. Geldig zijn 0–86 400 000 ms, met minimaal 1 ms voor every. Vervallen timers lopen vóór tickhandlers, hoogstens eenmaal per stap en in registratievolgorde. Tijdens een callback toegevoegde timers wachten tot de volgende stap. Een falende timer wordt verwijderd en de hostlogger krijgt de fout. Gewone timer- en unloadfouten tellen niet als tickfout. Budgetoverschrijdingen blijven zichtbaar voor de manager.

De invoerprovider bepaalt de naamgeving. Voor `just_pressed` wordt de vorige en huidige toestand per opgevraagde VK-code bijgehouden. Voor de pad geldt een limiet van 32 verschillende namen van 1–32 bytes per VM, inclusief onbekende namen. De eerste waarneming van een ingedrukte knop telt als flank. Herhaling binnen dezelfde tick geeft dezelfde flank. Tijdens initialisatie geven beide flankfuncties false. De padprovider vereist nu ook bij de bestaande twee functies `gamepad`.

Storage accepteert 256 sleutels van 1–128 bytes zonder NUL. `set(k,nil)` verwijdert, `get` geeft nil bij afwezigheid. Waarden zijn booleans, eindige getallen, strings zonder NUL tot 16 KiB, aaneengesloten arrays of tabellen met stringsleutels. Grenzen per waarde zijn diepte 8 en 1024 knopen. De VM-quota vervangen de aparte VISE-limiet voor geserialiseerde opslag. Lokale eventpayloads gebruiken dezelfde kopieerregels. Een fout in een listener breekt die emit af.

### Lokale tijd, exports en providers

`stats` telt ticks sinds de start en toont de aantallen listeners, timers en opslagsleutels. `uptime_ms` meet vanaf de eerste tick via `now_us(clock_ctx)` en blijft nul zonder klok of bij een klokstand vóór het startpunt. Ook `perf.now_ms()` geeft zonder klok nul. De tickduren zijn afgeleid van dt in seconden. Ze meten geen CPU-tijd. `perf.reset()` wist alleen de perf-tellers.

`time.now` en `time.date` gebruiken de globale Luau-tabel `os`. Zonder de gevraagde functie volgt `nil, "unavailable"`. Tijdargumenten moeten eindig zijn met absolute waarde maximaal 10¹⁵, numerieke datumvelden van year tot sec maximaal 10⁶. Een niet-representeerbare datum geeft een Luau-fout. `time.diff` behoudt fracties van seconden.

Exports zijn lokaal en synchroon. Namen volgen de sleutelregels van storage. Opnieuw aanbieden vervangt de functie. Per aanroep zijn maximaal 16 argumenten en 16 resultaten toegestaan. Beide groepen krijgen afzonderlijk de kopieerregels en het knopenbudget van storage. De beschermde aanroep herstelt de diepteteller voordat een fout wordt doorgegeven. Na de unloadcallbacks geeft de host alle exportreferenties vrij.

De optionele `cfg.memory` wijst naar `vise_lua_memory_ops_t`. De callbacks ontvangen `ud` en een u64-adres uit een geheel getal, decimale string of hexstring. De provider bepaalt welke adressen leesbaar zijn. `read` vult precies `len` bytes. `read_cstring` meldt de lengte zonder NUL via `out_len`, maximaal `cap`. Niet-nul betekent succes. Leesfouten geven nil, een ontbrekende capability of callback geeft `nil, "unavailable"`. De meegeleverde loader levert geen geheugenprovider.

De gameui-stubs, ook save_get/set, gebruiken de uniforme hostfout. VISE gebruikt daar soms `false, "game ui bridge unavailable"`. Er zijn geen globale `WAIT`, `require`, pakketmetadata of animatieconstanten.

## Native-contract

Directe targets gebruiken `0x` of `0X` met 1–16 hextekens en waarde groter dan nul. De meegeleverde host vult de optionele naamresolver niet in. Een ontbrekende naam of mislukte native geeft een Luau-fout die via `pcall` kan worden opgevangen. De backend moet tijdstip, rechten, hashes, signaturen en bufferlengtes controleren. Gebruik vertrouwde scripts.

Kommalijsten rond een verplichte `->`, maximaal 32 in- en 4 uitvoerslots. Beide lijsten mogen leeg zijn. Ondersteund zijn `i32`, `u32`, `b/bool`, `f32`, `i64`, `u64`, `h/handle` en `v3/vec3`. Voor 64-bit invoer werken ook decimale en hexstrings. Uitvoer is een getal voor i64 (mogelijk precisieverlies) en 16 hoofdletterhexcijfers met prefix 0x voor u64. Handles gebruiken twee little-endian slots. Vec3 gebruikt drie getallen met x/y in het eerste slot en z in het tweede.

Alleen als argument werken `str/string` (NUL-vrije tekst met tijdelijke afgesloten kopie), `buf/buffer` en `sbuf` (niet leeg). Luau beheert de tijdelijke buffers. Bij verkeerde uitlijning volgt een kopie met terugschrijven, met 16-byte-uitlijning op offset 0 voor buf en +8 voor sbuf. Herhaalde buffers delen een pointer. Gemengd gebruik van dezelfde buffer is ongeldig. Pointers zijn uitsluitend tijdens de call geldig. Stringreturns zijn geweigerd omdat veilig lezen van vreemde pointers ontbreekt.

## Offline verificatie vanuit de werkmap

```sh
bindings/scripts/build_host.sh
bindings/scripts/build_ps5.sh
```

De hostbuild gebruikt lokale Luau-bron met C-linkage in `bindings/build/work2-c`. De afzonderlijke `le_load`-proef gebruikt `luau/build/host/src/luau_embed.o` en `libluau.a`. ASan en UBSan instrumenteren de eigen code en runtimeproeven. De Luau-archieven, de losse embedproef en de inventaris zijn ongeïnstrumenteerd. De PS5-build gebruikt alleen `-c`, `llvm-readelf -h` en `llvm-nm -u`. De hostbuild draait ook `tests/api_test.luau` en de inventaris. Zie `out.md` voor de resultaten en de vergelijking met de oorspronkelijke symboollijsten.
