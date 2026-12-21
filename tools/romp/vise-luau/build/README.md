# Reproduceerbare herbouw van de VISE-Luau keten (8b2a888, offline)

Deze map bevat alles wat de scratchbouw eerder buiten de repo liet. `build.sh` bouwt de menu-ELF, de loader en de blobcontrole opnieuw uit de bronnen in de repo; er komen **geen** vooraf gebouwde `vendor/vise`-objecten meer uit scratch.

## Wat er in staat

| Bestand | Inhoud |
|---|---|
| `build.sh` | Volledige volgorde: SDK/LLVM controleren, bronboom kopiëren, patches toepassen, vendor-objecten uit de repo compileren, menu-link + loader + blobcheck, hashes vergelijken. |
| `loader-makefile.patch` | Delta van `LeonidaLoader/Makefile` (8b2a888) naar de levende Makefile: `NOPATCH=1` → `-DOL_NO_PPID_PATCH`, `LOCKHOOK=1` → `-DOL_LOCK_HOOK`, plus `lock_owner.c`/`tick_watch.c` en de uitgebreide `MENU_SYMS`. Wordt overgeslagen als de bron-Makefile de delta al heeft. |
| `ps5_libcpp_config.h` | Headerconfiguratie voor de PS5-build van de Luau VM met de libc++-headers van Homebrew LLVM 22 (`-include`). |
| `../menu-link/patches/menu-vise.patch` | `LeonidaMenu/src/hooks.c`: de `#ifdef OL_VISE` include en `ol_vise_tick()` in de tick. `LeonidaMenu/Makefile`: de VISE-regel (`-DOL_VISE -DOL_VISE_ON=1`, Luau-include, `-DOL_VISE_LUAU=1 -DOL_LIBC_NO_MEM=1`, `PS5SDK`-include, `VISE_OBJS` incl. `lib/luau_embed.o` en `lib/libluau_vm.a`). |

## Voorwaarden

- macOS met Homebrew `llvm@22` en `lld@22` (`/opt/homebrew/opt/llvm@22/bin`, `/opt/homebrew/opt/lld@22/bin/ld.lld`).
- `PS5_PAYLOAD_SDK` (standaard `~/ps5-payload-sdk-install`), met `prospero-clang`, `prospero-clang++` en `llvm-ar`.
- `PS5_BRON_SDK` (standaard `~/ps5-payload-sdk`, bronboom-SDK) voor `deck_plugin.o`: `host/bin/prospero-clang` is Homebrew clang 23.1.3; die combinatie geeft exact sha `6687b19f…`. Zonder die SDK valt `build.sh` terug op `PS5_PAYLOAD_SDK` en meldt dat de sha kan afwijken.
- `LLVM_CONFIG=/opt/homebrew/opt/llvm@22/bin/llvm-config` (de SDK-wrapper heeft dat nodig; `llvm-config-22` staat hier niet in `PATH`).
- De bronboom `LEONIDA_ROOT` (standaard de repo-root): `LeonidaMenu/` en `LeonidaLoader/`. De repo-kopie van `LeonidaMenu/Makefile` is ouder dan de levende `~/projects/openleonida-mcp/LeonidaMenu/Makefile`; `build.sh` neemt de levende Makefile over als de repo-Makefile geen `PADTICK` kent (of te overschrijven met `LEONIDA_ROOT=~/projects/openleonida-mcp`). De levende boom wordt nooit gewijzigd.

## Volgorde van `build.sh`

