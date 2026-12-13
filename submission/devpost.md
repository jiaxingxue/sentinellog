# Devpost text, v1 (draft)

> **Status: DRAFT v2, Dec 13, 2026. The evidence run is Window 4 (`results/2026-12-12-w1`), plus W1/W2 for the build, `uname` and `test_core`.** For Chris to edit and paste into the Devpost form himself. Agents never post it.
>
> - Every number below comes from a QNX run in `results/`, and the source folder is given next to it. `[TBD: …]` marks what is still open.
> - Numbers describe **SentinelLog's own behaviour only**, measured in QEMU. No benchmarks of QNX itself and no comparisons with another OS (licence §4.6(i), organizer guidance).
> - Priorities 40/30/20 under load are confirmed by `pidin` in W4 (`cpu-hog/pidin.txt`), so they may be claimed. Earlier W3 figures are not used, because that run predates the priority fix.
> - Headings follow Devpost's standard sections, plus "How it uses QNX 8.0" (PLAN, Devpost write-up tips).

**Category:** Robotics & Medical

**Tagline (under 200 characters):** A tamper-evident audit trail and real-time alarm watchdog for medical devices, built on QNX 8.0 resource managers, message passing and timer pulses.

---

## Inspiration

I come from banking, data analytics and compliance. In those worlds, an audit trail you can't trust is worse than none. Medical devices have the same two duties: raise an alarm on time, and keep a record of alarms and settings changes that can be trusted afterwards. I wanted to see whether QNX's process isolation and resource managers could give both at once, without the logger ever getting in the alarm's way.

## What it does

SentinelLog watches a simulated medical sensor (for example, a medication fridge temperature) and keeps a tamper-evident record of what happened.

- **Real-time watchdog.** A sampler is woken every 10 ms by a timer pulse and sends each sample to the watchdog over QNX message passing. An EWMA/z-score detector raises the alarm in the same period. On QNX in QEMU, with a CPU-load process running two busy threads, the alarm was raised **16 µs** after its sample, with **0 deadline misses in 3000 periods**. A mid-run `pidin` confirmed that the sampler ran at SCHED_FIFO 40, the watchdog at 30 and the logger at 20, while the load ran at 10 (`results/2026-12-12-w1`, cpu-hog).
- **`/dev/auditlog`.** A QNX resource manager that any process can `write()` to. Each event becomes a SHA-256 hash-chained JSON record. Editing, deleting or reordering a record is detected, unless the attacker rewrites every record after it as well. Checking against the head that `auditlogd` reports catches that case, and also a cut-off tail.
- **Isolation.** The alarm path never waits on the logger. In our kill test, `auditlogd` was killed with `kill -9`, and an alarm still fired while it was down. The watchdog counted 12 dropped audit writes. When `auditlogd` restarted, it resumed the same chain, and the watchdog wrote one `AUDIT_GAP dropped=12` record. All 27 records verify intact (`results/2026-12-12-w1`, kill-logger).
- **Host verifier.** `host/verify.py` checks every hash, link, sequence number and timestamp. It points to the exact line that was changed and writes an HTML report. On that real QNX log it caught all five attacks we tried: an edit, an edit with the hash recomputed, a deletion, a swap, and a cut-off tail (`results/2026-12-12-w1`, tamper).

## How it uses QNX 8.0

Built solo Dec 8–15, 2026. Runs on **QNX SDP 8.0** in **QEMU x86_64**, compiled with **`qcc -Vgcc_ntox86_64`**. `uname` on the target reports `QNX noname 8.0.0 … x86pc x86_64` (`results/2026-12-11-w2/uname.txt`). All three demo scenarios pass on QNX, 20 of 20 checks (`results/2026-12-12-w1/demo.log`).

