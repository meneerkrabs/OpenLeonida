# BUILD: Luau/libc-heap via de loader, image_size omlaag

## Probleem (gemeten)

De menu-ELF droeg een statische arena van 2 MiB in `.bss` (`g_arena[OL_LIBC_ARENA_SIZE]` in
`libc/src/ol_freestanding_luau_libc.c`). Daardoor eindigde de laatste PT_LOAD op memsz `0x2b59c8`,
werd `image_size` (hoogste PT_LOAD, 16 KiB afgerond) `0x520000` (5.373.952 B) en faalde de loader op de console:
`dbg_alloc(PID, 0x520000)` gaf niets terug (`IMAGE 0x0 ... alloc failed`). Het oude menu (2,9 MB image) werkte wel.

## Oplossing

1. **Loader** (`LeonidaLoader/source/main.c`): alloceert de Luau/libc-heap als eigen blok naast tramp/ext/image:
   `LIBC_HEAP_SIZE = 4 MiB`, `dbg_alloc(PID, LIBC_HEAP_SIZE)` met dezelfde validatie/retry (>= 0x4000, page-aligned,
   uniek), `dbg_protect(PID, libc_heap, LIBC_HEAP_SIZE)`, en faalt netjes (`alloc failed`, rc 3) als hij niet lukt.
   Pointer en grootte staan in het `control_init`-blok (0x220 B, `_Static_assert` op de offsets):

   | offset | veld | inhoud |
   |---|---|---|
   | `+0x180` | `libc_heap` | pointer naar de Luau/libc-heap (`OL_CTRL_HEAP`) |
   | `+0x188` | `libc_heap_size` | grootte in bytes (`OL_CTRL_HEAP_SIZE`) |

   Vrije ruimte na de bestaande velden (0x110-0x17f = tramp-teller/mark/watchdogs, 0x140-0x15c ctrl_watch, 0x800 ext,
   0x1000 LSC1). De constanten staan ook in `LeonidaMenu/src/types.h`.

2. **Libc-shim** (`libc/src/ol_freestanding_luau_libc.c`, kopie in `menu-link/ol_freestanding_luau_libc.c` idem):
   - geen 2 MiB `.bss`-arena; statische noodpoot `OL_LIBC_ARENA_SIZE` is nu 64 KiB (hosttests / ontbrekende injectie);
   - `int ol_libc_set_arena(void *p, size_t size)` neemt de loader-arena over (validatie: non-null, 16-uitgelijnd,
     grootte 64 KiB..64 MiB; na de eerste allocatie vast; retour 1 bij overname);
   - `malloc/calloc/realloc/free` en `ol_libc_arena_stats()` werken op de actieve arena (`g_arena`, `g_arena_size`);
   - `vise_glue.c` leest `OL_CTRL_HEAP`/`OL_CTRL_HEAP_SIZE` uit `g_args` (CTRL-page) en roept `ol_libc_set_arena()`
     aan vóór `vise_script_manager_init`, dus vóór de eerste Luau-allocatie.

## Build en uitkomst

`./build/build.sh` (menu `PADTICK=1 TICKDIV=10 VISE=1`, loader `NOPATCH=1 LOCKHOOK=1`), daarna
`python3 tools/check_loader_blob.py --loader ... --menu ...` en de hosttests
(`./scripts/run_all_host.sh`, `./libc/tests/run.sh`).

| Artefact | Grootte | sha256 |
|---|---:|---|
| `LeonidaMenu.elf` | 2.906.144 B | `be95120cd0d67aefe02ffbd1e1ba29b131b0d27c5c099271164d4b8a38c9dd2b` |
| `LeonidaLoader.elf` | 3.066.472 B | `80189bcf486caf57567ecb3bc30c9ed9a7472f6a19f1da6a67c6767a5a51b1c8` |

- image_size: **0x520000 → 0x330000** (5.373.952 → 3.342.336 B); laatste PT_LOAD memsz `0x2b59c8` → `0xc59c0`.
- Menu: 0 undefined symbolen, 6494 `R_X86_64_RELATIVE`, entry `0x93080` (`menu_entry`); `g_fallback` is 0x10000 B.
- Blobcontrole: rc 0 `GELIJK`, blob op offset `0x1c120`.
- Hosttests: zie `build/host-new.log` (run_all_host.sh) en `libc/logs/hosttest-new.log` (libc-shim); beide rc 0.

## Open punten

- Geen consolecontact: de loader-allocatie van 4 MiB en de arena-overdracht op de console zijn nog niet gemeten.
- De loader valideert de heap zoals tramp/ext; een consolemeting moet bevestigen dat 4 MiB naast image+tramp/ext past.
- `ol_libc_set_arena()` moet vóór de eerste Luau-allocatie lopen (gebeurt in `vise_start`); mocht er ooit eerder
  Luau-heap gebruikt worden, valt de shim terug op de 64 KiB noodpoot (16 MiB-scripts passen dan niet) — de log-sink
  meldt dat niet, dus bij toekomstige wijzigingen op de volgorde letten.
