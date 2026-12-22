# AVA1: a replaced session is not a restarted helper

**The dominant failure was a new AVA1 session displacing the old one.** The
helper explicitly recorded `session-replaced` for 1,907 of 1,939 connection
ends in the sample. A separate recovery path did shut down a live helper.
It explains an instance change, not the original burst of disconnects. Do not
call `consoles_helper_ensure` as a health check or after each failed file call.

## Evidence and scope

Read-only source and existing Mac logs, no console requests, builds or deploys.
The local PS5Upload checkout was 13.1.19 (`f2afea3`), not the installed app's
13.1.38. The mirrored startup banner after the restore also says 13.1.38.
References below use [PS5Upload v13.1.38](https://github.com/phantomptr/ps5upload/tree/af513a861c865059d9e78e8da188856a4b8f918f)
and its pinned [AVA1 submodule](https://github.com/phantomptr/ava1/tree/c04d5b1ff8f8935cfc7e7213fe5ae4d28f73757e).
`E/`, `A/`, `C/` mean `engine/crates/ps5upload-{engine,ava1,core}/src/`
respectively; `P/` is `payload/src/`, `V/` is the AVA1 repository root.
Vicewave paths refer to `e3a72e8`.

**2026-12-22, 09:00 to 09:10 UTC, end exclusive.** In the local
`events-20261222.jsonl` snapshot, rows 21506–23690, count helper
`connection ended:` lines by `reason`, not the engine's aggregated
`session_died` events. All 1,907 replacements were control lane 0 with distinct
logged session IDs. The other reasons were `limit` (22, all `too many
connections`), `peer-reset` (7) and `stopping` (3). There was one `helper_exit`
(`shutdown requested: node_shutdown`) and one `helper_ready`.

| UTC, engine log snapshot | What happened |
| --- | --- |
| 09:03:21–27, `engine.log.old:14263-14284` | Process list, stat and two preview reads succeeded. List failed after 3,363 ms, then three stat calls failed in 0 ms each. |
| 09:03:32, `:14290-14298` | A new AVA1 session failed with `connection closed` after 2,936 ms. Stat failed; status returned 502 in 0 ms. A loader operation followed. |
| 09:03:43–47, `:14308-14324` | The engine recorded the old helper's port closing and its lifetime sentinel disappearing, then one `(asked)` send, a successful `payload-restore` and completion of an MCP request. No `(unattended)` send in this window. |
| 09:03:51 onward, `:14328-14338,14445,14450,14556` | Stat, preview reads and list recovered. A session failed again before the next local Remote Play start at 09:05:10 and another failed after it. |

The journal had **797** replacement records before the list failure (row 22387)
and **975** after the new ready line (22577). In between: shutdown (22505),
three stopping connections and workers still running after 2 s (22545–22550),
then a fresh startup reporting `prior instance: clean` (22551–22552). Helper
lines are copied in batches and timestamped on ingestion (`E/helper_mirror.rs:108-129,464-491`,
`C/events.rs:122-138`); these are **journal counts**, not an exact on-console
rate. The restore sequence matches MCP ensure. `(asked)` means explicit mode,
not proof of a particular shell script or human caller.

## Why a working port can coexist with failed calls

1. **Session replacement, observed.** A new normal session for the same peer
   identity supersedes the existing one. The server marks it replaced and
   shuts down its member sockets (`V/c/ava1_server.c:445-463,674-688,1549-1558`).
   EOF maps to `Closed`; an outstanding request can surface `Lost` after a
   250 ms late-reply allowance (`V/crates/ava1/src/conn.rs:310-335`,
   `V/crates/ava1/src/session.rs:279-290`, `V/crates/ava1/src/error.rs:76-81`).
   This requires neither a process exit nor loss of ping or the listener.
   The pool already serializes connects and reuses a live session **per host
   string, per process** (`A/pool.rs:56-61,1268-1305,1546-1559`,
   `C/events.rs:85-105`). Distinct aliases need not share that lock. Two
   independent pools using one identity can evict each other; even one pool
   can replace its own forgotten session
   ([shared_identity.rs:63-100](https://github.com/phantomptr/ps5upload/blob/af513a861c865059d9e78e8da188856a4b8f918f/engine/crates/ps5upload-ava1/tests/shared_identity.rs#L63-L100)).
   The logs identify the mechanism, not the competing initiator. One local
   engine was visible at inspection; a single visible source address cannot
   distinguish processes or clients behind a routed connection.

   **First fix:** route all callers for this console through one engine and
   one canonical address. Independent engines need separate data directories
   and their own pairing. Log the caller, normalized pool key, dial target,
   session generation and reason for each new dial or `forget_if`. Coalesce
   reconnects across known aliases of the same console. Do not relax the
   server's one-session rule or assume a second machine without evidence.

2. **A possible feedback loop even without ensure.** Each new cached session
   starts a background thread. Its mesh greeting uses the ordinary management
   path, which can dial again if that session has already been displaced
   (`A/pool.rs:1348-1351`, `E/lib.rs:14158-14161`, `E/mesh_api.rs:451-461`,
   `C/mesh.rs:13-14,57-58`, `A/mgmt.rs:950-958`). This can sustain churn; the
   log does not establish which caller first displaced the session.

   **Fix:** bind the greeting to the new session generation. Drop stale
   greetings rather than letting background work reconnect on its own.

3. **Connection pressure, observed; RPC exhaustion not established.** The
   server allows 16 sessions, 64 connections globally and by default 24 per
   IP. Replacement releases the IP charge early; the global count falls on
   the last reference. The exact `too many connections` detail selects the
   global cap, not the per-IP branch. Admission sends `ERR_BUSY` then closes
   that new socket (`V/c/ava1_server.c:32-44,457-475,1802-1808,1958-1996`).
   That is different from a busy RPC on an established session. The journal
   also shows 22 clock-gap warnings. The accept loop can rebind the listener
   after a gap over 10 s; that alone is not a process restart
   (`V/c/ava1_server.h:155-159`, `V/c/ava1_server.c:1846-1889`).

   **Fix:** stop the reconnect churn first. Back off and share the result of
   one reconnect attempt; do not raise worker limits or open a fresh session
   per file. Track live and draining connections separately if limits persist.

## How ensure amplifies the outage

- `E/mcp/tools/consoles.rs:31-45,423-440`: GET status. A 2xx returns
  `running:true,sent:false`. A failed internal dispatch propagates via `?`;
  **any returned non-2xx**, including a transient 502 or 500, falls through
  to POST `payload-restore`. It ignores `reason` and `helper_alive` from
  `E/lib.rs:7847-7866,7946-7975`. The existing test even expects a generic
  502 to send (`E/mcp/tests.rs:3704-3735`). A successful send means bytes
  delivered, not readiness. HTTP 200 with `ok:false` is a tool error
  (`E/pkg_install.rs:1093-1138`, `E/mcp/tools/mod.rs:362-390`).
- Ensure omits `mode`, so it is **explicit**, not automatic. Install, tracked
  job, Play Together, loader mutex and 45 s cooldown guards still apply. The
  under-lock status check uses 3 s, but an error becomes `None`; even a
  healthy, non-busy answer does **not** veto an explicit send. Automatic mode
  without `replace` vetoes an answering helper and has additional limits
  (four sends/hour, stop after two qualifying console restarts). Explicit
  sends clear that bookkeeping. A broken send after connection also starts
  cooldown (`E/helper_send.rs:41-86,257-285,360-374,492-535,602-652,668-716`).
- This path actively requests `NODE_SHUTDOWN` with `if_idle` **before**
  writing the replacement. Only an explicit busy result blocks eviction;
  silence is not a veto. The call budget is 2 s, outer wait 5 s plus 600 ms
  grace. An ACK adds waits for the port and lifetime sentinel (up to 20 s
  and 75 s respectively, then 1 s; older helpers use 15 s settle instead).
  See `C/payload_lifecycle.rs:55-124,252-269,402-404,780-798,891-910,974-993`.
  A broken write can therefore leave the old helper down. This also occurred
  in the earlier `engine.log.old.4:10961-10986` sequence.
- The helper's busy list does not count every short RPC from the same caller.
  It acknowledges an idle shutdown and normally defers it 300 ms
  (`P/runtime.c:11302-11316,11596-11611`). Stop tears down AVA1
  (`P/main.c:1039-1045`, `P/ava1_stop.c:59-74`). If the old instance remains,
  a new instance can also request takeover and escalate on failure
  (`P/takeover.c:47-76`, `P/main.c:741-775`). That escalation is **not**
  what the sampled clean exit shows.

**Minimal change:** remove ensure from generic retry handlers. In the engine,
reuse the strict absence classification of `E/host_helper.rs:60-105`, not a
string match on `ava1_unreachable` or even `helper_not_ava1`. Keep explicit
replacement a separate user action. A safe policy for ensure is:

```text
single_flight(canonical_console):
    fresh = status_without_cached_failure()
    if fresh.answered: return running_without_send
    if fresh != helper_port_refused_and_loader_confirmed: return fresh.error
    under existing loader lock, revalidate absence and all busy/cooldown guards
    if unknown, starting, port open, or helper present: do not send
    otherwise request one guarded automatic start (replace=false, force=false)
    wait for a fresh ready instance; never resend while starting
```

This was the proposal for `13.1.38`, not an option in that release. See the
[local engine change](#local-engine-change) below. Changing `mode` alone still
allows an unanswered final check. Do not recursively acquire the loader lock;
put the final veto inside the existing gate. The desktop `AppShell` is a
separate path: 15 s ticks, at least 30 s between attempts, per-host in-flight
check, fresh status and four open-port holds before a send can be considered
(`client/src/layout/AppShell.tsx:235,1030-1035,1046-1110,1167,1275-1287`,
`client/src/lib/autoRedeploy.ts:212-228`). It defaults to automatic mode
(`client/src/lib/ensurePayloadCurrent.ts:120-157,433-438`). Disabling
`auto_bring_up` and `auto_redeploy_on_wake` for isolation does not disable
MCP ensure. The Vicewave relay itself never calls ensure.

## Deadlines and retries in the file bridge

This path is MCP over HTTP, not a FUSE mount. `mcp/load_map.py:4-9` and
`mcp/menu_rpc.py:6-7,55-93` implement list, **one** write of `request`, then
poll `/data/openleonida-menu-rpc/response` for the matching ID. Default total
budget 25 s; HTTP timeout at most 8 s per call, capped by remaining time.
A missing response is polled again. A transport failure is not a missing file.

The `FS_LIST_DIR`, `FS_STAT`, `FS_READ` and `FS_WRITE_BYTES` labels map to
list, stat, read and write RPCs. The helper dispatches them through
`P/ava1_glue.c:223-249` and `P/mgmt_table.def:136-143` to
`P/mgmt_fs.c:114,221,418,500`. `FOCUS_PROBE` and `APP_LAUNCH` share that
transport, not those file handlers. `connection lost: connection closed`
can therefore appear across all these methods without implicating a particular
path or the game process.

| Stage | Bound and behavior | Source |
| --- | --- | --- |
| Session preflight | 3 s on the home route, 20 s on an engine-classified tailnet route. This is where `did not answer on the AVA1 port in time` originates, **before** a file RPC. The normal link handshake is 10 s, heartbeat 2 s, dead after 12 s. | `A/console.rs:27-42,243-330`, `A/pool.rs:31-52`, `P/ava1_glue.c:288-302`, `V/crates/ava1/src/session.rs:46-52` |
| Cached failure | Normally 5 s; 12 s for rest/unreachable power, 30 s for not paired. Except pairing, a 300 ms TCP recheck is eligible every 2 s. A burst can repeat one error in 0 ms. | `A/console.rs:209,257-270`, `A/pool.rs:169-179,654-675,721-734` |
| Status | Normally 2 s per wait, not an end-to-end cap. Lost link: forget and retry once. First RPC timeout: 500 ms TCP check. Closed/unresponsive: forget and fail. Open but silent ≥4 s: renew once. Otherwise `status_slow`. Tailnet waits 8 s / stale 10 s. No process restart here. | `E/lib.rs:7793-7800`, `A/mgmt.rs:41-66,487-599` |
| File routes | List and stat default to 30 s; preview read 10 s; write bytes 30 s. The adapter loops reads and chunks large writes. | `E/mcp/tools/files.rs:240-277`, `E/mcp/tools/more_files.rs:252`, `E/lib.rs:2841,5233-5239,6221`, `E/console_files_api.rs:152-173`, `C/mgmt.rs:331,543-552`, `C/fs_ops.rs:73-100,124-129,737-743`, `C/diagnostics.rs:595`, `A/mgmt.rs:715-728,783-792,825-908` |
| UI and launch | `console_ui_state` calls focus (30 s default) then best-effort users. Launch uses 60 s. Both reach the Sony mutex; the file handlers do not take that lock. | `E/console_automation_api.rs:530-539`, `C/focus.rs:124`, `C/fs_ops.rs:1171,1302-1311`, `P/focus_probe.c:214-221`, `P/register.c:2257,2308-2324`, `P/mgmt_table.def:19,61,136-143` |

`A/mgmt.rs:33-37,74-87,112-137,180-246,350-355,410-466,950-958`:
a per-host gate has six general slots and two reserved for priority work;
long Sony calls also share two permits. The helper has eight RPC workers per
session; overflow normally returns `ERR_BUSY`, not a disconnect
(`V/c/ava1_server.c:1086-1113,1133-1143`). Busy replies retry after
100/300/900 ms. After preflight, lost/closed/I/O errors allow one replay of
read-only calls including list, stat, read and focus, **not** write or launch.
A plain attempt timeout includes queueing and returns an error. None of these
branches deploys a helper. Remote Play video uses a separate UDP stream;
frame requests use the live feed (`C/rp_stream/mod.rs:14-18`,
`E/rp_automation.rs:280-322,352-408`). Two to five **sequential** calls do not
by themselves exhaust the RPC gate.

**Bridge fix:** serialize the whole mailbox exchange across callers, not just
individual HTTP calls. Writes share a per-path temporary file before rename
(`P/mgmt_fs.c:500-542,567-594`). On ambiguous write failure, reconcile only
by matching the original request ID and nonce, never by repeating the write.
Allow bounded read backoff within one deadline. Raising the 30 s default does
not change the 3 s session preflight or fix a replaced socket.

**Offline checks:** `python3.12 -B -m unittest test_rpc_transport` from `mcp/`
passed all ten tests. The five existing `test_status_recovery` cases fail on
this base before I/O: `tries=3, delay=0` gives a zero budget
(`mcp/test_status_recovery.py:19`, `mcp/menu_rpc.py:55-68`). A positive-budget
mock confirmed that lost write acknowledgement currently stops the exchange.
Use a fake monotonic clock and a positive budget for that regression. For the
engine, change the generic-502 send expectation to zero sends; also check slow,
cached failure, recovered-under-lock and concurrent ensure cases. Success means
stable session and instance, no unexpected restores, and one write per request.
No fix was applied during this `13.1.38` investigation.

## Local engine change

The later smoke test used local PS5Upload commit `07bfc18` (parent `2aa07d4`,
version `13.1.55`). The [unmodified tag](https://github.com/phantomptr/ps5upload/blob/2aa07d46c795ff58da8059100245dcd44903c757/engine/crates/ps5upload-engine/src/mcp/tools/consoles.rs#L435-L451)
still requests a restore after an unsuccessful status response. The local
patch shares reconnects and concurrent ensure requests per console. It treats
transport failures as inconclusive and rechecks absence under the loader lock
before starting a helper. This is an engine change, not a new console helper.
See the [smoke-test results and limits](HELPER-STABILITY.md#follow-up-on-the-patched-engine).
