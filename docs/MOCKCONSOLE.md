# Mock console: testing the loader chain without a PS5

`tools/mockconsole/` is a loopback stand-in for ps5debug-NG plus a host build of the
loader's protocol and bridge code. It lets CI exercise the allocation → protect →
image write → hook slots → mailbox/bridge sequence with no console, no game and no
real process memory.

AnyPS5 (a relinker to Linux, not an emulator) is not used; the loader ELF is never
executed on the host. Instead the host test compiles the production functions from
`LeonidaLoader/source/main.c` verbatim and links them against the production
`bridge.c` and the menu's host-side RPC sources.

## Files

| File | Role |
| --- | --- |
| `tools/mockconsole/mock_ps5debug.py` | Fake ps5debug-NG server (`127.0.0.1:744` by default), command state machine, file-backed mmap memory, error/status handling, optional CLI. |
| `tools/mockconsole/host.c` | Host harness that calls the production loader functions (`dbg_alloc`, `dbg_alloc_hinted`, `dbg_protect_range`, `dbg_write_image`, `dbg_write`, `dbg_read`, `slots_good`, `bridge_rd/wr`) and the real menu bridge/tick. |
| `tools/mockconsole/test_mockconsole.py` | Unittest suite: wire framing/error cases, 744 listener test, production `host.c` run over stdin and over TCP 744, and a full-size packet-order client. |
| `.github/workflows/mockconsole.yml` | Ubuntu CI job that installs `build-essential`/`python3`, permits unprivileged bind of port 744 and runs the suite. |

## Wire protocol implemented

All integers are little-endian. Request framing is the loader's
`struct cmd_packet { u32 magic=0xFFAABBCC; u32 cmd; u32 datalen }` followed by the
packed body. Status words are returned as the raw bit-pair-swapped values the
loader compares against (`CMD_SUCCESS` is `0x80000000` on the wire).

| Command | Body | Response read by `main.c` |
| --- | --- | --- |
| `CMD_PROC_READ` `0xBDAA0002` | `{u32 pid; u64 address; u32 length}` (16 B) | `status`, then `length` raw bytes on OK. |
| `CMD_PROC_WRITE` `0xBDAA0003` | `{u32 pid; u64 address; u32 length}` (16 B), then raw bytes | Two-phase exactly as `dbg_write()` expects: `status` (OK) **before** the data bytes, then a final `status` after the bytes. A refused write returns one error status before any data phase. |
| `CMD_PROC_PROTECT` `0xBDAA0008` | `{u32 pid; u64 address; u32 length; u32 prot}` (20 B) | `status`. Address and length must be 16 KiB (`0x4000`) aligned; `prot=7` makes pages writable in the mock. |
| `CMD_PROC_ALLOC` `0xBDAA000B` | `{u32 pid; u32 length}` (8 B) | `status` + `u64 address` on OK; just `status` on error (matching `dbg_alloc`). |
| `CMD_PROC_ALLOC_HINTED` `0xBDAA000E` | `{u32 pid; u64 hint; u32 length}` (16 B) | `status` + `u64 address`; on error still 8 zero bytes after the error status because `dbg_alloc_hinted()` always reads 8 bytes. |

Error codes follow ps5debug-NG (`protocol.h` / `PROTOCOL.md`): `CMD_ERROR`
`0xF0000001`, `CMD_TOO_MUCH_DATA` `0xF0000002`, `CMD_DATA_NULL` `0xF0000003`;
an unknown command returns `CMD_ERROR`, a bad body length returns `CMD_DATA_NULL`,
a datalen above 1 MiB returns `CMD_TOO_MUCH_DATA`, and bad magic closes the
connection after an error status.

For completeness the mock also answers `CMD_PROC_LIST` (`0xBDAA0001`, 36-byte
`{char p_comm[32]; int pid;}` entries, as a switchable extra), `CMD_PROC_NOP`
(`0xBDAACC06`) and `CMD_DEBUG_ATTACH` (`0xBDBB0001`). The loader does **not** use
those: it finds `eboot.bin` through `sysctl(KERN_PROC_PROC)` and only opens one
TCP connection for read/write/protect/alloc. Attach in the mock only returns a
status; it never ptraces or opens the port-755 interrupt channel.

## Mock memory

- Regions are file-backed `mmap` slices (`Memory`), keyed by fixture addresses.
  `--memory-file PATH` (CLI) or `Console(memory_path=...)` keeps the backing file
  inspectable; otherwise it lives in an anonymous temp file.
- Fixture addresses are deliberately non-canonical tokens (`0xABCD000100000000`…)
  so nothing can brush a real host address. The first `0x4000` page is the
  hook-slot page; a bump allocator hands out 16 KiB-aligned regions from
  `IMAGE = SLOTS + 0x4000`. Only the control page at `CTRL = SLOTS + 0x800000`
  is hinted. The full-size fixture reserves the 576 KiB shared libc heap
  immediately after the image in the same region. The host build checks the
  fixture size against the loader's `LIBC_HEAP_SIZE` at compile time.
