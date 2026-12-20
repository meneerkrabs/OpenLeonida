# LeonidaMenu VISE — offline sluitstuk (eindbouw)

De menu-glue geeft exact `natives` en `script_tick` vrij. De klok leest `fx_read32(0xeb99610)`. De backend vertaalt vijf argumenten voor `SET_ENTITY_COORDS_NO_OFFSET` naar acht slots met X en Y in één woord. De hosttest controleert onder meer initstatus 0, actief blijven, beweging, de acht slots en `VISE_ERR_INVALID_ARG` zonder entity. De patch houdt de aanroepbare functies bij LTO vast. Zie `logs/menu-proof.log` voor de echte calls in de ELF.

Deze eindbouw gebruikt de productievlaggen `PADTICK=1 TICKDIV=10 VISE=1` plus `-DOL_VISE_ON=1` in de VISE-CFLAGS van de Makefile. Daardoor staat `g_viseOn` in `.data` (symbool `0x21f638`, 4 bytes, inhoud `01 00 00 00`, waarde 1), niet in `.bss`. VISE draait dus vanaf de eerste tick; de deckbeweging start nog steeds pas na `ol_vise_set_entity` en `ol_vise_start_motion`. Er is geen nieuwe menuactie. De handler `0x6f69ae0` blijft een kandidaat. De loader is gebouwd met `NOPATCH=1 LOCKHOOK=1`; de buildregel in de binary is `loader build %s %s, pid %d, flags: BRIDGE NOPATCH LOCKHOOK` en de lock hook meldt `lock hook geplaatst` (bron `LeonidaLoader/source/main.c:962-999`, `LOG` op r. 996). Er is geen console- of netwerktest uitgevoerd.

## Builds en tests

| Onderdeel | Resultaat per uitvoering |
|---|---|
| Menu-glue | 18/18 controles |
| Deck ops | 73 gevallen, 20.937 controles |
| integratie2 | 33.868/33.868 integratie, 7.338/7.338 multi, 68/68 shim, 44 deckgevallen met 20.583 controles, 12/12 mutaties |
| sdk-integratie | 33.868/33.868 integratie, 48 deckgevallen met 20.592 controles, 8/8 mutaties |

De twee integraties hebben ieder ook 13 runtimecontroles en 273 backendcontroles. De deck- en integratiebuilds draaiden met optimalisatie en met ASan/UBSan. De eigen kaart uit v2 (sessie 195, 3.076 bytes) telt 108 beloopbare cellen op 2.009. In sdk-integratie zijn de vier oorspronkelijke bewegingsproeven aangepast aan deze gangen en aangevuld met de v2-meetproeven. Integratie2 had de juiste kaart en native al. De v3-snapshot bevatte de oude kaart; de eindbouw gebruikt de eigen kaart ook in de deck-plugin. `python3 werk/mapcheck.py` vond 0 legacy-hashmatches in 4.062 bestanden van beide integraties, inclusief buildkopieën.

Voor herhaling vanuit deze map gebruikt de integratiebouw `export MENU_SRC="$PWD/werk/menu-base" PS5_PAYLOAD_SDK="$HOME/ps5-payload-sdk-install"`. Draai in elke integratiemap `./build_host.sh` en `./tests/mutation_check.sh`. De losse glue-test staat in `werk/menu-vise-integratie/tests/run_glue.sh`.

Alleen het deckobject vereist hier Clang 23.1.3 voor de gevraagde 26.176 bytes. LLVM 22 gaf 26.208 bytes. `werk/deck-plugin/build_reference.sh` gebruikt een lokale kopie van de SDK-wrappers en roept `./build_ps5.sh` aan. De herbouw was bytegelijk aan het vendored object. Ops 49, 50 en plaatsing zijn `deck_sample`, `deck_probe` en `deck_place` (GLOBAL HIDDEN). Alleen de VISE-init en -shutdown hebben standaardzichtbaarheid.

Menu, runtime en loader zijn gebouwd met LLVM 22. In LeonidaMenu draaide `make clean && make -j8 PADTICK=1 TICKDIV=10 VISE=1`; de VISE-regel in de Makefile voegt `-DOL_VISE_ON=1` toe. De link slaagde zonder ongedefinieerde symbolen. Er waren vier waarschuwingen in het ongewijzigde ship_deck.c. In LeonidaLoader draaide `make clean && make NOPATCH=1 LOCKHOOK=1` met `PS5_PAYLOAD_SDK="$HOME/ps5-payload-sdk-install"` en `LLVM_CONFIG=/opt/homebrew/opt/llvm@22/bin/llvm-config` (nodig omdat `llvm-config-22` hier niet in `PATH` staat; zonder die variabele blijft de SDK-wrapper `crt1.o` dubbel doorgeven). De blobcheck gaf `GELIJK` op offset `0x1c100`.

| Bestand | Bytes | SHA-256 |
|---|---:|---|
| werk/deck-plugin/build/ps5/deck_plugin.o | 26.176 | `6687b19f74fc75c99bf1d029a2e4e1cb07218d4a57622ed9bda82bed2c7535f9` |
| LeonidaMenu/LeonidaMenu.elf | 2.469.600 | `baf4b8695f63124f7a96d090a150ccdccd401efd8680aa45da2ab08caa5eee57` |
| LeonidaLoader/LeonidaLoader.elf | 2.624.104 | `9bb0039c9e923317bca8b3e71d12c3898cb262830daa36e2d642594495bd3523` |

## Open punt bij de menusuite

`sh werk/menu-suite.sh` draait de volledige unittest-discovery met een lokale HOME en zonder netwerk. Van 1.063 tests slaagden er 910, 126 werden overgeslagen, 4 faalden en 23 tests gaven fouten. Unittest meldt 25 fouten doordat één test twee XML-subtests heeft die beide mislukken en een aparte setUpClass faalt. De ongewijzigde kopie gaf exact dezelfde 4 failures en 25 errors (zie `logs/menu-comparison.log`). Beide runs eindigden met rc 1.

De snapshot mist onder andere `tools/v06_port.py`, `tools/game/native_handlers.tsv`, parity-data, de v0.6-ELF en XML-fixtures. De eerste run met de standaard HOME zocht ook buiten de werkmap naar fixtures en is apart bewaard in `logs/menu-tests-initial.log` (1.063 tests, 13 failures, 35 errors, 22 skips). Voor de vergelijking tellen alleen de twee geïsoleerde runs. Er zijn geen menutests aangepast.

Zie `logs/resultaten.txt` voor de sectiegroottes, hashes, returncodes en aantallen en `logs/menu-tests.log` voor de afzonderlijke testuitkomsten.
