# OpenLeonida-backend voor de VISE-runtime

De adapter vertaalt een VISE-nativehash naar een handleradres en geeft maximaal zestien ruwe argumenten synchroon door op de script-tick. De integrator levert de tabel en het transport. De bibliotheek gebruikt geen heap, stdio, netwerk of gedeelde veranderlijke toestand.

## Bestanden en bouwen

| Bestand | Rol |
| --- | --- |
| `include/ps5_vise_backend_openleonida.h` | Nieuwe C-API met C++-linkageguard, callbacks, tabel en statistieken |
| `src/ps5_vise_backend_openleonida.c` | Nieuwe adapter en tijdelijke menu-hook |
| `tests/host_test.c` | Nieuwe adaptertests met neptransport en de echte host |
| `build_host.sh`, `build_ps5.sh` | Nieuwe buildscripts, uitvoer onder `build/` |
| `README.md` | Aansluiting, bronnen en meetplan |
| `include/ps5_vise_host.h`, `src/ps5_vise_host.c` | Ongewijzigde kopieën van de runtime onder `in/` |
| `in/`, `vendor/` | Alleen-lezen invoer met runtimevoorbeeld en VISE SDK |

De runtime heeft al een eigen `tests/host_test.c`. Hernoem de adaptertest bij samenvoegen bijvoorbeeld naar `tests/backend_openleonida_test.c` en pas het testcommando aan.

```sh
./build_host.sh
SAN=0 ./build_host.sh
./build_ps5.sh
cmp include/ps5_vise_host.h in/include/ps5_vise_host.h
cmp src/ps5_vise_host.c in/src/ps5_vise_host.c
```

De host gebruikt `CC` (standaard `cc`) en draait eerst met `-O2`, daarna met ASan en UBSan. Alleen `SAN=0` slaat de tweede run over. Beide scripts gebruiken `VISE_INCLUDE` indien gezet, anders eerst `../VISE/sdk/include` als die map bestaat en vervolgens `vendor/VISE/sdk/include`.

Het PS5-script gebruikt `PS5_PAYLOAD_SDK` (standaard `$HOME/ps5-payload-sdk`). In de lokale SDK-bronboom (`host/bin`) ontbreekt `host/target/include/string.h`; het script voegt dan de aanwezige `include/freebsd` van dezelfde SDK als systeemmap toe. Met `PS5_PAYLOAD_SDK=$HOME/ps5-payload-sdk-install` (geïnstalleerde SDK: `bin/` in plaats van `host/bin/`, zoals bij de loaderbuild) is die omweg niet nodig; het script herkent beide indelingen. Het maakt uitsluitend twee objecten onder `build/ps5/` en controleert met `file` en `llvm-nm` het formaat, de zes backendfuncties en de toegestane externe symbolen.

## Aansluiten in het spelproces

```c
#include "ps5_vise_backend_openleonida.h"

extern int ol_action_native(uintptr_t handler, const uint64_t *args, int slots, uint64_t out[4]);

static int send_native(void *ud, uint64_t handler, const uint64_t slots[PS5_OL_MAX_SLOTS],
                       uint32_t n, uint64_t lanes[4])
{
    (void)ud;
    return ol_action_native((uintptr_t)handler, slots, (int)n, lanes) > 0 ? 1 : 0;
}

static int deny_raycast(void *ud, uint64_t hash)
{
    (void)ud;
    return hash == UINT64_C(0x5CE1AA79C886F927) || hash == UINT64_C(0xAEF704E212175383);
}

void init_runtime(ps5_vise_host_t *host, ps5_ol_backend_t *be, ps5_ol_table_t *table)
{
    ps5_ol_backend_config_t cfg = {
        .ud = table, .lookup = ps5_ol_table_lookup, .send = send_native,
        .deny = deny_raycast
    };
    ps5_ol_backend_init(be, &cfg);
    ps5_vise_host_init(host, ps5_ol_backend_base(be));
    ps5_ol_backend_install_host_hooks(host);
}
```

