# Luau-libc-shim en menu-link (VISE=1)

- `../libc/src/ol_freestanding_luau_libc.c`: 65 libc-symbolen (+calloc, strncmp, strcpy, strrchr, strstr, bcmp) voor de VM-only Luau. Arena standaard 2 MiB (`-DOL_LIBC_ARENA_SIZE`), `-DOL_LIBC_NO_MEM` hergebruikt memset/memcpy/memcmp uit runtime.c. Injectie: `ol_libc_set_log_sink`, `ol_libc_set_clock_ms`.
- Hosttest: `libc/tests/run.sh` (x86-64 via Rosetta; plain, ASan+UBSan, -O2): 40 cases, 356 checks.
- Math: gemeten max. 3 ulp (tan), overig <= 2 ulp, tegen systeem-libm; berekend in x87 long double. sin/cos boven 1e9: alleen grove reductie.
- Menulink: `Makefile.vise-luau` (VISE-regels), `src-vise/` (glue, bindings, script-manager), uitkomst in `logs/resultaten.txt` (8b2a888-cijfers; oude b9bafc7-cijfers staan daar als historisch).
- Reproduceerbare herbouw: `../build/build.sh` (zie `../build/README.md`); de `hooks.c`/`Makefile`-patch staat in `patches/menu-vise.patch`. De levende `LeonidaMenu/src/hooks.c` heeft de VISE-tick nog niet; die wijziging landt pas bij de console-uitrol.
- Script-manager draait in `ol_vise_tick`; de glue laadt bytecode uit `/data/leonida/scripts/*.luauc` via `ol_fs_list`/`ol_fs_read` (asynchroon, per tick bediend) en valt terug op een gepubliceerde tabel in het CTRL-page (`CTRL+0x1000`, magic `LSC1`, zie `vise_glue.c`). Geen compiler in de ELF; `vise_compile` bestaat alleen nog in de hostproef.
- Niet getest op console. Rest: de asynchrone file-service en de Luau-VM-uitvoering in de ELF zijn op de Mac gelinkt maar niet op de console gedraaid, setjmp-struct van de VM onderling niet getest, PS5-libc-ABI (FILE*, time_t) alleen volgens FreeBSD-headers.
