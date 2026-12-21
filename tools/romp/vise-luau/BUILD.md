# BUILD: Luau/libc-heap in de image-allocatie, image_size omlaag

## Probleem (gemeten)

De menu-ELF droeg een statische arena van 2 MiB in `.bss` (`g_arena[OL_LIBC_ARENA_SIZE]` in
`libc/src/ol_freestanding_luau_libc.c`). Daardoor eindigde de laatste PT_LOAD op memsz `0x2b59c8`,
werd `image_size` (hoogste PT_LOAD, 16 KiB afgerond) `0x520000` (5.373.952 B) en faalde de loader op de console:
`dbg_alloc(PID, 0x520000)` gaf niets terug (`IMAGE 0x0 ... alloc failed`). Het oude menu (2,9 MB image) werkte wel.

Bij de eerste oplossing (heap als eigen 4 MiB `dbg_alloc` naast tramp/ext/image, plus ctrl) gaf de console
bij de 4e en 5e `dbg_alloc` (heap en ctrl) 0 terug: `IMAGE ... T ... ext ... heap 0x0 ctrl 0x0` + `alloc failed`.
Met 4 allocaties (tramp, ext, image, ctrl) werkte het eerder wel.

## Oplossing

1. **Loader** (`LeonidaLoader/source/main.c`): de Luau/libc-heap zit nu **in dezelfde `dbg_alloc` als de image**:
   - `LIBC_HEAP_SIZE = 4 MiB`; één `dbg_alloc(PID, image_size + LIBC_HEAP_SIZE)` (16 KiB uitgelijnd, gelijk aan
     `heap_total`), met dezelfde validatie/retry (>= 0x4000, page-aligned, uniek) als tramp/ext;
   - `image = basis`, `libc_heap = basis + image_size` (page-uitgelijnd, want `image_size` is 16 KiB uitgelijnd);
   - `dbg_protect(PID, image, image_size + LIBC_HEAP_SIZE)` over het hele blok;
   - daarmee blijft de allocatieteller 4: tramp, ext, image+heap, ctrl (`dbg_alloc_hinted`);
   - de logregel blijft `IMAGE 0x… T 0x… ext 0x… heap 0x… ctrl 0x…` en faalt netjes (`alloc failed`, rc 3) als
     een van de blokken ontbreekt.
   Pointer en grootte gaan naar het `control_init`-blok (0x220 B, `_Static_assert` op de offsets):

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
`python3 tools/check_loader_blob.py --loader ... --menu ...`. Aan menu/VM is niets veranderd, dus de
hosttests zijn niet opnieuw gedraaid (eerdere stand: `build/host-new.log` en `libc/logs/hosttest-new.log`, beide rc 0).

| Artefact | Grootte | sha256 |
|---|---:|---|
| `LeonidaMenu.elf` | 2.906.144 B | `be95120cd0d67aefe02ffbd1e1ba29b131b0d27c5c099271164d4b8a38c9dd2b` |
| `LeonidaLoader.elf` | 3.066.472 B | `a44c8f1cbc5cabce529b3abc68bca91d45487846aeb94e7af7609a1a2075e156` |

- image_size: **0x520000 → 0x330000** (5.373.952 → 3.342.336 B); laatste PT_LOAD memsz `0x2b59c8` → `0xc59c0` (0x32d9c0 einde).
- Menu: 0 undefined symbolen, entry `0x93080` (`menu_entry`); ongewijzigd t.o.v. de vorige build.
- Blobcontrole: rc 0 `GELIJK`, blob op offset `0x1c120`, 2.906.144 B, sha `be95120c…`.
- Loader: 4 `dbg_alloc`-opdrachten (tramp 0x4000, ext 0x10000, image+heap 0x730000, ctrl hinted 0x4000 op 0x9200000000).

## Open punten

- Geen consolecontact: de gecombineerde allocatie van `image_size + 4 MiB` (`0x730000`) en de arena-overdracht op de
  console zijn nog niet gemeten; een consolemeting moet bevestigen dat dit ene blok past waar 5 losse opdrachten faalden.
- `ol_libc_set_arena()` moet vóór de eerste Luau-allocatie lopen (gebeurt in `vise_start`); mocht er ooit eerder
  Luau-heap gebruikt worden, valt de shim terug op de 64 KiB noodpoot (16 MiB-scripts passen dan niet) — de log-sink
  meldt dat niet, dus bij toekomstige wijzigingen op de volgorde letten.