Sorteer de tabel op oplopende, unieke `uint64_t`-hashes. Verwissel de eerste twee TSV-kolommen bij het vullen van `{hash, handler}`. Controleer de spelbuild voordat je de tabel gebruikt. De wrapper roept alleen `ol_action_native` aan en levert 0 of 1. Een andere brug kan met een negatieve waarde een eigen transportfout melden. De adapter verplaatst geen werk naar een andere thread.

Init kopieert de configuratie en wist de tellers. Bij `cfg == NULL` zijn alle callbacks leeg. Houd host en backend op vaste adressen en laat tabel, entries en userdata minstens zo lang leven als de aanroepen. Alle callbacks delen `cfg.ud`. Gebruik voor extra toestand een eigen struct met een lookup-wrapper die `&state->table` doorgeeft. Serialiseer toegang per instantie op de script-thread.

Zonder callback meldt alleen `natives` beschikbaarheid, en alleen met zowel lookup als send. Een eigen capability-callback vervangt die controle volledig en krijgt de naam met lengte. Behandel NULL veilig en ga bij namen en logberichten nooit uit van een afsluitende nul. Kopieer berichten binnen de callback als ze langer nodig zijn. De host zet een ontbrekende naam om in een lege string en behoudt de opgegeven lengte. Geef via de host dus lengte nul mee bij NULL. Zonder menu-callback is het menu gesloten.

## Herkomst van het aanroepcontract

| Aanname | Bron |
| --- | --- |
| De handler is een absoluut functieadres in het spelproces. De code cast rechtstreeks naar een functiepointer zonder een basisadres op te tellen. | `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/native_call.c:5-9`, `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/natives.h:34-41` |
| De tabel koppelt runtime-adres aan hash. Nativehashes in deze build zijn geen joaat van de naam. De tabel kan onvolledig zijn. | `/path/to/home/projects/openleonida-mcp/tools/game/native_handlers.tsv:1`, `/path/to/home/projects/openleonida-mcp/COORDINATION.md:81` |
| Alleen op de script-tick. De VISE-aanroeper moet de actieve script-thread gebruiken. | `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/native_call.c:1-2`, `vendor/VISE/sdk/include/vise.h:431-435` |
| Maximaal zestien slots. De MCP-voorkant begint met zestien nullen en vult alleen de aangeleverde slots. | `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/native_call.c:7`, `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/mcp_protocol.c:62-74,196-204` |
| Een slot is een rauw qword. Een Entity beslaat er twee. Een f32 gebruikt de lage 32 bits met een nul in de hoge helft. Alleen de MCP-voorkant ontleedt hex, decimaal, `f:` en `@N` (scratchadres). | `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/natives.h:8-16,76-84`, `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/mcp_protocol.c:12-15,37-60` |
| `nat_result` begint met 32 nulbytes. De handler kan die overschrijven. Het transport kopieert vier lanes zonder aantal geldige resultaten. MCP formatteert het adres met acht en iedere lane met zestien hextekens. | `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/natives.h:25-41`, `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/native_call.c:8-10`, `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/mcp_protocol.c:207-220` |
| De Mac-route gebruikt JSON-RPC en een mailbox. De adapter heeft alleen de synchrone functieaanroep nodig. | `/path/to/home/projects/openleonida-mcp/mcp/server.py:308-316`, `/path/to/home/projects/openleonida-mcp/mcp/teleport.py:1-7`, `/path/to/home/projects/openleonida-mcp/mcp/menu_rpc.py:55-59`, `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/rpc_box.h:1-3,10-23` |
| Gebruik `call_fn` alleen voor gewone functies. Deze route geeft RAX terug en liet de menutick hangen bij een native-adres. | `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/mcp_protocol.c:266-279`, `/path/to/home/projects/openleonida-mcp/COORDINATION.md:55-59` |
| Na de twee raycasts via `native_call` verdween het spelproces. Blokkeer beide hashes met de deny-hook zoals hierboven. Zonder hook blokkeert de adapter niets. | `/path/to/home/projects/openleonida-mcp/COORDINATION.md:367`, `/path/to/home/projects/openleonida-mcp/tools/game/native_handlers.tsv:2435,4496` |
| `ATTACH_ENTITY_TO_ENTITY` vraagt veertien invoerslots en past dus niet. | `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/ship_deck.c:1306-1308` |
| PLAYER_ID geeft 0 in lane 0. PLAYER_PED_ID levert twee qwords die met een derde slot 1 naar GET_ENTITY_COORDS gaan. | `/path/to/home/projects/openleonida-mcp/tools/game/native_handlers.tsv:1013,2621,2819`, `/path/to/home/projects/openleonida-mcp/COORDINATION.md:45-53`, `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/teleport_wv.inc:22-25` |
| SET_WEATHER_TYPE gebruikt zeven slots, CLEAR_WEATHER_TYPE_PERSIST nul. De broncode geeft de volledige slotindeling. | `/path/to/home/projects/openleonida-mcp/tools/game/native_handlers.tsv:36,6147`, `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/world_weather.c:8-15,22-26` |

