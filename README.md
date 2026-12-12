# SentinelLog

[![ci](https://github.com/jiaxingxue/sentinellog/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/jiaxingxue/sentinellog/actions/workflows/ci.yml)

**A tamper-evident audit trail and real-time anomaly watchdog for medical devices, on QNX 8.0.**

QNX Global Hackathon 2026, category: **Robotics & Medical**.

> Status (Dec 12, 2026): all three demo scenarios pass on QNX 8.0 in QEMU (19 of 19 checks, [`results/2026-12-11-w3/demo.log`](results/2026-12-11-w3/demo.log)). Every QNX claim below links to the `results/` folder that shows it.

## The problem

Medical devices such as medication fridges and infusion pumps must:

- raise alarms on time;
- keep records of alarms and settings changes that can be trusted afterwards.

If the alarm path waits on a logger, a stalled logger can delay the alarm. An edited log can hide what happened.

## What SentinelLog does

- **The watchdog** gets a sensor sample every 10 ms (100 Hz), timed by a QNX timer pulse and sent over QNX message passing. An EWMA/z-score detector raises alarms within the same period.
- **`auditlogd`** is a QNX **resource manager** at `/dev/auditlog`. Every `write()` becomes a **SHA-256 hash-chained** record, so editing, deleting or reordering a record is detected, unless the attacker rewrites every record after it as well. Checking against a known chain head catches that, and a cut-off tail: `host/verify.py` does this automatically when the run's `run.log` sits next to `audit.log` (see `docs/ARCHITECTURE.md` §2).
- **Isolation:** the alarm path never waits on the logger. If `auditlogd` crashes, alarms keep firing and the gap is recorded.
- **`host/verify.py`** checks the chain, pinpoints the exact tampered line, and produces an HTML report.

## Demo video

*(Link added once the video is public on YouTube. Script draft: `submission/video_script.md`.)*

## Architecture

```mermaid
flowchart LR
    SIM["sensor_sim<br/>SCHED_FIFO 40"] -- "sample" --> WD["watchdog<br/>SCHED_FIFO 30"]
    WD --> ALARM(["ALARM"])
    WD -. "write() O_NONBLOCK" .-> RM["auditlogd<br/>/dev/auditlog<br/>SCHED_FIFO 20"]
    RM --> LOG[("audit.log<br/>SHA-256 chain")]
    LOG --> VER["host/verify.py"]
```

Solid arrows are the alarm path, which never waits on the logger. Dotted arrows are audit writes. The priorities are the design targets from SPEC §1. The evidence table below shows which of them have been verified on QNX. More diagrams (the hash chain and one alarm end to end) are in [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). The interface contract is [`docs/SPEC.md`](docs/SPEC.md).

## Build and run

| Item | Value |
|---|---|
| QNX version | **QNX SDP 8.0** (QNX OS 8.0) |
| Target | **QEMU x86_64**, built with `mkqnximage --type=qemu` |
| Toolchain | **`qcc -Vgcc_ntox86_64`** (GCC-based QNX toolchain) |
| Host | Ubuntu 24.04 / WSL2, Python 3.8+ |

Run these steps one command per line:

```
source ~/qnx800/qnxsdp-env.sh
./scripts/build-qnx.sh
./scripts/run-qemu-usernet.sh
./qnx/demo/run-all.sh
```

`run-qemu-usernet.sh` boots the QEMU image with SSH forwarded to `localhost:2222` (run it in a second terminal). `run-all.sh` copies the binaries to the target and runs the three demo scenarios: CPU load, killing the logger, and tampering with the log. Results land in `results/current/`, and it takes about 2 minutes. To use another target, set `SL_TARGET=root@<host>` and `SL_SSH_PORT=22`. *(These two variables were renamed after Window 3 and have not yet been re-run on QNX.)*

To check any log by hand:

```
python3 host/verify.py results/2026-12-11-w3/kill-logger/audit.log --report report.html
```

Linux development build (no QNX needed; used by CI):

```
make test
```

> `platform/plat_posix.c` is a **development-only stand-in** that lets the code be tested on Linux. All results shown in the demo and this README come from QNX 8.0.

## Evidence of QNX use

Everything here was built with `qcc` and run on **QNX 8.0 in QEMU x86_64** during Chris's laptop windows. W1, W2 and W3 are the folders `results/2026-12-11-w1/`, `-w2/` and `-w3/`.

| File | QNX feature / API | Verified on QNX |
|---|---|---|
| `scripts/build-qnx.sh` | Built with `qcc -Vgcc_ntox86_64` | ✅ W1 [`build.log`](results/2026-12-11-w1/build.log) (`test_core`, `chaincat`, `auditlogd`); W3 [`build.log`](results/2026-12-11-w3/build.log) adds `watchdog`, `sensor_sim`, `cpu_hog` |
| `results/*/uname.txt` | Running on QNX 8.0 | ✅ W1 and W2 [`uname.txt`](results/2026-12-11-w2/uname.txt): `QNX noname 8.0.0 … x86pc x86_64`. `test_core` passes 68/68 on the target ([W1](results/2026-12-11-w1/test_core_qnx.txt), [W2 run.log](results/2026-12-11-w2/run.log)) |
| `qnx/auditlogd/auditlogd.c` | Resource manager: `resmgr_attach`, `iofunc_*`, `dispatch_*`, custom `io_write`/`io_read` | ✅ W1: `/dev/auditlog` registered ([`pidin.txt`](results/2026-12-11-w1/pidin.txt)). W2: `cat /dev/auditlog` returns `seq=37 head=94e6…`, and the 37-record log verifies `CHAIN INTACT` with the head check ([`demo.log`](results/2026-12-11-w2/demo.log)) |
| `qnx/auditlogd/auditlogd.c` | Restart and resume the chain (`sl_chain_resume`) | ✅ W3 kill-logger: after `kill -9` and a restart, the log records `BOOT … resumed seq=17`, and all 27 records verify `CHAIN INTACT` ([`audit.log`](results/2026-12-11-w3/kill-logger/audit.log)) |
| `platform/plat_qnx.c` | Periodic timer delivering **pulses**: `ChannelCreate`, `ConnectAttach`, `timer_create` + `SIGEV_PULSE_INIT`, `MsgReceivePulse` | ✅ W2 and W3: `sensor_sim` ran 3000 periods of 10 ms with `deadline_miss=0`, including under CPU load ([W3 demo.log](results/2026-12-11-w3/demo.log)) |
| `platform/plat_qnx.c` | **Message passing**: `name_attach`/`name_open`, `MsgSend`/`MsgReceive`/`MsgReply` | ✅ W2 and W3: `watchdog: listening on 'watchdog'`; 3000 samples sent by `sensor_sim`, `lost=0 … bad_msgs=0` ([W3 watchdog.out](results/2026-12-11-w3/cpu-hog/watchdog.out)) |
| `platform/plat_qnx.c`, `qnx/auditlogd/auditlogd.c` | Real-time priorities: `SCHED_FIFO` via `pthread_setschedparam`; `auditlogd` at a fixed priority | ✅ `auditlogd` showed `20f` in every W3 `pidin` snapshot, including under CPU load ([cpu-hog/pidin.txt](results/2026-12-11-w3/cpu-hog/pidin.txt), [kill-logger/pidin.txt](results/2026-12-11-w3/kill-logger/pidin.txt)). ☐ `sensor_sim` 40 and `watchdog` 30: each logs `sched=FIFO` at start, but in W3 `pidin` showed their receiving threads at `10f` under load. The cause is explained under *Priorities and QNX priority inheritance* below. The fix (#30) is pending a laptop run, so no priority claim is made for them yet |
| `platform/plat_qnx.c` | System logging: `slog2_register`, `slog2c` | ☐ Built and linked (W3); the slog2 output itself has not yet been captured with `slog2info` |

### Priorities and QNX priority inheritance

QNX message passing uses priority inheritance. A thread that receives a message or pulse runs at the sender's priority (or the pulse's), and keeps it until its next receive ([QNX 8.0 System Architecture: Priority inheritance and messages](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)). This prevents priority inversion. It also means `pidin` shows a server at its last sender's priority, not its own.

SentinelLog wants fixed priorities (`sensor_sim` 40, `watchdog` 30, `auditlogd` 20), so each receive channel is created with `_NTO_CHF_FIXED_PRIORITY`, which suppresses that inheritance ([`ChannelCreate()`](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/c/channelcreate.html)).

- In Window 3, `auditlogd` already did this, and it showed `20f` in every `pidin` snapshot.
- `sensor_sim` and `watchdog` did not do it yet, and they showed `10f`. The timer pulse carried the shell's launch priority (`SIGEV_PULSE_PRIO_INHERIT`), and the watchdog inherited it from the sampler.

So the Window 3 CPU-hog results (0 deadline misses, 13 µs alarm latency) were measured with the alarm path at an effective priority of 10. PR #30 fixes this, but the fix has not yet been verified on QNX.

## Metrics

All figures describe **SentinelLog's own behaviour** (alarm latency, deadline misses, triage time). They are not benchmarks of QNX and not comparisons with any other OS. They were measured in QEMU, an emulated target, so they show how our software behaves rather than what a given piece of hardware would do.

`alarm_latency_us` is the time from the sample's timestamp to the moment the watchdog raises the alarm (SPEC §5).

| Run | Scenario | Alarms | `alarm_latency_us` | Deadline misses (3000 periods) | Audit writes dropped | Chain |
|---|---|---|---|---|---|---|
| [W2](results/2026-12-11-w2/demo.log) | One injected excursion, no load | 1 | 28 | 0 | 0 | INTACT, 37 records |
| [W3 cpu-hog](results/2026-12-11-w3/demo.log) | Same excursion, with `cpu_hog` running 2 busy threads. Passed with the alarm path at effective priority 10 (see *Priorities* above); re-run with #30 pending | 1 | 13 | 0 | 0 | INTACT, 35 records |
| [W3 kill-logger](results/2026-12-11-w3/kill-logger/) | `auditlogd` killed at 12 s and restarted at 22 s; second alarm fires while it is down | 2 | 39, 20 | 0 | 12, recorded as one `AUDIT_GAP` | INTACT across the restart, 27 records |

In the tamper scenario ([`results/2026-12-11-w3/tamper/`](results/2026-12-11-w3/tamper/)), `verify.py` caught all five attacks on the W3 kill-logger log, which is a real QNX log. The attacks were: editing an alarm, editing an alarm and recomputing its hash, deleting the alarm, swapping two records, and cutting off the newest record. The last one is caught by the head check against `auditlogd`'s reported head.

## Repository layout

| Path | What it holds |
|---|---|
| `core/` | Portable C99: SHA-256, hash chain, EWMA/z-score detector, and their tests |
| `platform/` | `plat.h` OS layer; `plat_qnx.c` (QNX 8.0) and `plat_posix.c` (Linux dev stand-in) |
| `qnx/auditlogd/` | The `/dev/auditlog` resource manager (QNX only) |
| `apps/` | `sensor_sim`, `watchdog`, `cpu_hog` |
| `host/` | `verify.py` chain verifier and report |
| `results/` | Logs and metrics from QNX runs in QEMU, pushed from the developer's laptop |
| `codelab/` | Companion codelab draft |
| `docs/` | Spec, architecture, plan |

## Limitations

*(Filled in before submission.)* SentinelLog is a hackathon prototype *aligned with* audit-trail principles. It is not a certified medical device or component.

The detector thresholds (`ewma_alpha=0.05`, `z_thresh=5.0`, logged as a `CONFIG` record at start-up) were tuned on simulated sensor noise. In real use they would be calibrated for each device and sensor.

Our EWMA/z-score detector does not alarm on slow drift. During a gradual ramp its variance estimate grows along with the signal, so z stays around 1–3. At `z_thresh=5.0` it alarms only on ramps of roughly one noise standard deviation per sample or faster. This is a property of SentinelLog's detector, found in simulation. A real device would add a drift check, for example an absolute limit or a slower baseline.

## How it was built

Solo project by Jiaxing (Chris) Xue, Dec 8–15, 2026. I designed the system and its interfaces (`docs/SPEC.md`), reviewed every change, and built and verified it on QNX 8.0 myself. AI coding agents helped write and test code.

## License

MIT
