# Releasing Vicewave

Releases are **prereleases** until the project says otherwise. They package one
pinned build pair; they are not an installer and do not include a jailbreak,
kernel exploit, payload sender or game.

## What a release contains

- `LeonidaMenu.elf` — the in-game menu with the embedded MDSL definition.
- `LeonidaLoader.elf` — the loader that injects the menu into the GTA VI process.
- `SHA256SUMS` — both files, exactly as built by `tools/romp/vise-luau/build/build.sh`.

Both hashes must equal `MENU_SHA` and `LOADER_SHA` at the tagged commit. The
build is reproducible: pinned LLVM, PS5 payload SDK and
`SOURCE_DATE_EPOCH` (`1797857020` menu / `1797857026` loader).

## Tagging

1. Pick a commit on `main` whose CI is green and whose pins match the artifacts.
2. Run `PYTHONPATH=$PWD bash tools/romp/vise-luau/build/build.sh` twice and
   require the `OK: herbouw komt byte-identiek terug` line.
3. Tag the commit `vX.Y.Z-alpha.N` / `vX.Y.Z-pre.N` and push the tag.
4. Create the GitHub release with `--prerelease`, attach the two ELF files and
   `SHA256SUMS`. Notes state the build hashes, what was proven on a console for
   this build, and what is still open. Never copy a host result as console
   evidence.

## Claiming

A release notes section may only cite things measured on a PS5 for that build
(or that the docs mark as proven on the same pins). Host tests, ELF audits and
open items stay in the repository documents; release notes link to them.

## Installing

A release is loaded the same way as any development build: a jailbroken PS5,
the loader sent to the payload port (`9021`), and GTA VI running. There is no
installer and no support for a non-jailbroken console.
