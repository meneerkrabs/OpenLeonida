# BUILD: loader-heap weer apart van de image, LIBC_HEAP_SIZE 1 MiB

## Probleem (gemeten)

De menu-ELF droeg een statische arena van 2 MiB in `.bss` (`g_arena[OL_LIBC_ARENA_SIZE]` in
`libc/src/ol_freestanding_luau_libc.c`). Daardoor eindigde de laatste PT_LOAD op memsz `0x2b59c8`,
werd `image_size` (hoogste PT_LOAD, 16 KiB afgerond) `0x520000` (5.373.952 B) en faalde de loader op de console:
`dbg_alloc(PID, 0x520000)` gaf niets terug (`IMAGE 0x0 ... alloc failed`).

De libc-shim heeft nu geen 2 MiB `.bss`-arena meer: de Luau/libc-heap komt uit een eigen `dbg_alloc` van de
loader (pointer en grootte in het CTRL-page op `0x180`/`0x188`, overgenomen door `ol_libc_set_arena()`).
Daardoor is `image_size` `0x330000` (3.342.336 B).

Op de console faalde daarna de heap als eigen **4 MiB** `dbg_alloc` (`0x400000`) naast tramp/ext/image, en
vervolgens ook de ctrl-alloc (`IMAGE 0x0 T 0x4000 ext 0x8000 heap 0x0 ctrl 0x9200000000` / `alloc failed`).
Met de heap in dezelfde `dbg_alloc` als de image (`image_size + 4 MiB = 0x730000`) gaf één gecombineerde
allocatie ook 0 terug. Het oude werkende menu had 4 allocaties van hooguit ~2,6 MB. Conclusie:
`CMD_PROC_ALLOC` kan in de verse game geen blokken ≥ 4 MB (0x400000) aan.

## Oplossing

**Loader** (`LeonidaLoader/source/main.c`):

- `LIBC_HEAP_SIZE = 1 MiB` (`0x100000`);
- image en heap zijn weer twee **aparte** `dbg_alloc`-opdrachten, elk met dezelfde validatie/retry
  (`>= 0x4000`, page-aligned, uniek t.o.v. de eerder verkregen blokken) als tramp/ext:
  tramp `0x4000`, ext `0x10000`, image `image_size` (`0x330000`), heap `0x100000`, ctrl
  (`dbg_alloc_hinted`, `0x4000` op `0x9200000000`) — samen 5 opdrachten;
- `image` en `libc_heap` krijgen elk hun eigen `dbg_protect`;
- de logregel blijft `IMAGE 0x… T 0x… ext 0x… heap 0x… ctrl 0x…` en faalt netjes (`alloc failed`, rc 3) als
  een van de blokken ontbreekt.

Pointer en grootte gaan naar het `control_init`-blok (0x220 B, `_Static_assert` op de offsets):

| offset | veld | inhoud |
|---|---|---|
| `+0x180` | `libc_heap` | pointer naar de Luau/libc-heap (`OL_CTRL_HEAP`) |
| `+0x188` | `libc_heap_size` | grootte in bytes (`OL_CTRL_HEAP_SIZE`, nu `0x100000`) |

De constanten staan ook in `LeonidaMenu/src/types.h`.

## Build en uitkomst

`./build/build.sh` (menu `PADTICK=1 TICKDIV=10 VISE=1`, loader `NOPATCH=1 LOCKHOOK=1`), daarna
`python3 tools/check_loader_blob.py --loader ... --menu ...`. Aan menu/VM is niets veranderd, dus de
hosttests zijn niet opnieuw gedraaid.

| Artefact | Grootte | sha256 |
|---|---:|---|
| `LeonidaMenu.elf` | 2.906.144 B | `be95120cd0d67aefe02ffbd1e1ba29b131b0d27c5c099271164d4b8a38c9dd2b` |
| `LeonidaLoader.elf` | 3.066.472 B | `3bbe8ef3ab1a60476ca374422fdf27d7e30057717fe3e3914ff01449375d62c2` |

- image_size: **0x330000** (3.342.336 B); laatste PT_LOAD memsz `0xc59c0`.
- Menu: 0 undefined symbolen, entry `0x93080` (`menu_entry`); ongewijzigd t.o.v. de vorige build.
- Blobcontrole: rc 0 `GELIJK`, blob op offset `0x1c120`, 2.906.144 B, sha `be95120c…`.
- Loader: 5 `dbg_alloc`-opdrachten (tramp 0x4000, ext 0x10000, image 0x330000, heap 0x100000, ctrl hinted 0x4000 op 0x9200000000).

## Open punten

- Geen consolecontact: de aparte 1 MiB-heap-allocatie en de arena-overdracht op de console zijn nog niet gemeten.
- Maximaal blok onder 4 MB: 4 MiB (`0x400000`) faalde. Het grootste 16 KiB-uitgelijnde blok eronder is
  `0x3FC000` (4080 KiB, 4.177.920 B). Kandidaten voor een volgende poging, in volgorde van voorkeur:
  1,5 MiB (`0x180000`), 2 MiB (`0x200000`), 2,5 MiB (`0x280000`), 3 MiB (`0x300000`), 3,5 MiB (`0x380000`),
  3,75 MiB (`0x3C0000`), en als bovengrens `0x3FC000` (net onder 4 MiB; 4 KiB-uitgelijnd zou `0x3FF000` zijn).
  Let op: de console weigerde eerder ook de 5e aanvraag (ctrl) nadat een 4 MiB-heap faalde; een kleinere
  heap kan dus ook de teller/volgorde beinvloeden.
- `ol_libc_set_arena()` moet vóór de eerste Luau-allocatie lopen (gebeurt in `vise_start`); mocht er ooit
  eerder Luau-heap gebruikt worden, valt de shim terug op de 64 KiB noodpoot.
