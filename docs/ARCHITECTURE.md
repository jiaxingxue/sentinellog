# SentinelLog architecture

This page explains how SentinelLog fits together. The interface contract is `docs/SPEC.md`; if this page and the SPEC ever disagree, the SPEC wins.

> **Status (Dec 13, 2026):** the design shown here has been built with `qcc` and run on QNX 8.0 in QEMU. The evidence is in `results/`, and the README's "Evidence of QNX use" table links to it.

## 1. Components and data flow

```mermaid
flowchart LR
    subgraph QNX["QNX 8.0 target (QEMU x86_64)"]
        direction LR
        SIM["sensor_sim<br/>SCHED_FIFO 40<br/>10 ms timer pulse"]
        WD["watchdog<br/>SCHED_FIFO 30<br/>EWMA / z-score"]
        ALARM(["ALARM raised<br/>same period"])
        TRI["triage (optional, off by default)<br/>SCHED_FIFO 10<br/>advisory label only"]
        RM["auditlogd<br/>SCHED_FIFO 20<br/>resource manager<br/>/dev/auditlog"]
        LOG[("audit.log<br/>SHA-256 hash chain<br/>one JSON line per record")]
        HOG["cpu_hog<br/>SCHED_OTHER<br/>demo load"]
    end
    subgraph HOST["Host (laptop)"]
        VER["host/verify.py<br/>chain check + HTML report"]
    end

    SIM -- "sample (MsgSend)" --> WD
    WD --> ALARM
    WD -. "write() O_NONBLOCK<br/>src|type|msg" .-> RM
    TRI -. "write() TRIAGE record" .-> RM
    ALARM -. "alarm_id" .-> TRI
    RM --> LOG
    LOG -- "copied off target" --> VER
```

- **Solid arrows** are the alarm path. It must never wait on the logger.
- **Dotted arrows** are audit writes. The watchdog opens `/dev/auditlog` with `O_NONBLOCK`. If a write fails, it counts the drop and later writes one `AUDIT_GAP` record (SPEC §1, §2).
- Priorities follow SPEC §1: sampler 40 > watchdog 30 > auditlogd 20 > triage 10 > cpu_hog (SCHED_OTHER).
- `triage` is the gated add-on from SPEC §7. It is built only with `TRIAGE=1`, and its output is an *advisory label for human review*, not a diagnostic function.

## 2. The hash chain

```mermaid
flowchart LR
    G["seq=1 BOOT<br/>prev = 000…000<br/>hash = H1"] --> R2["seq=2 CONFIG<br/>prev = H1<br/>hash = H2"]
    R2 --> R3["seq=3 ALARM<br/>prev = H2<br/>hash = H3"]
    R3 --> R4["seq=4 ALARM_CLEAR<br/>prev = H3<br/>hash = H4"]
```

Each record's `hash` is SHA-256 of its own body, and the body includes `prev`, the previous record's hash (SPEC §2). So:

- **Edit** a record and its hash no longer matches its body.
- **Delete** a record (other than the newest) and the next record's `prev` no longer matches, and `seq` jumps.
- **Reorder** records and `seq` and `prev` both break.

`host/verify.py` reports the first line where any of these checks fails.

**Limit: the end of the log.** The chain alone can't tell that the newest records were cut off, or that the tail was rewritten from some point onward (the attacker can recompute the hashes, since there is no secret). To catch that, compare the log's last hash with a head recorded elsewhere: `cat /dev/auditlog` prints `seq=<n> head=<hash>` (SPEC §3), and `scripts/run-qemu-demo.sh` records that line in `run.log` as `AUDITLOG_STATUS seq=<n> head=<hash>` after the last write. `host/verify.py` then checks the log's end against it automatically when `run.log` sits next to `audit.log` (output ends with `head check: against <file>`), or explicitly with `--expect-head`. On QNX, the Window 4 tamper scenario shows it catching a cut-off record (`results/2026-12-12-w1/tamper/`). Periodic signing of the head is listed as future work.

## 3. One alarm, end to end

```mermaid
sequenceDiagram
    participant T as Timer (pulse)
    participant S as sensor_sim
    participant W as watchdog
    participant A as auditlogd (/dev/auditlog)
    participant V as verify.py (host)
    T->>S: pulse every 10 ms
    S->>W: sample (value, ts_ns)
    W->>W: EWMA / z-score update
    Note over W: z > threshold, so raise ALARM now,<br/>latency_us = now - sample ts
    W-)A: write "watchdog|ALARM|alarm_id=7 ..." (non-blocking)
    A->>A: add seq, ts_ns, prev, hash, then append
    Note over W,A: If auditlogd is down, the alarm still fires<br/>and the watchdog counts dropped writes
    A-->>V: audit.log copied to host after the run
    V->>V: check hash, prev, seq, ts_ns
```

## 4. Where QNX is used

QNX-specific code lives only in `platform/plat_qnx.c` and `qnx/auditlogd/` (SPEC §4). Everything else is portable C99 or Python. `platform/plat_posix.c` is a development-only stand-in so the logic can be tested on Linux in CI. Demo results come only from QNX 8.0.

| QNX feature | Where | QNX 8.0 documentation |
|---|---|---|
| Resource manager at `/dev/auditlog` | `qnx/auditlogd/auditlogd.c` | [Writing a Resource Manager](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.resmgr/topic/about.html); [Handling Read and Write Messages](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.resmgr/topic/read_write.html); [`resmgr_attach()`](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/r/resmgr_attach.html) |
| Periodic timer delivering pulses | `platform/plat_qnx.c` | [`timer_create()`](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/t/timer_create.html); [`MsgReceivePulse()`](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/m/msgreceivepulse.html) |
| Real-time priorities (`SCHED_FIFO`) | `platform/plat_qnx.c` | `pthread_setschedparam()` in the QNX 8.0 C Library Reference |
| Message passing between processes | `platform/plat_qnx.c` (`plat_chan_*`) | `name_attach()`, `name_open()`, `MsgSend()`, `MsgReceive()`, `MsgReply()` in the QNX 8.0 C Library Reference |
| System logging | `platform/plat_qnx.c` (`plat_log`) | `slog2f()` in the QNX 8.0 C Library Reference |

The README's "Evidence of QNX use" table tracks which of these has been verified on QNX, with a link to the `results/` folder that shows it.
