# Rust zonder CRT in LeonidaMenu

**Ja, voor een losse functie met een C-interface.** Op `00245a4` linken beide
Rust-targets met het echte [menu.ld](../LeonidaMenu/menu.ld) én de VISE-build.
Kies voor deze integerproef `x86_64-unknown-none`: dat houdt de System V-markering
van het menu intact. Dit is een offline linkproef, geen bewijs van PS5-uitvoering.

## Reproduceren vanuit de reporoot

Getest op macOS arm64: rustup 1.29.1, rustc 1.100.0 (`0ef1bc386`, LLVM 23.1.5),
Cargo 1.100.0, Homebrew Clang/LLD 22.1.8 en Python 3.9.6. De standaardproef
gebruikt `cc`, `clang`, `ld.lld`, `llvm-readobj`, `llvm-objdump` en Python 3.
Zet ze in `PATH` of stel `LLVM_BIN` en `LLD` in. Geen nightly, `rust-src`,
`-Z build-std`, Cargo-project of PS5-SDK nodig voor de eerste run.

```sh
rustup toolchain install 1.100.0 --profile minimal --target x86_64-unknown-none,x86_64-unknown-freebsd
export RUSTUP_TOOLCHAIN=1.100.0
tools/rust-probe/run.sh
# Met de SDK's en LLVM uit de bestaande VISE-build:
KEEP=1 tools/rust-probe/run.sh --menu
TARGET=x86_64-unknown-freebsd tools/rust-probe/run.sh --menu
```

[run.sh](../tools/rust-probe/run.sh) werkt in een nieuwe tijdelijke map;
`KEEP=1` bewaart o.a. `probe.o`, `probe.s` en `mini.elf`. `--menu` gebruikt de
[VISE-toolchain](../tools/romp/vise-luau/build/README.md): `prospero-clang`
22.1.8 en voor de deck-plugin 23.1.3 (bron-SDK `6dfb63e`). Net als in
[CI](../.github/scripts/vise-toolchain.sh) komt de Makefile uit de repo zelf.
Eerst moeten beide ongewijzigde SHA-256-pins van [build.sh](../tools/romp/vise-luau/build/build.sh)
kloppen. Pas dan voegt een tweede Makefile op stdin `probe.o` toe aan `OBJECTS`.
De loader wordt opnieuw gebouwd inclusief `menu_syms.h`. Geen wijziging aan
productiecode, hashes of workflows; de bestaande CI draait de proef niet vanzelf.

## Object en minimale link

- [probe.rs](../tools/rust-probe/probe.rs): `#![no_std]`, `extern "C"`, `u32`,
  `wrapping_add(1)`. De hosttest roept Rust vanuit C aan: `41 → 42` en `UINT32_MAX → 0`.
- `rustc --edition=2024 --crate-type=lib -O --target x86_64-unknown-none -C panic=abort`
  met `-C relocation-model=pic -C no-redzone=yes --emit=obj,asm`. Het resultaat
  is machinecode, geen LLVM 23-bitcode die LLD 22 via LTO moet begrijpen.
- Beide objecten: **880 B** ELF64 ET_REL. `rust_probe` is 4 B: `leal 1(%rdi), %eax; retq`.
  Geen eigen stackframe. De aparte panic-handler (`rust_begin_unwind`) is 4 B
  `pause; jmp`. Die lus zou de tick blokkeren en is uitsluitend voor de proef.
- Vóór het linken: geen `.eh_frame`, `.gcc_except_table`, TLS, `.ctors`,
  `.init_array`, `.preinit_array`, relocaties of undefined symbolen (ook geen
  `memcpy`/`memset`). Controle vóór de link telt: `menu.ld` verwijdert `.eh_frame`.
- [entry.c](../tools/rust-probe/entry.c) is freestanding C voor `x86_64-pc-freebsd12-elf`.
  Zijn `R_X86_64_PLT32` naar Rust en `R_X86_64_PC32` naar `.bss` worden opgelost.
  `ld.lld -shared -Bsymbolic --no-undefined -z max-page-size=0x4000 -T LeonidaMenu/menu.ld`
  vereist voor **alleen de minilink** `--undefined-version`: de exportlijst noemt
  `memcpy` en `memset`, die alleen het volledige menu definieert. Onopgeloste
  verwijzingen blijven fataal. `menu_entry` op `0x10` roept `rust_probe` op `0x4` aan.
- `mini.elf`: 50 256 B, ET_DYN, `.text` op 0, `.dynamic` op `0x4000`, `.bss` op
  `0x8000`, image `0xc000`. Geen interpreter, `DT_NEEDED` of dynamische relocaties.

## Volledige VISE-link

Het menu bevat de lokale functie maar roept haar niet aan. SHA-256-prefixen:

| Variant | Menu (B) | `menu_entry` | Menu | Loader |
| --- | ---: | --- | --- | --- |
| Referentie | 2 643 680 | `0x87280` | `6cf3bc63a1ce5f67` | `37c0b82cfdccddd5` |
| `unknown-none` | 2 643 840 | `0x87290` | `449a3e87325b433c` | `58b0640bd8dc8be8` |
| `unknown-freebsd` | 2 643 840 | `0x87290` | `95873ecb8718fcf3` | `944ed08c358dda5f` |

- De twee Rust-menu's verschillen alleen op byte 7 (`EI_OSABI`: System V of FreeBSD).
  Tegenover de referentie: +160 B bestand, +16 B `.text`, geen extra `.data`/`.bss`.
  Alle drie: 6 385 `R_X86_64_RELATIVE`, nul undefined symbolen, drie `PT_LOAD` met
  `p_align=0x4000`. Hoogste `p_vaddr + p_memsz` is `0x28d900`, inclusief BSS.
  Afgerond blijft `image_size=0x290000`; met 512 KiB gedeelde arena `0x310000`.
- `check_no_ctors.py` vond nul startupslots en initializers in menu en loader.
  Elke loader bleef 2 804 952 B. `check_loader_blob.py`: `0 GELIJK` op `0x1c560`
  voor elk eigen paar. De referentieloader met een Rust-menu faalde zoals verwacht.

## Advies

1. Begin met hosttools en testharnassen. Vergelijk een parser op dezelfde invoer met C.
2. Probeer daarna één pure menufunctie met vaste integers, expliciete foutcodes en
   buffers van de aanroeper. Geen `alloc`, panics of opstartwerk. Herhaal de objectcontrole:
   complexere code kan `core`-helpers, kopieerroutines of andere ABI-afspraken nodig hebben.
3. Laat loader, hooks en trampolines voorlopig in C/asm. Test eerst de echte C/Rust-grens,
   ook voor floats en `repr(C)`-structs. Bewaak de [tick en gedeelde arena](ARCHITECTURE.md).
   De [~15,9 KB](ENGINEERING-CHECKLIST.md) is een eerder gemeten laadpad, geen bewezen
   stacklimiet. Meet gelijktijdige frames, vrije stack en piekgebruik vóór uitbreiding.
