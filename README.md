# OpenLeonida

Een poging om de volledige OpenLeonida-modwereld naar de **PlayStation 5** te brengen: een graftak met een eigen loader, een eigen in-game menu en een eigen scriptlaag, die op de console zelf draait in een gejailbreakte GTA VI.

Dit is geen PC-port van een UI'tje. Het is een volledige vervanging van de keten die je op de PC "gewoon" krijgt: injectie in het lopende spel, geheugenbeheer in de console-allocator, een 2,6 MB groot menu-ELF dat op de PS5 draait, een file-gebaseerde RPC-brug naar de buitenwereld, en een ingebedde Luau-VM die mods in bytecode kan uitvoeren. Alles zonder PC-lader, zonder emulator, zonder cloud: de console doet het zelf.

Gebaseerd op [bizkut/OpenLeonidaLoader](https://github.com/bizkut/OpenLeonidaLoader) op `b546503`, met uitgebreide lokale wijzigingen. De oorspronkelijke Leonida-loader is van AlexZero.

## Wat het moet zijn

- **Volledig spelmenu op de console.** De v0.6-menu met al zijn pagina's, teleports, voertuig- en wereldfuncties en de bijbehoren native-tabel, werkend op de PS5 zoals op de PC.
- **Ondersteuning voor VODKA-native mods.** Mods die als native tabel + scripts bestaan (zoals de bekende PC-mods) moeten op de console kunnen draaien: de natives roepen echte spelhandlers aan via het menu, en de scripts draaien in een eigen Luau-VM met bytecode (`.luauc`), ingelezen van de console-schijf.
- **Een brug naar gereedschap.** Een bestand-RPC (bridge) en een MCP-server (`openleonida-mcp`) waarmee externe gereedschappen — inclusief AI-assistenten — het menu op de console kunnen bedienen, toestand kunnen uitlezen en metingen kunnen doen.
- **Eerlijk bewijs.** Elke bewering over de console moet met een meting of een logregel aantoonbaar zijn; hosttests zijn nuttig, maar tellen niet als consolebewijs.

## De delen

| Deel | Wat het doet |
|---|---|
| `LeonidaLoader` | Draait via ps5debug in het spelproces. Alloceert het menu-image plus heap, schrijft de bytes, plaatst hook slots (pad, acq, lock), en start de bridge. Bewaakt de tick (watchdog), herstelt slots en host de file-service. |
| `LeonidaMenu` | Het in-game menu (C, ±2,6 MB ELF): pagina's, widgets, teksten, de native-tabel, en de VISE-glue met script-manager en Luau-host. |
| `tools/romp` | De VISE-integratie: bytecode-loader, scriptmanager, Luau-host, plugin-SDK, libc-arena, menu-link en de build- en testscripts. |
| `mcp` | `openleonida-mcp`: de stdio-MCP-server met de menu- en meet-tools. |
| `tools/` en `docs/` | Klein gereedschap voor het ontleden van de console-bestanden, native-tabellen, meetplannen en testverslagen. |

De draagbare scheepskern en de cruiseschip-mod worden afzonderlijk ontwikkeld in [CruiseShip](https://github.com/meneerkrabs/CruiseShip). De meetomgeving staat in [PS5-TestLab](https://github.com/meneerkrabs/PS5-TestLab).

## Waar we nu staan

Op een gejailbreakte PS5 is gemeten dat de keten **levend** is: loader start, menu installeert, het spel blijft draaien, de mailbox-bridge antwoordt, de tick loopt door (duizenden ticks), en `native_call`-metingen via de brug geven geldige waarden (`PLAYER_PED_ID`, `GET_ENTITY_COORDS`). De menu-status, de fs-service (teleports, scripts) en de VISE-start zijn op de console bewezen.

De laatste faalhaak die nu wordt uitgezocht: het laden van het eerste Luau-script in de ingebedde VM laat het spel vallen — de code is tot in de script-manager-init bewezen (`vise ticks/code 0 0x23 0`) en de crash zit in de bytecode-loadroute. Zodra dat is opgelost, is de scriptkant de laatste ontbrekende schakel voor VODKA-native mods.

Geen release of bewezen volledig werkende mod: dit is een onderzoeks- en ontwikkelingsmomentopname. Binaries, dumps, privéconfiguratie, databases, persoonlijke testgegevens en externe SDK ontbreken bewust. Netwerkadressen in de bron zijn voorbeelden. Gebruik deze momentopname niet als automatische installatiebron.
