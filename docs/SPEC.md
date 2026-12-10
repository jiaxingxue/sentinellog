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
| `plat_send(ch, buf, len)` / `plat_recv(...)` | `MsgSend`/`MsgReceive`/`MsgReply` | `send`/`recvmsg` (`recvmsg` detects truncation via `MSG_TRUNC`) |
| `plat_chan_close(ch)` | `name_detach` / `name_close` | `close` (server end also removes the socket path) |
| `PLAT_CHAN_MAX` (512 bytes) | max message size; larger sends and too-small receive buffers fail with `EMSGSIZE` | same |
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

## 7. Optional ML triage add-on (switchable)

**Status:** approved by Chris in principle. Build it only after the go/no-go: `test_core` and `auditlogd` must be green on QNX in a laptop window. **The default is OFF.**

### 7.1 What it does

`triage` is a separate, low-priority process (SCHED_FIFO 10, below everything else in section 1). After the watchdog raises an `ALARM`, triage classifies it with a small decision tree that has been exported to C. It writes one `TRIAGE` record per alarm.

**It never suppresses, delays or changes an alarm.** The alarm path is identical with triage on or off.

### 7.2 Classes and output

- Classes: `NOMINAL`, `TRANSIENT`, `DRIFT`, `SENSOR_FAULT`, `EXCURSION`, `UNCLASSIFIED`.
- Record: `triage|TRIAGE|alarm_id=<n> class=<CLASS> conf=<0.00-1.00> model=<first 12 hex of model sha256> triage_us=<n>`.
- If `conf` is below 0.60, the record adds `review=human`.
- If triage misses its own budget (5 ms per alarm), it writes `class=UNCLASSIFIED`.

### 7.3 Model

- Generator: `sklearn DecisionTreeClassifier(max_depth<=5)`, trained on simulator scenarios and exported with **emlearn** or **m2cgen** (both MIT) to `triage/triage_model.h`.
- The model must use no malloc and no floating-point exceptions, and must be deterministic.
- **Never** label training data with an external AI service. Labels come from the simulator's ground truth.
- `model_sha256` = SHA-256 of `triage/triage_model.h`. `verify.py` checks that the hash in the `TRIAGE` and `CONFIG` records matches the committed file.
- Golden vectors (`triage/golden.csv`) must produce the same class on Linux and on QNX.

### 7.4 On/off switches

| Level | OFF (default) | ON |
|---|---|---|
| Build | `TRIAGE=0`: the triage sources are not compiled, and everything else builds and tests green | `TRIAGE=1 make test` / `TRIAGE=1 ./scripts/build-qnx.sh` |
| Run | `scripts/run-qemu-demo.sh --no-triage` (default): the triage process is not started | `scripts/run-qemu-demo.sh --triage` |

- The run records its mode once at start-up: `watchdog|CONFIG|triage=on model=<sha256-12>` or `watchdog|CONFIG|triage=off`.
- `verify.py` shows the mode in the report and flags `TRIAGE` records that appear while the mode is `off`.
- CI runs both builds: `TRIAGE=0` (required) and `TRIAGE=1` (required once the add-on lands).

### 7.5 Messaging rule

Describe triage everywhere (README, video, Devpost) as an *advisory label for human review*. It is not a diagnostic or certified medical function.
