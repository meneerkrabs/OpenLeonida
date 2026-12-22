# PS5Upload: why AVA1 calls failed while the helper was alive

**Incident: 22 December 2026 · PS5 kernel `r226348` · desktop, engine and helper `13.1.38`.**
See the [follow-up](#follow-up-on-the-patched-engine) for the later engine test.

The repeated failure was **replacement of the AVA1 control session**, not a
helper crash loop. A new connection using the same device identity displaced
the old one. The server also ran out of connection slots. There was **one
confirmed process change** in the incident window: a requested restore stopped
PID 244 and started PID 288. The new helper immediately had the same problem.

**First action:** use one engine for this console, including background clients.
Do not use `consoles_helper_ensure` as a health check. An unreachable result can
be cached; it does not mean the helper is absent.

## What the two sides recorded

Times are Mac CET, 09:46:00 inclusive to 10:15:00 exclusive. `E` below is
`~/Library/Application Support/com.phantomptr.ps5upload/engine/engine.log.old`
at capture; `J` is `~/.ps5upload/events/events-20261222.jsonl`. Rotation changes
filenames. `GET /api/event-journal?since=1797929160000&until=1797930899999&limit=10000`
returned the same 6,860 event sequence numbers as J:17719–24578 (`dropped=0`).
The engine mirrors helper stderr in batches; J timestamps on helper lines are
**collection times**, not individual disconnect times (`helper_mirror.rs:1–5`).[7]
The console clock was ahead: the same new instance reported AVA1 started at
09:18:36Z on the PS5 but was already visible at 09:03:52Z on the Mac. Use the
PID, instance and order, not a direct subtraction of the clocks.

- **6,105** distinct session IDs in helper lines starting `[ava1] connection ended: sid=`
  with `lane=0 reason=session-replaced err=0`. Median age **95 ms** across
  6,104 readable `age_ms` fields. These are control sessions, not failed API calls.
- **73** `reason=limit` records with `detail="too many connections"` and **18**
  `reason=peer-reset err=32` with `detail="sending: Broken pipe"`.
- **One** `helper_exit` and **one** `helper_ready` (J:22505,22577). From 10:03:53
  to 10:15, another **1,792** replacements and **22** limit records, no further exit.

The console corroborated this independently of HTTP status codes. `files_list`
and `files_read` found the logs under `/data/ps5upload/`. The `ava1_ends.log`
snapshot read at 10:21:59 contained 49 replacements and one limit refusal in
50 rows. In `stderr.log:127–130`, these are the literal fields and lines in
order (addresses and session IDs omitted):

```text
lane=0 reason=session-replaced err=0
age_ms=88 idle_ms=36 peer="ps5upload" detail="the device opened a new session"
lane=0 reason=limit err=0
age_ms=0 idle_ms=0 peer="" detail="too many connections"
ava1: resumed (clock gap); rebinding port 9120
ava1: listener on port 9120 rebound (resume)
```

In the AVA1 version shipped with this release, `ava1_server.c:440–465,682–689`
compares the peer identity and closes the old sockets. Lines 33,1961–1989
distinguish the **global** 64-connection cap from the per-address and allocation
errors; only the global branch emits the exact wording above.[1] A superseded
connection releases its address slot immediately but its global slot only at
last reference (`:461–474`).[1] This explains why rapid reconnects can hit the
cap without 64 separate users. It does not prove a connection leak.

## From a lost session to a PID change

Selected unmodified engine lines (E:11536,12264,12470,13775,14291,14293,14323,14609):

```text
[engine:warn] ts=1797929225126 [files] app_launch failed: PPSA38500 in 3107 ms: payload rejected APP_LAUNCH: ava1_unreachable: the console did not answer on the AVA1 port in time
[engine:debug] ts=1797929760306 [api] GET /api/ps5/ui/state -> 502 (3111ms)
[engine:debug] ts=1797929846186 [api] POST /api/ps5/fs/read-preview -> 502 (160ms)
[engine:debug] ts=1797930086799 [api] POST /api/ps5/fs/write-bytes -> 502 (25ms)
[engine:debug] ts=1797930212839 [api] POST /api/ps5/fs/stat -> 502 (2942ms)
[engine:debug] ts=1797930212840 [api] GET /api/ps5/status -> 502 (0ms)
[engine:debug] ts=1797930227802 [api] POST /api/pkg/payload-restore -> 200 (14961ms)
[engine:debug] ts=1797930458957 [api] GET /api/ps5/list-dir -> 502 (0ms)
```

- **09:48:47**, E:11694–11696: `another ps5upload engine using the same identity is connected to this console`;
  `its session ended 255 times in 120s; last reason: connection closed`.
  This is a rate-based warning, **not** identification of another host
  (`pool.rs:286–292,437–483`).[2] The helper reason above establishes identity
  reuse. `ps`/`lsof` at 10:15 showed one local desktop (PID 56415), its engine
  (56421, listening on 19113) and one engine TCP connection to 9120. The host
  routed the console through a Tailscale subnet route (`utun4`). The peer
  address alone cannot distinguish a second engine behind that route from
  competing reconnects within one client. No second machine was inspected.
- **09:52:03.379**, J:19331: `payload rejected STATUS: ava1_unreachable: the console did not answer on the AVA1 port in time`.
  J:19333: `status ok` at **09:52:08.987**, without a helper restart.
  J:20690 at **09:57:23.736**: `reconnecting in 610ms: connection lost: connection closed`.
- **10:03:32.839**, E:14290–14294: session open failed (`in 2936 ms: connection closed`),
  then stat failed and status returned 502 in 0 ms. The saved
  `/api/ps5/connect-timings` sample at `1797930212844` had `cached_verdict=true`,
  `reason=ava1_unreachable`, `total_ms=0`. A fresh LAN session probe has a
  3 s budget; an ordinary refusal is remembered for 5 s with a recheck possible
  after 2 s (`console.rs:25–42,249–287`; `pool.rs:166–176`).[3][2]
  A 0 ms failure need not have crossed the network.
- **10:03:32.841** estimated restore start (completion minus 14,961 ms).
  E:14308: `port closed; process gone after 7.6 s`; E:14321–14323:
  `(asked): sent 15058336 bytes`, then `POST /api/pkg/payload-restore -> 200`.
  Stat succeeded at **10:03:51.885** (E:14330). `helper_ensure` returns
  `running:true,sent:false` on success but posts this restore on an unsuccessful
  HTTP status, including a cached 502 (`consoles.rs:423–436`).[4] The restore
  path requests `node.shutdown` (`payload_lifecycle.rs:13–18`, `runtime.c:11577–11611`).[5][8]
  The timing matches that path; the logs do not identify the initiating caller.
- **10:07:38.957**, E:14607–14610: list-dir failed again, just after a 3,108 ms
  mesh failure. `~/.hermes/logs/agent.log:19246` at **10:07:38.959** names
  `FS_LIST_DIR(/data/openleonida-menu-rpc/): ava1_unreachable`. This was not
  confined to one file, FUSE, or the menu: status, launch and UI also failed.

Console `startup.log:2668,2678–2679,2687,2690–2691,2721` (raw PS5 clock):

```text
1797895354.775 pid=244 v13.1.38 AVA1_STARTED
1797931101.656 pid=244 v13.1.38 SHUTDOWN_REQUESTED
1797931101.668 pid=244 v13.1.38 STOP_WATCHDOG_ARMED
1797931109.602 pid=244 v13.1.38 STOP_AVA1_DONE rc=0x5
1797931109.625 pid=244 v13.1.38 EXIT
1797931114.580 pid=288 v13.1.38 ENTER_MAIN
1797931116.282 pid=288 v13.1.38 AVA1_STARTED
```

`stderr.log.old` tail (from byte 4375573; also J:22505,22548–22550) and
`stderr.log:2,4` (J:22552,22554):

```text
[payload2] shutdown requested: node_shutdown
[ava1] stop: 2 RPC worker(s) still running after 2000 ms
[ava1] stop: 1 RPC worker(s) still running; the data layer is left to the exit
ava1: stop was slow (0x5): sessions or a Sony call outlived the soft wait
[payload2] prior instance: clean
[payload2]   pid=288 name=ps5upload.elf (ours)
```

The stop was slow, but the watchdog was armed **after** the request, not the
trigger. No helper fault stack, SIGSEGV, abort, assertion or OOM appeared in
these records. The `Too many open files` at `stderr.log:25` was the deliberate
startup descriptor probe followed by `open-file budget 495` (`main.c:871–874,1004–1007,1040–1042`).[6]
The SIGKILLs at J:19852,20131 name the game, not the helper.

## Wake, network and Remote Play

`power.log:70–74` records PID 244 waking and settling to `phase=normal`.
All 71 `resumed (clock gap)` messages in the window were within five journal
rows after a limit refusal. This check also fires on a delayed accept loop and
rebinds the listener, not the process (`ava1_server.c:1845–1890`).[1] It is
not evidence of 71 sleeps. The stall's precise cause is unmeasured.

The first launch timeout preceded the 09:50:08 Remote Play start (E:11799).
The later stream ended on its own at 10:16:20 (`engine.log:339–341`, 300 s
without a page). A read-only log read still failed at 10:18:11 and recovered
at 10:20:11 (`engine.log:453,579–580`). At 10:23:03 `consoles_status` returned
in 12 ms of engine time, `prior_instance=clean`, matching PID 288's instance.
`consoles_link_history` only then recorded the restart; it timestamps detection,
not the actual outage. Remote Play is not necessary for the failure. Latency may
amplify it but does not explain the explicit same-identity replacements.

## Mitigation and verification plan at the time of the incident

1. Check all authorized clients, including the subnet router, for a second
   desktop, service or background poller. Coordinate one engine per console;
   if separate engines are necessary, give each its own data directory and
   identity.[2] Do not stop a client's jobs or streams as a diagnostic shortcut.
2. Share a single reconnect per console across callers. Back off with jitter
   beyond the negative-cache interval for **idempotent reads only**, with a
   fixed deadline. Never replay a write or launch on a lost acknowledgement;
   check the matching reply ID or actual state first (`mcp/menu_rpc.py:27–33,82–93`).
3. Original proposal: distinguish cached/timeout/closed from confirmed
   absence. Return an indeterminate state instead of restoring on a generic 502;
   require explicit approval for replacement. Log the caller, cache hit and
   reconnect reason. Do not raise the connection cap as a first fix.
4. Verification gate: hold the game and stream conditions fixed. Compare two
   equal five-minute windows before and after isolating one engine, with the
   same paced status/list/read workload. Require stable helper instance, no
   restore, no replacements, limit refusals or 502s. If churn persists, trace
   competing reconnects in that engine and measure accept-loop stalls. Use
   `engine_events_recent` (`/api/event-journal`), `logs_recent` (`/api/logs/recent`)
   and `consoles_connect_timings` before issuing another status call. For live
   events use `GET /api/events`; for recorded drops use `GET /api/ps5/link-history`.
   Inspect the actual tool result, not just HTTP on `/mcp`: E:14272–14274
   pairs a list-dir 502 with an MCP 200.

Only diagnostics were read. No restore, wake, restart, configuration change or
change to Remote Play was issued during this investigation.

## Follow-up on the patched engine

On 22 December the desktop and console helper stayed at `13.1.38`. Only the
engine changed: local PS5Upload commit `07bfc18` on top of the `13.1.55`
[tag](https://github.com/phantomptr/ps5upload/tree/2aa07d46c795ff58da8059100245dcd44903c757).
The [recovery change](HELPER-STABILITY-CODE.md#local-engine-change) is not
part of that tag.

The local records `smoke-live.log` and `audit-live.log` show **10 consecutive
calls in 71.9 ms**, without retries. The installed engine matched the local
build. The helper instance and start time were unchanged.

| Call | HTTP 200 responses |
| --- | ---: |
| `consoles_status` | 4 |
| `files_list` | 3 |
| `files_read` | 3 |

The contiguous 26-line smoke-test window recorded no send, restore, helper
restart, timeout or closed connection. The [two-slider test](MDSL-EFFECT.md)
also completed later. Neither run substitutes for the paired five-minute
windows above or proves that the patch alone resolved the incident.

## Sources

[1] https://github.com/phantomptr/ava1/blob/c04d5b1ff8f8935cfc7e7213fe5ae4d28f73757e/c/ava1_server.c
[2] https://github.com/phantomptr/ps5upload/blob/af513a861c865059d9e78e8da188856a4b8f918f/engine/crates/ps5upload-ava1/src/pool.rs
[3] https://github.com/phantomptr/ps5upload/blob/af513a861c865059d9e78e8da188856a4b8f918f/engine/crates/ps5upload-ava1/src/console.rs
[4] https://github.com/phantomptr/ps5upload/blob/af513a861c865059d9e78e8da188856a4b8f918f/engine/crates/ps5upload-engine/src/mcp/tools/consoles.rs
[5] https://github.com/phantomptr/ps5upload/blob/af513a861c865059d9e78e8da188856a4b8f918f/engine/crates/ps5upload-core/src/payload_lifecycle.rs
[6] https://github.com/phantomptr/ps5upload/blob/af513a861c865059d9e78e8da188856a4b8f918f/payload/src/main.c
[7] https://github.com/phantomptr/ps5upload/blob/af513a861c865059d9e78e8da188856a4b8f918f/engine/crates/ps5upload-engine/src/helper_mirror.rs
[8] https://github.com/phantomptr/ps5upload/blob/af513a861c865059d9e78e8da188856a4b8f918f/payload/src/runtime.c
