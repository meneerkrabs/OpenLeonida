# BUILD: Luau/libc-heap via dbg_alloc_hinted naast de ctrl-page (1 MiB)

## Probleem (gemeten)

De menu-ELF droeg een statische arena van 2 MiB in `.bss` (`g_arena[OL_LIBC_ARENA_SIZE]` in
`libc/src/ol_freestanding_luau_libc.c`). Daardoor eindigde de laatste PT_LOAD op memsz `0x2b59c8`,
werd `image_size` (hoogste PT_LOAD, 16 KiB afgerond) `0x520000` (5.373.952 B) en faalde de loader op de console:
`dbg_alloc(PID, 0x520000)` gaf niets terug (`IMAGE 0x0 ... alloc failed`).

De libc-shim heeft nu geen 2 MiB `.bss`-arena meer: de Luau/libc-heap komt uit een eigen allocatie van de
loader (pointer en grootte in het CTRL-page op `0x180`/`0x188`, overgenomen door `ol_libc_set_arena()`).
Daardoor is `image_size` `0x330000` (3.342.336 B).

Op de console faalde daarna de heap als eigen **4 MiB** `dbg_alloc` (`0x400000`) naast tramp/ext/image, en
vervolgens ook de ctrl-alloc (`IMAGE 0x0 T 0x4000 ext 0x8000 heap 0x0 ctrl 0x9200000000` / `alloc failed`).
Met de heap in dezelfde `dbg_alloc` als de image (`image_size + 4 MiB = 0x730000`) gaf één gecombineerde
allocatie ook 0 terug. Met 4 allocs (tramp, ext, image, ctrl hinted) en een gefaalde image gaf de ctrl-hinted-alloc
`0x9200000000` wel; met 5 allocs (1 MiB heap via gewone `dbg_alloc`) bleven heap en ctrl op `0x0`.
Conclusie: **de gewone `dbg_alloc` (`CMD_PROC_ALLOC`) faalt na drie successen** (tramp, ext, image); de
hinted-alloc (`CMD_PROC_ALLOC_HINTED`) voor ctrl werkt wel betrouwbaar.

## Oplossing

**Loader** (`LeonidaLoader/source/main.c`):

- `LIBC_HEAP_SIZE = 1 MiB` (`0x100000`), `LIBC_HEAP_HINT = CTRL_ADDR + CTRL_PAGE_SIZE` (`0x9200004000`);
- allocatievolgorde: tramp `0x4000`, ext `0x10000`, image `image_size` (`0x330000`) via de gewone
  `dbg_alloc` (elk met validatie/retry), daarna ctrl (`dbg_alloc_hinted`, `0x4000` op `0x9200000000`) en
  heap (`dbg_alloc_hinted`, `0x100000` met hint `0x9200004000`);
- heap-validatie: `a != 0`, `>= 0x4000`, 16 KiB uitgelijnd (`a & 0x3fff == 0`) en geen overlap met de
  ctrl-page (`[CTRL_ADDR, CTRL_ADDR + 0x4000)`); daarna `dbg_protect(PID, libc_heap, LIBC_HEAP_SIZE)`;
- de logregel blijft `IMAGE 0x… T 0x… ext 0x… heap 0x… ctrl 0x…`; ontbreekt een blok dan volgt
  `alloc failed` (rc 3), een ongeldige heap geeft `heap allocation invalid - not patching` (rc 5) en
  ctrl niet op `0x9200000000` geeft rc 4;
- de hint `0x9200004000` is de pagina direct na de ctrl-page en komt verder nergens in de repo voor;
  als die in gebruik zou zijn, geeft de hinted-alloc een ander adres of 0 en vangt de validatie dat af
  (de volgende consolemeting moet uitwijzen of de hinted-alloc voor de heap daadwerkelijk slaagt).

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
| `LeonidaLoader.elf` | 3.066.512 B | `48f97c48b9a119b24cf9f9671a3adc9d879b52386be86106b6c8ab12e840d16b` |

- image_size: **0x330000** (3.342.336 B); laatste PT_LOAD memsz `0xc59c0`.
- Menu: 0 undefined symbolen, entry `0x93080` (`menu_entry`); ongewijzigd t.o.v. de vorige build.
- Blobcontrole: rc 0 `GELIJK`, blob op offset `0x1c180`, 2.906.144 B, sha `be95120c…`.
- Loader: 3 `dbg_alloc` (tramp 0x4000, ext 0x10000, image 0x330000) + 2 `dbg_alloc_hinted`
  (ctrl 0x4000 op 0x9200000000, heap 0x100000 met hint 0x9200004000).

## Open punten

- Geen consolecontact: de hinted heap-allocatie op `0x9200004000` en de arena-overdracht op de console zijn
  nog niet gemeten. Faalt de hinted-alloc voor de heap op de console, dan is dat de meting van de volgende
  run (log `heap 0x0`, rc 3) en is een andere hint of fallback nodig.
- `ol_libc_set_arena()` moet vóór de eerste Luau-allocatie lopen (gebeurt in `vise_start`); mocht er ooit
  eerder Luau-heap gebruikt worden, valt de shim terug op de 64 KiB noodpoot.
