# Luau-libc-shim en menu-link (VISE=1)

- `../libc/src/ol_freestanding_luau_libc.c`: 65 libc-symbolen (+calloc, strncmp, strcpy, strrchr, strstr, bcmp) voor de VM-only Luau. Arena standaard 2 MiB (`-DOL_LIBC_ARENA_SIZE`), `-DOL_LIBC_NO_MEM` hergebruikt memset/memcpy/memcmp uit runtime.c. Injectie: `ol_libc_set_log_sink`, `ol_libc_set_clock_ms`.
- Hosttest: `libc/tests/run.sh` (x86-64 via Rosetta; plain, ASan+UBSan, -O2): 40 cases, 356 checks.
- Math: gemeten max. 3 ulp (tan), overig <= 2 ulp, tegen systeem-libm; berekend in x87 long double. sin/cos boven 1e9: alleen grove reductie.
- Menulink: `Makefile.vise-luau` (VISE-regels), `src-vise/` (glue, bindings, script-manager), uitkomst in `logs/resultaten.txt`.
- Script-manager draait in `ol_vise_tick` (na run_ticks-pad: init bij eerste start, tick via host). Provider levert 0 scripts en `vise_compile` geeft NULL: de menubuild heeft geen compiler en nog geen bytecode-bron.
- Niet getest op console. Rest: scriptbron/bytecode-lader, Luau-VM-uitvoering in de ELF is niet gedraaid, setjmp-struct van de VM onderling niet getest, PS5-libc-ABI (FILE*, time_t) alleen volgens FreeBSD-headers.
