Offline only. Synthetic prop_test, not Flatdeck. Add porttest_fragment240.rs inside crates/io/or-io/src/gta6/headerless/tests/fragment/mod.rs in the scratch OpenRage copy. Visible geometry only, not a collision replacement.

```sh
cd /path/to/home/.hermes/cache/scratch/or-copy/ && PORTTEST_OUT=/path/to/home/.hermes/cache/scratch/porttest/ cargo test -q -p or-io --lib porttest_fragment240 -- --nocapture
cd /path/to/home/.hermes/cache/scratch/porttest/ && /path/to/home/.local/share/gta6-ship/tools/openrage/target/debug/openrage-cli model replace frag240.rsc --geometry 0 --from /path/to/home/projects/gta6-cruiseschipmod/model/pasmodel-open.glb --primitive 6 --fill-missing --out dek240.rsc
cd /path/to/home/.hermes/cache/scratch/or-copy/ && PORTTEST_READBACK=/path/to/home/.hermes/cache/scratch/porttest/dek240.rsc PORTTEST_OUT=/path/to/home/.hermes/cache/scratch/porttest/ cargo test -q -p or-io --lib porttest_fragment240 -- --nocapture
```
