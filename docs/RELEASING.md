# Releasing Vicewave

Releases are **prereleases** until the project says otherwise. They package one
pinned build pair; they are not an installer and do not include a jailbreak,
kernel exploit, payload sender or game.

The current prerelease is
[v0.2.0-alpha](https://github.com/meneerkrabs/Vicewave/releases/tag/v0.2.0-alpha).
The [Release run](https://github.com/meneerkrabs/Vicewave/actions/runs/51125162099)
built and published it from `65edf78` on `main`.

## What a release contains

- `LeonidaMenu.elf` — the in-game menu with the embedded MDSL definition.
- `LeonidaLoader.elf` — the loader that injects the menu into the GTA VI process.
- `SHA256SUMS` — both files, exactly as built by `tools/romp/vise-luau/build/build.sh`.

Both hashes must equal `MENU_SHA` and `LOADER_SHA` at the tagged commit. The
build is reproducible: pinned LLVM, PS5 payload SDK and
`SOURCE_DATE_EPOCH` (`1797857020` menu / `1797857026` loader).

## Publish from GitHub Actions

Wait for [CI](CI.md) to pass on `main`. In **Actions → Release → Run workflow**,
select `main` and enter a **new** `tag` such as `v0.2.0-alpha.1`. Do not push
it first. Only a manual dispatch starts [Release](../.github/workflows/release.yml).

- `prerelease` defaults to `true`. Tags ending in `-alpha`, `-alpha.N` or
  `-pre.N` require it. Only use `false` with a plain `vX.Y.Z` for an approved
  stable release.
- `dry-run` defaults to `false`. Turn it on to build and preview the notes in
  the run summary without creating a tag or release.

From the CLI, preview first, then check that `main` still points to the reviewed
commit before running the publish command. Each dispatch builds its own SHA.

```sh
repo=meneerkrabs/Vicewave
tag=v0.2.0-alpha.1  # replace with an unused version
gh workflow run release.yml -R "$repo" --ref main -f tag="$tag" -f dry-run=true
# Publish only after reviewing the preview:
gh workflow run release.yml -R "$repo" --ref main -f tag="$tag" -f prerelease=true
```

Release calls CI in `build-only` mode on Ubuntu. The pinned toolchain and
`build.sh` verify both hashes and the embedded menu before CI writes
`SHA256SUMS`. Release checks the downloaded pair against that manifest.
Only the publish job requests `contents: write` for `GITHUB_TOKEN`; no personal
token is needed. It creates the tag at the **built commit**, uploads only the
three files above to a draft, downloads and compares them, and checks the tag
again before publishing. The CI report `blobcheck.txt` stays in Actions.

An existing tag stops publication. If publishing fails after tag creation,
inspect the tag and any draft before retrying. The workflow never moves an
existing tag or replaces a release. To verify a published release locally,
download all three files into a fresh directory and run `sha256sum -c SHA256SUMS`
(or `shasum -a 256 -c SHA256SUMS` on macOS).

## Local reproduction and claims

With the [build prerequisites](../tools/romp/vise-luau/build/README.md) installed,
run `PYTHONPATH=$PWD bash tools/romp/vise-luau/build/build.sh` twice from the
repository root. Require `OK: herbouw komt byte-identiek terug` on both runs.

The generated notes give the commit, both hashes and a link to this document.
Only add console claims measured on a PS5 with that build or documented for the
same pins. Host tests and ELF audits are not console evidence.

## Installing

A release is loaded the same way as any development build: a jailbroken PS5,
the loader sent to the payload port (`9021`), and GTA VI running. There is no
installer and no support for a non-jailbroken console.