- Allocations start read-only in the mock. `CMD_PROC_PROTECT` with `prot=7` marks
  the pages writable, so a write before protect is refused and the tests prove
  the loader's protect-before-write order. The slot page is writable from the
  start, like the game's own slot memory.
- `CMD_PROC_WRITE` writes into the mmap slice; `CMD_PROC_READ` reads it back.
  The full-size client test writes a 0x290000-byte image in 64 KiB chunks
  (the same chunking as `dbg_write_image`) and checks the bytes and magic
  readback.

## What the tests drive

1. **Wire tests** (`Wire`): fragmented headers, wrong PID, unaligned protect,
   write-before-protect denial, the two-phase write handshake, readback, error
   statuses, `HINTED` error still returning 8 bytes, process-list/attach/nop,
   malformed framing, file-backed memory.
2. **Host round trip** (`Loader.test_image_slots_and_tick_round_trip`): builds
   `host.c` with production `main.c` functions extracted verbatim plus production
   `bridge.c`, `menu_lifecycle.c`, `tick_rpc.c` and `mcp_protocol.c`, runs it with
   the mock socket on stdin, and checks:
   - `find_eboot_pid()` reads a `kinfo_proc` blob (`ki_structsize`, `ki_pid`,
     `ki_comm="eboot.bin"`) supplied through the host `sysctl` shim;
   - `alloc → alloc_hinted → protect pages → image write (chunked) → slot writes
     → mailbox → bridge tick`;
   - the image contains `OL_RPC_MAGIC` = `0x3158424350524C4F` (low `0x50524C4F`
     `"OLRP"`, high `0x31584243` `"CBX1"`), the pad/acquire/lock slots hold the
     expected fixture values, and the bridge publishes the JSON-RPC response
     after the menu tick marks the mailbox DONE/EMPTY.
3. **Port 744 tests** (`Port744`, `Loader.test_host_over_tcp_port_744`): start
   the listener on `127.0.0.1:744`, talk to it from a Python client and from the
   compiled host (`host --connect 127.0.0.1 744`).
4. **Full-size packet-order test** (`Loader.test_full_chain_packet_order_from_main_c`):
   models the allocation order for a `0x290000`-byte fixture image. Three
   `PROC_ALLOC`s reserve the trampoline, extension and combined image/heap;
   a single `PROC_ALLOC_HINTED` reserves the control page. The test checks
   202 page protects (164 image + 36 heap + control + trampoline), 41 image
   writes that leave the heap untouched, mailbox magic, three slot writes
   with readback and the mailbox request.

Both fixtures check protect-before-write. The smaller `host.c` round trip
uses a synthetic image and control page, not the full allocation sequence.
The Python fixture models the sequence; it does not execute `main()`.

## Running locally

```sh
python3 -B tools/mockconsole/test_mockconsole.py
```

Port 744 is privileged: on Linux, enable it for the runner (CI does this):

```sh
sudo sysctl -w net.ipv4.ip_unprivileged_port_start=744
```

On macOS non-root cannot bind 744; the two 744 tests skip with a reason and the
rest still run (in Docker as root, or on Linux after the sysctl, all 8 run).
Standalone server for manual probing:

```sh
python3 tools/mockconsole/mock_ps5debug.py --port 744 --memory-file /tmp/mock.mem
```

## What is mocked / what is not

Mocked:

- ps5debug-NG TCP listener and framing/status layout for the five loader commands
  (plus list/nop/attach), including the raw status-word quirk and the hinted
  error response shape.
- File-backed process memory with 16 KiB page protections and a simple bump
  allocator; hook-slot page; mailbox/image bytes.
- Process discovery input (`kinfo_proc` records) through a host `sysctl` shim.
- Menu tick response in the host build through the production host RPC/tick
  sources (`mcp_host_stub.c` + `tick_rpc.c`), not a real menu ELF.

Not mocked / not executed:

- No real PS5, no GTA VI process, no `ptrace`, no kernel R/W, no `kernel_dynlib_resolve`
  (`resolve()` returns nothing in `host.c`), no real `ps5debug-NG` under SceShellCore.
- The loader's `main()` is not run; only the extracted protocol/bridge helpers are.
  Code hooks (PPID/trampoline/lock hook), HUD lookup, the real menu ELF load,
  `vo_relay`, the actual game's slot resets and the 1-second watchdog loop are not
  exercised here.
- Real code addresses: fixture tokens stand in for the game's hook slots; the
  visual-site protects against game text pages are not sent (not mapped).
- ps5debug features outside this chain (auth/scans, breakpoints, port 755
  interrupts, proper arena/timing behavior) are not modelled. The mock serves one
  connection at a time.
