# Leonida reference data

`v0.7.1/rows.json` is derived from the English **keys** in the release
`LeonidaMenu_v0.7.1.zip` (`LeonidaMenu_v0.7.1/language.json`), joined with
`CONFIG.md`. The JSON records both input SHA-256 digests. It contains neither
translated values nor a loader, executable, addresses or console dump.

- `v06-hints.json` freezes page/label hints from the earlier v0.6 static
  menu inventory (`row-metadata.json`, types 0–4 only). It keeps only labels
  also present in v0.7.1, once per page. Page names follow incoming links or
  the equivalent table title; prefixes disambiguate Extras and Settings.
- `v0.7.1/annotations.json` adds reviewed **inferences**, not upstream page IDs.
  Sources: plugin steps in `README.txt`; `CHANGELOG.txt` gameplay/appearance;
  settings and exclusions in `CONFIG.md`; `TRANSLATING.md`; `XML_COMMUNITY.md`
  and `XML_TELEPORTS.md` menu rows; legacy Mission Replay chapter labels from
  the separate [v0.6 inventory](../../tests/data/v06_rows.csv). A topic such
  as Hunger & thirst is a grouping, not a verified position in the tree.
- `baseline.json` is the reviewed set of statically wired pairs for that
  release, pinned to the exact `rows.json` bytes. Never refresh it in CI.

See [PARITY-CI](../../docs/PARITY-CI.md) for the schema, limits and update steps.