De eerste handlehelft `0x3fed6d54ba05b900` komt uit de aangeleverde consolegegevens. De test kiest zelf de tweede helft, coördinaten en weerhash. De overige testpatronen dienen om bitverlies en onbedoeld overschrijven zichtbaar te maken.

## Status en resultaten

De eerste toepasselijke rij bepaalt de uitkomst. Bij elke fout blijven `returns` en `return_count` intact. De adapter laat `args` altijd ongemoeid.

| Situatie | `vise_status_t` | Teller en eigen log |
| --- | --- | --- |
| Backend of context NULL, context te klein, flags ongelijk aan nul of meer dan 32 slots | `VISE_ERR_INVALID_ARG` | `rejected` als er een backend is |
| Lookup of send ontbreekt | `VISE_ERR_UNAVAILABLE` | `rejected` |
| Deny blokkeert de hash | `VISE_ERR_NOT_SUPPORTED` | `rejected` |
| Lookup mislukt of adres nul | `VISE_ERR_NOT_FOUND` | `not_found`, WARN met hash |
| Bekende native met 17 t/m 32 slots | `VISE_ERR_NOT_SUPPORTED` | `rejected`, geen afkapping |
| Send geeft een negatieve waarde | `VISE_ERR_UNAVAILABLE` | `transport_errors`, ERROR |
| Send geeft nul | `VISE_ERR_INVALID_ARG` | `rejected`, WARN |
| Send geeft een positieve waarde | `VISE_OK` | `ok`, geen log |

Iedere aanroep die de adapter met een geldige backend bereikt telt eenmaal mee in `calls`. De vier uitkomsttellers tellen samen op tot `calls` modulo 2³². De runtime kan zelf eerder stoppen, bijvoorbeeld bij een NULL-context in `src/ps5_vise_host.c:56-61`.

**Waarom vier lanes?** `return_count = 4` beschrijft de beschikbare transportbuffer, ook bij een void-native. Het zegt niets over het aantal betekenisvolle waarden. De ABI reserveert vier slots (`vendor/VISE/sdk/include/vise.h:357-370`). De scalaire lezers controleren de index tegen de opgegeven grens (`vendor/VISE/sdk/include/vise.hpp:96-125`). De handle- en vec3-lezers begrenzen het aantal op vier en lezen twee opeenvolgende qwords als die passen (`vise.hpp:127-151`). Geen van deze lezers eist een exact aantal. `vendor/VISE/sdk/include/vise_natives.hpp:3-20` begint de gegenereerde hashcatalogus. Het hele bestand bevat geen gebruik van `return_count` of `returns[`. Lees alleen de slots die de betreffende native definieert.