1. SDK en `LLVM_CONFIG` controleren; `LeonidaMenu` en `LeonidaLoader` uit `LEONIDA_ROOT` naar `build/work/` kopiëren.
2. `loader-makefile.patch` toepassen als de loader-Makefile de delta nog niet heeft; `menu-vise.patch` toepassen op `Makefile` en `src/hooks.c`.
3. `vendor/vise/` volledig uit de repo-bronnen opbouwen:
   - headers: `sdk-integratie/include/*.h`, `sdk-deck-plugin/include/deck_plugin.h`, `sdk-integratie/vendor/VISE/sdk/include/*`, `luau/VM/include/{lua,luaconf,lualib}.h`, `luau/Common/include/Luau/*.h`, `luau_embed.h` (naar `vendor/vise/include` en `vendor/vise/luau`);
   - `ps5_vise_host.o`, `ps5_vise_backend_openleonida.o` uit `tools/romp/sdk-integratie/src/*.c` (prospero-clang, dezelfde stricte vlaggen als `Makefile.integration ps5`);
   - `deck_plugin.o` uit `tools/romp/sdk-deck-plugin/src/deck_plugin.c` (bronboom-SDK `~/ps5-payload-sdk/host/bin/prospero-clang`, `-ffreestanding`);
   - `lib/luau_embed.o` uit `luau_embed.cpp` en `lib/libluau_vm.a` uit de 36 VM-bronnen in `luau/Sources.cmake` (prospero-clang++, `-Os -DNDEBUG -fPIC -fno-math-errno -fno-exceptions -fno-rtti -fno-threadsafe-statics -DLUAU_NO_GLOBAL_CTORS -DLUA_USE_LONGJMP=1 '-DLUA_API=extern "C"' -DLE_BYTECODE_ONLY`, libc++-headers van LLVM 22 + `ps5_libcpp_config.h`).
4. `menu-link/src-vise/*` naar `LeonidaMenu/src/vise/` en `libc/src/ol_freestanding_luau_libc.c` naar `LeonidaMenu/src/`.
5. `make -j8 PADTICK=1 TICKDIV=10 VISE=1 PS5SDK=...` in `LeonidaMenu`; daarna `make -j8 NOPATCH=1 LOCKHOOK=1 MENU_ELF=... LEONIDA_SRC=...` in `LeonidaLoader`.
6. `python3 check_no_ctors.py <menu-elf> <loader-elf>` vóór de blobcontrole en de SHA-256-controle. De actuele hashes staan in `build.sh`.

## Startup-audit (VISE-link zonder CRT)

`menu_entry` doorloopt geen constructorlijst. Ook een dump vol nullen bewijst niet dat
zo'n lijst leeg is: bij menu `0351922b` waren alle 14 slots in `.ctors` nul op schijf,
maar `.rela.dyn` vulde ze met 14 `_GLOBAL__sub_I_`-adressen. De guard leest daarom
zowel de pointers als de relocaties en weigert ook losse `_GLOBAL__sub_I_`- en
`__cxx_global_var_init`-symbolen. Controleer vóór strippen; pure nulvulling mag.

| Bron (VM-bestanden onder `luau/VM/src/`) | Risico en maatregel |
|---|---|
| `lmem.cpp:198–217`, `menu-link/src-vise/vise_script_manager.c:414–418,443` | Hoog: zonder klassentabel faalt de allocator. De menubuild gebruikt alleen expliciete init vóór `lua_newstate`; de gewone hostbuild behoudt de constructor. |
| `luau_embed.cpp:143`, `linit.cpp:120`, `lstate.cpp:193–198` | Directe VM-aanroepen omzeilen de scriptmanager. Extra controle vóór de eerste allocator-aanroep. |
| `luau/Common/include/Luau/Common.h:89–108,188–194`, `lgc.cpp:22,26` | Registratie en versiebeheer van flags vereisten globale constructors. Alleen de menubuild gebruikt `constexpr`-defaults zonder het ongebruikte CLI-register en de versiesetters. |
| `lfunc.cpp:10,332` | `LuauInlineHitsThreshold` hoort 32 te zijn, niet nul. Relevant bij actieve inline-feedback. De VM-test controleert de waarde. |
| `lapi.cpp:23`, `lbuflib.cpp:11`, `ldebug.cpp:17`, `ldo.cpp:21–22`, `lgc.cpp:21,24–25`, `linit.cpp:9`, `lmathlib.cpp:22`, `lmem.cpp:12–13`, `lstate.cpp:17`, `lstring.cpp:10`, `lstrlib.cpp:11–12`, `lvmexecute.cpp:21–22`, `lvmload.cpp:20` | Alle 19 bool-flags starten op `false`. Geen wijziging van de waarden; dezelfde `constexpr`-oplossing voorkomt dynamische registratie. |
| `lperf.cpp:66`, `lstrlib.cpp:851` | `period` en `specials` zijn de twee lokale C++-guards. Init bij eerste gebruik, geen CRT nodig. Met `-fno-threadsafe-statics` mag de eerste aanroep niet parallel gebeuren. |
| `luau/Common/include/Luau/TimeTrace.h:84,215,220` | Lokale dynamische trace-tokens alleen met `LUAU_ENABLE_TIME_TRACE`; niet in deze link. |
| `LeonidaMenu/src`, `LeonidaLoader/source`, VISE-glue, libc-shim en gelinkte SDK/deck-bronnen | Geen constructorattributen, expliciete opstartsecties, TLS of `atexit`/`__cxa_atexit` gevonden. C-statics vereisen geen dynamische initialisatie. |

