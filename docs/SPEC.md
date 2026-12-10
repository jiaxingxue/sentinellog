# SentinelLog Interface Specification (v0.1)

**Owner:** the lead agent. Only Chris approves changes to this file.
**Target:** QNX SDP 8.0 on QEMU x86_64. Toolchain: `qcc -Vgcc_ntox86_64`.
**Dev stand-in:** Linux (gcc 12 or later) via `platform/plat_posix.c`. This build is for development only, and **the submission evidence comes only from QNX runs**.

## 1. Components

| Process | Priority (QNX) | Role |
|---|---|---|
| `sensor_sim` | SCHED_FIFO 40 | Periodic 10 ms sampler (100 Hz). Replays `data/*.csv` or generates a signal with injected faults. Sends each sample to `watchdog`. |
| `watchdog` | SCHED_FIFO 30 | EWMA/z-score detector (`core/ewma.c`). It raises the alarm **within the same period**, and writes events to `/dev/auditlog`. |
| `triage` (optional, Thu go/no-go) | SCHED_FIFO 10 | A decision tree exported to C. It labels alarms **after** they fire. It never suppresses or delays an alarm. |
| `auditlogd` | SCHED_FIFO 20 | A resource manager at `/dev/auditlog`. Each `write()` becomes one audit event, which it appends as a hash-chained record. |
| `cpu_hog` | SCHED_OTHER | A load generator for the demo |
| `host/verify.py` | host | Verifies the chain, locates tampering, and builds the report |

The alarm path (`sensor_sim → watchdog → alarm`) **must not depend on `auditlogd`**. If `auditlogd` dies, alarms keep firing, and `watchdog` counts the audit writes it dropped.

## 2. Audit record format (one JSON line per record)

```
{"seq":<u64>,"ts_ns":<u64>,"src":"<str>","type":"<str>","msg":"<str>","prev":"<64 hex>","hash":"<64 hex>"}
```

- Fields appear **in exactly this order**, with no spaces.
- `src` and `type` are 1–31 chars of `[A-Za-z0-9_.-]`.
- `msg` is 0–255 chars and is JSON-escaped (`\"`, `\\`, `\n`, plus control characters as `\u00XX`).
- `body` = the line up to, but not including, `,"hash":"…"}`.
- `hash = SHA-256(body)`, written as lowercase hex.
- `prev` = the previous record's `hash`. The genesis record has `prev` set to 64 zeros, and its `seq` starts at 1.
- **Verification rules:**
  - each record's `hash` matches its `body`;
  - each record's `prev` equals the previous record's `hash`;
  - `seq` increases by exactly 1;
  - `ts_ns` never decreases.

### Event types

| `type` | Written by | `msg` example |
|---|---|---|
| `BOOT` | auditlogd | `auditlogd start pid=1234` |
| `SAMPLE_SUMMARY` | watchdog (every 1 s) | `n=100 mean=4.12 max_z=1.3 deadline_miss=0` |
| `ALARM` | watchdog | `alarm_id=7 value=9.80 z=5.2 latency_us=41` |
| `ALARM_CLEAR` | watchdog | `alarm_id=7` |
| `TRIAGE` | triage | `alarm_id=7 class=EXCURSION conf=0.93 model=<sha256-12>` |
| `AUDIT_GAP` | watchdog | `dropped=3 reason=auditlogd_unavailable` |
| `CONFIG` | any | `ewma_alpha=0.05 z_thresh=4.0` |

## 3. Writing to `/dev/auditlog`

Clients `open("/dev/auditlog", O_WRONLY)` and `write()` **one event per call**, in this form:

```
<src>|<type>|<msg>\n
```

`auditlogd` adds `seq`, `ts_ns` (from `clock_gettime(CLOCK_REALTIME)`), `prev` and `hash`, then appends the record to `/data/sentinellog/audit.log`, or to the path given by `-o`.

- A malformed write returns `EINVAL`.
- A write over 512 bytes returns `EMSGSIZE`.
- Reading `/dev/auditlog` returns a status line: `seq=<n> head=<hash>\n`.

The `-o` option gives the log path. The same format applies on Linux, where the dev stand-in writes `results/dev/audit.log` directly through `core/` (see `plat_posix.c`).

## 4. Platform layer (`platform/plat.h`)

QNX-specific calls live **only** in `plat_qnx.c` and `qnx/auditlogd/`. Everything else is portable C99 plus `plat.h`.

| Function | QNX implementation | POSIX dev stand-in |
|---|---|---|
| `plat_now_ns()` | `clock_gettime(CLOCK_MONOTONIC)` | same |
| `plat_set_fifo(prio)` | `pthread_setschedparam(SCHED_FIFO)` | best-effort, and ignored if not permitted |
| `plat_periodic_start(period_ns)` / `plat_periodic_wait()` | `timer_create` + `SIGEV_PULSE_INIT` → `MsgReceivePulse` | `clock_nanosleep(TIMER_ABSTIME)` |
| `plat_chan_server(name)` / `plat_chan_connect(name)` | `name_attach` / `name_open` | UNIX datagram socket at `/tmp/sentinellog-<name>` |
| `plat_send(ch, buf, len)` / `plat_recv(...)` | `MsgSend`/`MsgReceive`/`MsgReply` | `sendto`/`recvfrom` |
| `plat_log(level, fmt, ...)` | `slogf` (slog2) | stderr |

## 5. Metrics (our own software only)

- `alarm_latency_us`: the time from the sample timestamp to when the alarm is raised.
- `deadline_miss`: the number of periods where the sampler woke more than 1 period late.
- `triage_us`: the time per triage inference.

**Never publish timings of QNX itself, and never compare QNX with Linux or any other OS.** This follows the organizer guidance on licence section 4.6(i).

## 6. Results folder (pushed from Chris's laptop)

`results/YYYY-MM-DD-wN/` contains:

- `build.log`
- `run.log`
- `uname.txt`
- `pidin.txt`
- `audit.log`
- `metrics.csv` (`ts_ns,metric,value`)
- `notes.md`