## Menu-hook en upstream-voorstel

`include/ps5_vise_host.h:14-19` mist een callback voor de menustatus. `src/ps5_vise_host.c:64-70` meldt altijd gesloten. Installeer daarom na elke hostinitialisatie de tijdelijke hook. Die controleert bij elke vraag de huidige `h->be->invoke_native` voordat hij userdata als OpenLeonida-backend leest. Bij een vreemde of ontbrekende backend blijft de uitkomst nul. Een ontbrekende uitvoerpointer geeft `VISE_ERR_INVALID_ARG`.

Voorgestelde wijziging voor upstream, hier niet toegepast. Voeg het veld achteraan toe, bouw alle gebruikers van de struct opnieuw en vul het veld in de adapter met een wrapper voor `ps5_ol_backend_is_menu_open`. Daarna kan de tijdelijke hook vervallen.

```diff
--- a/include/ps5_vise_host.h
+++ b/include/ps5_vise_host.h
@@ -18,2 +18,3 @@
     int32_t (*has_capability)(void *ud, const char *name, size_t len);
+    int32_t (*is_menu_open)(void *ud);
 } ps5_vise_backend_t;
--- a/src/ps5_vise_host.c
+++ b/src/ps5_vise_host.c
@@ -66,4 +66,6 @@
-    (void)ctx;
+    const ps5_vise_host_t *h = ctx;
     if (!out_open) return VISE_ERR_INVALID_ARG;
     *out_open = 0;
+    if (h && h->be && h->be->is_menu_open)
+        *out_open = h->be->is_menu_open(h->be->ud) != 0;
     return VISE_OK;
```

## Verificatie

- **Host** — Apple clang, vijftien testgroepen en 489 checks per run met en zonder ASan/UBSan. De echte runtime delegeert aan de adapter. Een testcallback legt adressen, aantallen en alle zestien slots vast en simuleert vier antwoordlanes, weigeringen en transportfouten. De tests controleren ook de volgorde van controles, onafhankelijke instanties, menu, logging en capabilities.
- **PS5-doel** — Alleen crosscompilatie met prospero-clang. Beide objecten zijn verplaatsbare ELF 64-bit x86-64-objecten. De adapter exporteert de zes vereiste functies en heeft in deze build alleen `memcpy` als ongedefinieerd symbool. De host gebruikt `memcpy` en `memset`.
- **Console** — Geen link met LeonidaMenu, geen installatie en geen uitvoering in het spel. De oudere consoleobservaties in de brontabel zijn geen metingen met deze adapter.

## Nog op de console te meten