| QNX feature | File and functions | Shown on QNX in |
|---|---|---|
| Resource manager at `/dev/auditlog` | `qnx/auditlogd/auditlogd.c`: `resmgr_attach()`, `iofunc_func_init()`, `iofunc_write_verify()`, `dispatch_block()`/`dispatch_handler()`, custom `io_write` and `io_read` | W1 (registered), W2 (37-record chain plus head from `cat /dev/auditlog`), W3/W4 (restart and resume) |
| Periodic timer delivering pulses | `platform/plat_qnx.c`: `ChannelCreate()`, `ConnectAttach()`, `SIGEV_PULSE_INIT`, `timer_create()`, `MsgReceivePulse()` | W2–W4: 3000 periods of 10 ms, 0 deadline misses, including under CPU load |
| Message passing | `platform/plat_qnx.c`: `name_attach()`/`name_open()`, `MsgSend()`/`MsgReceive()`/`MsgReply()` | W2–W4: 3000 samples, 0 lost |
| Real-time priorities | `platform/plat_qnx.c`: `pthread_setschedparam(SCHED_FIFO)`; channels created with `_NTO_CHF_FIXED_PRIORITY` | W4 mid-run `pidin` under CPU load: sampler `40f`, watchdog `30f`, logger `20f`, load `10r` |
| System logging | `platform/plat_qnx.c`: `slog2_register()`, `slog2c()` | Built in W3/W4; `slog2info` output not captured yet `[TBD]` |

`platform/plat_posix.c` is a development-only stand-in so the logic could be tested on Linux in CI. Every result in this write-up and the video comes from QNX 8.0.

## How we built it

- **Design first.** I wrote the interface contract (`docs/SPEC.md`): record format, event types, priorities and the platform layer. Every interface change went through me.
- **Two lanes.** AI coding agents wrote and tested code in the cloud on plain Linux, through pull requests, with a separate reviewer agent. No QNX software ever ran in the cloud. In short windows on my own laptop, I built the code with `qcc`, ran it in QEMU, and pushed the logs back to the repo (`results/`) so the agents could fix what failed.
- **Thin QNX layer.** Everything QNX-specific lives in two places, so the rest is portable C99 and Python that CI tests on every change.
- *AI disclosure:* "Designed, verified and demoed by me; I used AI coding agents to help write and test code, and reviewed every change."

## Challenges we ran into

- **QEMU networking in WSL2.** Bridged networking didn't work, so I ran QEMU with user-mode networking and SSH forwarded to port 2222 (`scripts/run-qemu-usernet.sh`).
- **A name collision with the SDK.** The QNX environment script sets `QNX_TARGET` to the SDK path. Our demo scripts used the same name, which broke our first demo run. Our variables are now `SL_TARGET` and `SL_SSH_PORT`.
- **Priorities that move.** `pidin` showed our processes running at priorities we hadn't set. QNX message passing uses priority inheritance: a receiving thread runs at its sender's (or pulse's) priority until its next receive. Our logger already turned that off with `_NTO_CHF_FIXED_PRIORITY`, but the sampler and watchdog inherited the shell's priority 10 from their timer pulse. The fix gives their channels fixed priorities too, and the next run's `pidin` showed 40/30/20 under load.
- `[TBD: Chris, anything else from the laptop windows.]`

## Accomplishments that we're proud of

- The alarm kept firing while the logger was dead, and the restarted logger recorded exactly how many entries it missed.
- One changed number in a real QNX log is found and pinpointed to its line, even when the attacker recomputes that record's hash.
- The whole demo runs with one command and checks itself: 20 of 20 checks pass on QNX, including the priority checks read from `pidin`.

## What we learned

`[TBD: in Chris's own words. Suggested themes: what a resource manager is; pulses vs signals; how message passing carries priority from client to server.]`

## What's next for SentinelLog

- Signing the chain head periodically, so an attacker can't rewrite the whole log.
- A drift check alongside the z-score detector (see the honesty note).
- A multithreaded resource manager and secpol security policies.
- Running on a Raspberry Pi with a real temperature sensor.
- An advisory triage label for human review (never a diagnostic) that classifies each alarm after it fires. We prototyped one but did not ship it, because it isn't verified on QNX yet.

## Honesty note

SentinelLog is a hackathon prototype *aligned with* audit-trail principles. It is not a certified medical device or component. The numbers above were measured in QEMU and describe our software's behaviour in that setting.

The detector thresholds (`ewma_alpha=0.05`, `z_thresh=5.0`, written to the log as a `CONFIG` record at start-up) were tuned on simulated sensor noise. A real device would calibrate them for each device and sensor.

Our detector does not catch slow drift. A gradual ramp raises its variance estimate too, so z stays low, and at `z_thresh=5.0` it alarms only on ramps of about one noise standard deviation per sample or faster. This is a limit of our software, found in simulation, not of QNX.

## Built with

C, QNX SDP 8.0, QEMU, Python, GitHub Actions

## Links

- Repo: https://github.com/jiaxingxue/sentinellog
- Video: `[TBD: YouTube URL]`
- Codelab (bonus field): `[TBD: Chris's PR URL on qnx/codelabs]`
