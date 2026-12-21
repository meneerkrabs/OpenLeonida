# Vicewave CI

## Queue a run

Sign in to GitHub CLI with write access to the repository. Pick **one** of these
commands. `gh workflow run` queues work on GitHub and returns without waiting
for the build. The same inputs appear under **Actions → CI → Run workflow**.

```sh
repo=meneerkrabs/Vicewave
gh workflow run ci.yml -R "$repo" --ref main -f build-only=true
gh workflow run ci.yml -R "$repo" --ref main -f run-nativedb=true -f cold=true
gh workflow run nativedb.yml -R "$repo" --ref main -f check-latest=true
gh workflow run sanitize.yml -R "$repo" --ref main -f strict=true
```

All `ci.yml` inputs default to `false`. `build-only` skips both hosts and Native DB,
even if `run-nativedb` is set. `cold` bypasses the Actions caches. The second
command runs the same checks as the weekly schedule. A newer run of the same
workflow and event on the same ref cancels its predecessor. Pushes do not
cancel a manual or scheduled run.

## Check status and download results

Use the run ID from the dispatch URL or the matching row in `gh run list`.
Check the commit and conclusion before treating an artifact as a passing build.

```sh
gh run list -R "$repo" --workflow ci.yml --branch main --event workflow_dispatch \
  --json databaseId,headSha,status,conclusion,url
read -r id  # paste the numeric run ID
gh run view "$id" -R "$repo"
gh run view "$id" -R "$repo" --log-failed  # if a job failed
gh run download "$id" -R "$repo" -n Vicewave -D "artifacts/$id"
(cd "artifacts/$id" && shasum -a 256 -c SHA256SUMS)
```

`Vicewave` contains `LeonidaMenu.elf`, `LeonidaLoader.elf`, `blobcheck.txt` and
`SHA256SUMS`. Use `-n host-ubuntu-latest` or `-n host-macos-latest` instead
for the JUnit report and available host log (seven days). Job summaries are
on the run's **Summary** page. These are offline checks, not a console test or
a deployment.

## What runs automatically

- **CI** runs on pushes to `main` and pull requests. The Linux and macOS host
  suites run alongside the Ubuntu cross-build. Host builds reuse `ccache` by
  OS and architecture and Linux caches apt packages. LLVM and SDK downloads
  are keyed by the toolchain script and verified by SHA-256 before extraction.
  The build uses fixed timestamps, compares both ELFs to the hashes in
  [build.sh](../tools/romp/vise-luau/build/build.sh) and checks the embedded menu.
- **[Menu E2E](E2E-CI.md)** runs offline scenarios on Linux and macOS after
  relevant changes. Use `gh workflow run e2e.yml -R "$repo" --ref main`.
- **[v0.6 menu parity](V06-PARITY-CI.md)** checks menu rows and host cases on
  macOS, with a `v06-parity` report. Run `gh workflow run v06-parity.yml -R "$repo" --ref main`.
- **Sanitize** runs the ASan/UBSan fixture after changes to the VISE or SDK
  integration trees. The randomized check is advisory by default. Dispatch
  with `strict=true` to require both tests. The summary shows the randomized
  step's actual outcome; download `sanitizer-logs` from that run for the logs.
- **Native DB** runs on changes to native inputs, generators and tables. It
  fetches the pinned indexes, verifies the offline snapshot and diffs generated
  files. A direct dispatch also checks the index URL advertised by gta6.gg
  unless `check-latest=false` is supplied.
- **Mondays at 04:23 UTC**, CI runs on the default branch without restoring
  caches and calls Native DB with the live URL check. A changed pin, different
  generated output, failed test or mismatched ELF fails the run. Review the
  upstream change before updating any reference hashes.