1. **Lane-inhoud en geldig aantal per native.** Leg voor bekende void-, float-, vec3- en handle-aanroepen steeds alle vier qwords in hex vast. Wissel verschillende resultaten af en vergelijk herhalingen met de getypeerde uitkomst. Controleer of ongebruikte lanes nul blijven of restwaarden bevatten. Controleer bij handles beide qwords en bij vec3 de drie f32-componenten in twee qwords. Een nulwaarde op zichzelf bewijst geen ontbrekende return.
2. **Thread en tick.** Registreer thread-ID en ticknummer in de bestaande script-hook, bij `ps5_vise_host_run_ticks` en vlak vóór send. Vergelijk die eerst zonder native uit te voeren. Controleer vervolgens een bekende aanroep binnen dezelfde actieve script-tick.
3. **Tijdbudget.** Meet met een monotone klok de lege tick en batches van een bekende lichte native. Verhoog het aantal stapsgewijs, noteer tijd per call, p95 en maximale tickduur en stop bij de eerste budgetoverschrijding of uitblijvende tick. Rapporteer het laatste stabiele aantal.
4. **Outputpointers.** Gebruik uitsluitend in het spelproces een geldig, uitgelijnd lokaal uitvoerbuffer met controlebytes aan beide kanten. Houd het gedurende de hele aanroep in leven. Vergelijk de geschreven bytes en de randen na een bekende native. Een pointer uit een ander proces is hiervoor ongeldig.
5. **Tabel per spelbuild.** Genereer de tabel opnieuw voor PPSA38500 / 01.002.001 en bij elke buildwissel. Vergelijk de bekende handlers met de geladen adressen en de modulebasis over meerdere starts. Controleer zo of de opgeslagen adressen direct bruikbaar blijven of vóór lookup opnieuw bepaald moeten worden.
6. **Fout adres en herstel.** Controleer eerst dat onbekende en nuladressen lokaal worden afgewezen. Gebruik voor een fout niet-nuladres uitsluitend een geïsoleerde testopstelling met bewaker. Registreer of de tick stopt, het proces crasht of een fout terugkomt en meet of en wanneer de bewaker de tick herstelt. De adapter kan een ongeldig functieadres zelf niet opvangen.
7. **Menustatus, ONBEWEZEN kandidaat `g_open`.** Vergelijk per tick het openen, sluiten en overnemen van invoer door andere UI met `g_open`, `g_ui_active` en de hookuitkomst. Zie `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/globals.c:59`, `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/mcp_menu.c:340,358`, `/path/to/home/projects/openleonida-mcp/LeonidaMenu/src/gfx_tick.c:416` en `vendor/VISE/sdk/include/vise.h:452-455`.
8. **Capabilities per plugin.** Registreer tijdens laden en ticks de opgevraagde namen met hun lengte. Vergelijk ze met de vereisten van de beoogde plugins en test per gemelde functie of ze werkt. Voorbeelden uit `vendor/VISE/sdk/include/vise.h:493,512,525,539,569,600-601` zijn `fibers`, `overlay_draw`, `keyboard`, `pause_menu`, `hooks` en `log_read`. De ingebouwde controle belooft deze functies niet.

## Integratienotities (na oplevering gecontroleerd)

- **Twee SDK-indelingen, twee clang-builds.** `build_ps5.sh` werkt met de bronboom (`~/ps5-payload-sdk`, `host/bin`) en met de geïnstalleerde SDK (`PS5_PAYLOAD_SDK=$HOME/ps5-payload-sdk-install`, `bin/`). De `prospero-clang`-wrapper is in beide bytegelijk; de `clang` ernaast niet: bronboom clang 23.1.3 (backend-object 5504 B, host-object 4632 B), geïnstalleerd clang 22.1.8 (5464 B en 4648 B). De headers maken geen verschil: vier compileproeven met omgewisselde `-isystem`-mappen gaven objecten die de compiler volgen, niet de include-map. Beide bouwen waarschuwingvrij met `-Werror` en exporteren dezelfde zes functies, het verschil in het backend-object zit in `.text.ps5_ol_backend_init` (0xaf tegen 0x7a bytes) en in `.rodata.str1.1`. Kies bewust met welke SDK het definitieve object wordt gebouwd en leg dat vast.
- **Samenvoegen met de runtime.** De runtimemap heeft al een `build_host.sh` en een `tests/host_test.c`. Hernoem of voeg beide samen: de adaptertest linkt `src/ps5_vise_host.c` én de adapter, en het script draait ook een ASan/UBSan-ronde.
- **libc-afhankelijkheid.** Het adapterobject verwijst naar `memcpy` en het hostobject naar `memcpy` en `memset` (`llvm-nm`). In LeonidaMenu geeft grep 4 treffers op een definitie of declaratie van memcpy/memset/memmove/memcmp (eerste: `LeonidaMenu/src/runtime.c:11`, `LeonidaMenu/src/runtime.c:30`, `LeonidaMenu/src/runtime.h:11`, `LeonidaMenu/src/runtime.h:12`). De menu-Makefile bevat vlaggen voor een vrijstaande build (Makefile regel 9). Linkt het doel zonder libc, lever die symbolen dan zelf.
