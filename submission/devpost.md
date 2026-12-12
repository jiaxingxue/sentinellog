# Devpost text, v0 (draft)

> **Status: DRAFT v0, Dec 10, 2026.** For Chris to edit and paste into the Devpost form himself. Agents never post it.
>
> - `[TBD: …]` marks a fact that must come from a QNX run in `results/`. Do not fill one in from Linux runs or from memory.
> - Numbers describe **SentinelLog's own behaviour only**. No benchmarks of QNX itself and no comparisons with another OS (licence §4.6(i), organizer guidance).
> - Headings follow Devpost's standard sections, plus "How it uses QNX 8.0" (PLAN, Devpost write-up tips).

**Category:** Robotics & Medical

**Tagline (under 200 characters):** A tamper-evident audit trail and real-time alarm watchdog for medical devices, built on QNX 8.0 resource managers, pulses and real-time priorities.

---

## Inspiration

I come from banking, data analytics and compliance. In those worlds, an audit trail you can't trust is worse than none. Medical devices have the same two duties: raise an alarm on time, and keep a record of alarms and settings changes that can be trusted afterwards. I wanted to see whether QNX's process isolation and resource managers could give both at once, without the logger ever getting in the alarm's way.

## What it does

SentinelLog watches a simulated medical sensor (for example, a medication fridge temperature) and keeps a tamper-evident record of what happened.

- **Real-time watchdog.** A sampler runs every 10 ms as a `SCHED_FIFO` task, woken by a timer pulse. An EWMA/z-score detector raises an alarm in the same period. In our runs, alarm latency was `[TBD: from results/…/metrics.csv]`, with `[TBD]` deadline misses while a CPU-load process was running.
- **`/dev/auditlog`.** A QNX resource manager that any process can `write()` to. Each event becomes a SHA-256 hash-chained JSON record, so editing, deleting or reordering a record is detected, unless the attacker rewrites every record after it as well. Checking against a known chain head catches that, and a cut-off tail. At the end of each run the demo script reads the head from `/dev/auditlog` into the run log, and the verifier checks against it `[TBD: confirm on QNX]`.
- **Isolation.** The alarm path never waits on the logger. If `auditlogd` is killed, alarms keep firing, and the watchdog records how many audit writes it dropped (`AUDIT_GAP`). `[TBD: confirm with a QNX run]`
- **Host verifier.** `host/verify.py` checks every hash and link, points to the exact line that was tampered with, and writes an HTML report.

## How it uses QNX 8.0

Built solo Dec 8–15, 2026. Runs on **QNX SDP 8.0** in **QEMU x86_64** (image built with `mkqnximage`), compiled with **`qcc -Vgcc_ntox86_64`**. Evidence: `[TBD: results/<run>/uname.txt]`.

| QNX feature | File and functions |
|---|---|
| Resource manager at `/dev/auditlog` | `qnx/auditlogd/auditlogd.c`: `resmgr_attach()`, `iofunc_func_init()`, `iofunc_write_verify()`, `dispatch_block()`/`dispatch_handler()`, custom `io_write` and `io_read` |
| Periodic timer delivering pulses | `platform/plat_qnx.c`: `ChannelCreate()`, `ConnectAttach()`, `SIGEV_PULSE_INIT`, `timer_create()`, `MsgReceivePulse()` |
| Real-time priorities | `platform/plat_qnx.c`: `pthread_setschedparam(SCHED_FIFO)`; sampler 40 > watchdog 30 > logger 20 |
| Message passing | `platform/plat_qnx.c`: `name_attach()`/`name_open()`, `MsgSend()`/`MsgReceive()`/`MsgReply()` `[TBD: once built on QNX]` |
| System logging | `platform/plat_qnx.c`: `slog2f()` `[TBD: once built on QNX]` |

`platform/plat_posix.c` is a development-only stand-in so the logic could be tested on Linux in CI. Every result in this write-up and the video comes from QNX 8.0.

## How we built it

- **Design first.** I wrote the interface contract (`docs/SPEC.md`): record format, event types, priorities and the platform layer. Every interface change went through me.
- **Two lanes.** AI coding agents wrote and tested code in the cloud on plain Linux, through pull requests, with a separate reviewer agent. No QNX software ever ran in the cloud. In short windows on my own laptop, I built the code with `qcc`, ran it in QEMU, and pushed the logs back to the repo (`results/`) so the agents could fix what failed.
- **Thin QNX layer.** Everything QNX-specific lives in two places, so the rest is portable C99 and Python that CI tests on every change.
- *AI disclosure:* "Designed, verified and demoed by me; I used AI coding agents to help write and test code, and reviewed every change."

## Challenges we ran into

`[TBD: fill from the laptop windows, e.g. first qcc build errors, QEMU networking in WSL2.]`

## Accomplishments that we're proud of

- The alarm keeps firing while the logger is down. `[TBD: confirm on QNX]`
- One changed character in the log is found and pinpointed.
- `[TBD]`

## What we learned

`[TBD: in Chris's own words. Suggested themes: what a resource manager is; pulses vs signals; why priorities make isolation real.]`

## What's next for SentinelLog

- Signing the chain head periodically, so an attacker can't rewrite the whole log.
- A multithreaded resource manager and secpol security policies.
- Running on a Raspberry Pi with a real temperature sensor.
- The optional advisory triage label (only if it ships; described as an advisory label for human review, never a diagnostic).

## Honesty note

SentinelLog is a hackathon prototype *aligned with* audit-trail principles. It is not a certified medical device or component.

Our detector does not catch slow drift. A gradual ramp raises its variance estimate too, so z stays low, and at `z_thresh=5.0` it alarms only on ramps of about one noise standard deviation per sample or faster. This is a limit of our software, found in simulation, not of QNX.

## Built with

C, QNX SDP 8.0, QEMU, Python, GitHub Actions

## Links

- Repo: https://github.com/jiaxingxue/sentinellog
- Video: `[TBD: YouTube URL]`
- Codelab (bonus field): `[TBD: Chris's PR URL on qnx/codelabs]`
