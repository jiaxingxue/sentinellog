# SentinelLog

[![ci](https://github.com/jiaxingxue/sentinellog/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/jiaxingxue/sentinellog/actions/workflows/ci.yml)

**A tamper-evident audit trail and real-time anomaly watchdog for medical devices, on QNX 8.0.**

QNX Global Hackathon 2026, category: **Robotics & Medical**.

> Status: work in progress (Dec 10, 2026). This README is filled in from `results/` as features are verified on QNX.

## The problem

Medical devices such as medication fridges and infusion pumps must:

- raise alarms on time;
- keep records of alarms and settings changes that can be trusted afterwards.

If the alarm path waits on a logger, a stalled logger can delay the alarm. An edited log can hide what happened.

## What SentinelLog does

- **The watchdog** samples a sensor at 100 Hz as a `SCHED_FIFO` real-time task. An EWMA/z-score detector raises alarms within the same period.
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

Solid arrows are the alarm path, which never waits on the logger. Dotted arrows are audit writes. More diagrams (the hash chain and one alarm end to end) are in [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). The interface contract is [`docs/SPEC.md`](docs/SPEC.md).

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
./scripts/run-qemu-demo.sh
python3 host/verify.py results/<run>/audit.log --report report.html
```

Linux development build (no QNX needed; used by CI):

```
make test
```

> `platform/plat_posix.c` is a **development-only stand-in** that lets the code be tested on Linux. All results shown in the demo and this README come from QNX 8.0.

## Evidence of QNX use

*(Filled in as items are verified on QNX; see `results/`.)*

| File | QNX feature / API | Verified on QNX |
|---|---|---|
| `qnx/auditlogd/auditlogd.c` | Resource manager: `resmgr_attach`, `iofunc_*`, `dispatch_*`, `io_write`/`io_read` handlers | ✅ Window 1, [`results/2026-12-11-w1/`](results/2026-12-11-w1/): `/dev/auditlog` registered (`pidin.txt`); the `audit.log` it wrote verifies as `CHAIN INTACT` on the host |
| `platform/plat_qnx.c` | Periodic timer delivering **pulses**: `timer_create` + `SIGEV_PULSE_INIT`, `ChannelCreate`, `MsgReceivePulse` | ☐ |
| `platform/plat_qnx.c` | Real-time priority: `SCHED_FIFO` | ☐ |
| `scripts/build-qnx.sh` | Built with `qcc -Vgcc_ntox86_64` | ✅ Window 1, [`results/2026-12-11-w1/build.log`](results/2026-12-11-w1/build.log) (rc=0: `test_core`, `chaincat`, `auditlogd`) |
| `results/*/uname.txt`, `pidin.txt` | Running on QNX 8.0 in QEMU | ✅ Window 1, [`results/2026-12-11-w1/uname.txt`](results/2026-12-11-w1/uname.txt) (`QNX 8.0.0 … x86_64`); `test_core` 68/68 on the target (`test_core_qnx.txt`) |

## Metrics

All figures describe **SentinelLog's own behaviour** (alarm latency, deadline misses, triage time). They are not benchmarks of QNX and not comparisons with any other OS.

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