## Historische uitkomst (00e9981 + Luau-heap via loader)

| Artefact | Grootte | sha256 |
|---|---:|---|
| `LeonidaMenu.elf` | 2.643.744 B | `865b3c6f925d3a872e391b1d8f4030963f4fd7ca58f8f56dc3a61a5c4d7f6763` |
| `LeonidaLoader.elf` | 2.804.328 B | `4fa7732a8413fee51bea09752987bcf3db1b6ff49ac8b80191d4390323e43a6e` |

Menu: 0 undefined symbolen (`llvm-nm -u`), 6379 `R_X86_64_RELATIVE`, entry `0000000000093080` (`menu_entry`). Blobcontrole: rc 0 `GELIJK`, menu-blob op offset `0x1c140`. image_size (hoogste PT_LOAD p_vaddr+p_memsz, 16 KiB afgerond): `0x290000` (2.686.976 B); was `0x330000`; loader-allocs: image+heap `0x310000` (512 KiB heap in dezelfde gewone `dbg_alloc`), ctrl apart hinted; zie `../BUILD.md`. `build.sh` eindigt met exit 1 als een van de hashes afwijkt.

De menu-ELF bevat `ol_build_stamp = "OLM " __DATE__ " " __TIME__` (`LeonidaMenu/src/globals.c`) en de loader logt `__DATE__`/`__TIME__` (`LeonidaLoader/source/main.c`). `build.sh` zet daarom per stap `SOURCE_DATE_EPOCH`: menu `1797857020` (2026-12-21 12:43:40 UTC) en loader `1797857026` (12:43:46 UTC), de stempels van de 8b2a888-bouw. De loader-link krijgt bovendien `-Wl,--build-id=0x6de7b0b8ad1f1df3a3f7fdd66858ca0a` (lld geeft anders elke link een willekeurige uuid-noot). Met een andere klok of build-id is de grootte gelijk maar wijkt de sha af. Met deze vaste waarden komen beide ELF's byte-identiek terug (gecontroleerd op deze Mac).

## Levende hooks.c

`~/projects/openleonida-mcp/LeonidaMenu/src/hooks.c` (en de repo-kopie op 8b2a888) bevat de VISE-tick nog niet. `menu-vise.patch` wordt alleen in de bouwkopie toegepast; de levende bronboom blijft ongewijzigd. De `ol_vise_tick()`-regel landt pas in de levende `hooks.c` bij de console-uitrol. Er is geen consolecontact en niets is op de PS5 geladen of gemeten.

## Opmerking over git

De root-`.gitignore` negeert `build/`, `*.log` en `*.o`. Daarom zijn deze bestanden met `git add -f` opgenomen; `build/work/`, de compiler en de ELF's blijven ongetrackt. `logs/resultaten.txt` is bijgewerkt naar 8b2a888; de oude b9bafc7-cijfers staan daar als historisch.