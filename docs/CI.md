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

## macOS runner and fallback

`ci.yml` (host tests), `e2e.yml` (offline menu), `v06-parity.yml` (row
verification) and `vodka-api.yml` (ThreadSanitizer) can use the repo-scoped
`vicewave-mac-mini` runner. The labels `self-hosted`, `macOS`, `ARM64` and
`vicewave-mac-mini` must **all** match. `macos-latest` remains the hosted
fallback and the matrix display name, so required checks and artifact names
stay stable. Linux jobs do not use the mini.

Only owner-triggered runs, including PRs from this repository, opt in when
the Actions repository variable `VICEWAVE_MAC_MINI` is `true`. Other runs,
including fork PRs, use GitHub-hosted machines. This is a public repository:
require approval for **all outside contributors** in Settings → Actions →
General. Inspect workflow changes before approving a fork run. Labels and
conditions in editable workflows are not access controls. Never approve a
fork workflow that targets the self-hosted runner.

Check for `online` before opting in. The mini runs one job at a time.
GitHub does not fail over an already queued job if the runner goes offline.
Set the variable to `false` (or delete it) and start a **new** dispatch or
push a new PR commit. Restore `true` only after the runner is back online.

```sh
repo=meneerkrabs/Vicewave
gh api "repos/$repo/actions/runners" --jq '.runners[] | [.name, .status, .busy, [.labels[].name]]'
gh variable set VICEWAVE_MAC_MINI -R "$repo" --body false  # hosted fallback
gh workflow run ci.yml -R "$repo" --ref main
read -r id  # numeric ID of the new run
gh api "repos/$repo/actions/runs/$id/jobs" --jq '.jobs[] | [.name, .runner_name, .conclusion, .html_url]'
```

The official ARM64 runner uses a separate `_work` checkout, not a developer
clone. Verify the archive against the SHA-256 from the repository's runner
downloads API before installation. Provision Xcode and its SDK, Python 3.12,
CMake, ccache, pkg-config and libpng. On this mini, `ci-bin` in the runner's
PATH selects Homebrew LLVM 22 for `clang` and `clang++`. With Xcode 26.3 on
macOS 26.6.2, even an empty ASan program hung at startup and TSan crashed.
Test both runtimes after a toolchain upgrade; do not skip the sanitizer tests.

The `svc.sh` LaunchAgent runs at user login,
not before login after a reboot. Manage it with `./svc.sh status`, `stop`
and `start` in `~/actions-runner-vicewave` from the logged-in session.
Use `GITHUB_ACTIONS_RUNNER_SERVICE_TEMPLATE="$PWD/ci.plist.template" ./svc.sh install`
on reinstall. The template sets a separate HOME,
runs under a local filesystem sandbox and invokes an owner/workflow/PR
check before jobs. Update that allowlist when adding or renaming workflows.
These precautions do not make a persistent runner safe for untrusted code.

## What runs automatically

Of the [12 workflows](../.github/workflows/), 11 run on pull requests and
pushes to `main`. CI and Portgen run for every change. The other nine use
path filters. All 12 also support manual dispatch.

- **CI** (`ci.yml`) runs the Linux and macOS host suites alongside the Ubuntu
  cross-build. Host builds reuse `ccache` by
  OS and architecture and Linux caches apt packages. LLVM and SDK downloads
  are keyed by the toolchain script and verified by SHA-256 before extraction.
  The build uses fixed timestamps, compares both ELFs to the hashes in
  [build.sh](../tools/romp/vise-luau/build/build.sh) and checks the embedded menu.
- **[Leonida portgen](PORTING-PIPELINE.md)** (`portgen.yml`) generates the
  release delta and full definition. It tests bytecode, VISE traces and C/Rust
  dispatch and publishes `leonida-portgen`.
- **[Leonida release parity](PARITY-CI.md)** (`parity.yml`) compares exact
  page/key pairs with pinned C coverage and publishes `leonida-parity`.
- **[Menu DSL](MENU-DSL.md)** (`menudsl.yml`) generates the menu, checks the
  freestanding C build and runs the host fixtures. `menu-dsl` contains the
  definition and coverage report, not console results.
- **[Mock console](MOCKCONSOLE.md)** (`mockconsole.yml`) tests the loader
  protocol and host bridge against a loopback server on Ubuntu.
- **[PandaMart core](PANDAMART-PORT.md)** (`pandamart.yml`) tests the Rust
  shop, host bridges and Luau file service and checks freestanding stack frames.
- **[VODKA API](VODKA-API.md)** (`vodka-api.yml`) checks all 306 ViceHook
  declarations against the host loopback and runs sanitizer tests.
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

## Manual release only

**[Release](RELEASING.md)** (`release.yml`) calls CI in build-only mode,
verifies the ELF pair and either previews the release or publishes it. A push,
pull request or tag alone does not publish a release.
