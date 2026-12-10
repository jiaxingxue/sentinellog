# SentinelLog

**A tamper-evident audit trail and real-time anomaly watchdog for medical devices, on QNX 8.0.**

QNX Global Hackathon 2026, category: **Robotics & Medical**.

> Status: work in progress (Dec 10, 2026). This README is filled in from `results/` as features are verified on QNX.

## The problem

Medical devices such as medication fridges and infusion pumps must:

- raise alarms on time;
- keep records of alarms and settings changes that can be trusted afterwards.

On a general-purpose system, a stalled logger can delay the alarm. An edited log can hide what happened.

## What SentinelLog does

- **The watchdog** samples a sensor at 100 Hz as a `SCHED_FIFO` real-time task. An EWMA/z-score detector raises alarms within the same period.
- **`auditlogd`** is a QNX **resource manager** at `/dev/auditlog`. Every `write()` becomes a **SHA-256 hash-chained** record, so any edit, deletion or reordering can be detected.
- **Isolation:** the alarm path never waits on the logger. If `auditlogd` crashes, alarms keep firing and the gap is recorded.
- **`host/verify.py`** checks the chain, pinpoints the exact tampered line, and produces an HTML report.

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
| `qnx/auditlogd/auditlogd.c` | Resource manager: `resmgr_attach`, `iofunc_*`, `dispatch_*`, `io_write`/`io_read` handlers | ☐ |
| `platform/plat_qnx.c` | Periodic timer delivering **pulses**: `timer_create` + `SIGEV_PULSE_INIT`, `ChannelCreate`, `MsgReceivePulse` | ☐ |
| `platform/plat_qnx.c` | Real-time priority: `SCHED_FIFO` | ☐ |
| `scripts/build-qnx.sh` | Built with `qcc -Vgcc_ntox86_64` | ☐ |
| `results/*/uname.txt`, `pidin.txt` | Running on QNX 8.0 in QEMU | ☐ |

## Metrics

All figures describe **SentinelLog's own behaviour** (alarm latency, deadline misses, triage time). They are not benchmarks of QNX and not comparisons with any other OS.

## How it was built

Solo project by Jiaxing (Chris) Xue, Dec 8–15, 2026. I designed the system and its interfaces (`docs/SPEC.md`), reviewed every change, and built and verified it on QNX 8.0 myself. AI coding agents helped write and test code.

## License

MIT
