# Devpost form answers, v3

> **Status: v3, Dec 14, 2026. Matches the README on `main`.** For Chris to paste into the Devpost form himself. Agents never post it.
>
> - **Evidence:** the evidence run is `results/2026-12-12-w1` (Window 4, 20/20 checks, `pidin` 40f/30f/20f under load). `uname` and `test_core` come from `results/2026-12-11-w2`. The codelab hand-run is `results/2026-12-14-codelab`. The demo video was recorded from `results/2026-12-14-0832-main` (20/20 checks again, `latency_us=13`).
> - **Metrics:** numbers describe **SentinelLog's own behaviour only**, measured in QEMU. No benchmarks of QNX itself and no comparisons with another OS (licence §4.6(i), organizer guidance).
> - **Triage:** cut. It appears only as one "What's next" line.
> - **Wording:** say tamper-*evident* (changes are detected), never tamper-proof.
> - **Ready to paste.** Video URL and "What we learned" filled in Dec 14.

## Form fields

| Field | Answer |
|---|---|
| Project name | SentinelLog |
| Elevator pitch (≤ 200 chars) | A tamper-evident audit trail and real-time alarm watchdog for medical devices, built on QNX 8.0 resource managers, message passing and timer pulses. |
| Category | Robotics & Medical |
| Built with | c, qnx, qnx-sdp-8.0, qemu, python, github-actions |
| Try it out (links) | https://github.com/jiaxingxue/sentinellog |
| Video demo link | https://youtu.be/S-BlJpH3y_A (2:06) |
| QNX version / target / toolchain (if asked) | QNX SDP 8.0 · QEMU x86_64 (`mkqnximage --type=qemu`) · `qcc -Vgcc_ntox86_64` |
| Bonus: Best Codelab URL | https://github.com/qnx/codelabs/pull/154 (open, awaiting QNX maintainer review; the codelab source is `codelab/hash-chained-audit-log-resmgr.md`) |
| New this period? | Yes, the repo and all code were created Dec 8–15, 2026. |

## About the project (paste into the main text box)

## Inspiration

I come from banking, data analytics and compliance. In those worlds, an audit trail you can't trust is worse than none. Medical devices such as medication fridges and infusion pumps have the same two duties: raise an alarm on time, and keep a record of alarms and settings changes that can be checked afterwards. I wanted to see whether QNX's process isolation and resource managers could do both at once, without the logger ever getting in the alarm's way.

## What it does

SentinelLog watches a simulated medical sensor, such as a medication fridge temperature. It keeps a tamper-evident record of what happened: changes to the record are detected, not prevented.

- **Real-time watchdog.** A timer pulse wakes a sampler every 10 ms, and the sampler sends each sample to the watchdog over QNX message passing. An EWMA/z-score detector raises the alarm in the same period.
  - On QNX in QEMU, with a CPU-load process running two busy threads, the alarm was raised **16 µs** after its sample, with **0 deadline misses in 3000 periods**. In the run recorded for the video (`results/2026-12-14-0832-main`) it was **13 µs**, again with 0 misses.
  - A mid-run `pidin` showed the sampler at SCHED_FIFO 40, the watchdog at 30 and the logger at 20, while the load ran at 10.
- **`/dev/auditlog`.** A QNX resource manager that any process can `write()` to. Each event becomes a SHA-256 hash-chained JSON record.
  - Editing, deleting or reordering a record is detected, unless the attacker rewrites every record after it as well.
  - Checking against the chain head that `auditlogd` reports catches that case, and also a cut-off tail.
- **Isolation.** The alarm path never waits on the logger.
  - In our kill test, `auditlogd` was killed with `kill -9`, and an alarm still fired while it was down. The watchdog counted 12 dropped audit writes.
  - When `auditlogd` restarted, it resumed the same chain, and the watchdog wrote one `AUDIT_GAP dropped=12` record. All 27 records verify intact.
- **Host verifier.** `host/verify.py` checks every hash, link, sequence number and timestamp. It points to the exact line that was changed and writes an HTML report.
  - On a real QNX log it caught all five attacks we tried: an edit, an edit with the hash recomputed, a deletion, a swap, and a cut-off tail.

## How it uses QNX 8.0

Built solo Dec 8–15, 2026. It runs on **QNX SDP 8.0** in **QEMU x86_64** and is compiled with **`qcc -Vgcc_ntox86_64`**. `uname` on the target reports `QNX noname 8.0.0 … x86pc x86_64`. All three demo scenarios pass on QNX, 20 of 20 checks, in the evidence run (`results/2026-12-12-w1`) and again in the run recorded for the video (`results/2026-12-14-0832-main`). Every claim links to its log in the repo's `results/` folder (README, "Evidence of QNX use").

| QNX feature | File and functions | Shown on QNX |
|---|---|---|
| Resource manager at `/dev/auditlog` | `qnx/auditlogd/auditlogd.c`: `resmgr_attach()`, `iofunc_func_init()`, `iofunc_write_verify()`, `dispatch_block()`/`dispatch_handler()`, custom `io_write` and `io_read` | Path registered; chain verified with the head from `cat /dev/auditlog`; restart resumes the chain |
| Periodic timer delivering pulses | `platform/plat_qnx.c`: `ChannelCreate()`, `ConnectAttach()`, `SIGEV_PULSE_INIT`, `timer_create()`, `MsgReceivePulse()` | 3000 periods of 10 ms, 0 deadline misses, including under CPU load |
| Message passing | `platform/plat_qnx.c`: `name_attach()`/`name_open()`, `MsgSend()`/`MsgReceive()`/`MsgReply()` | 3000 samples, 0 lost |
| Real-time priorities | `platform/plat_qnx.c`: `pthread_setschedparam(SCHED_FIFO)`; channels created with `_NTO_CHF_FIXED_PRIORITY` | `pidin` under CPU load: sampler `40f`, watchdog `30f`, logger `20f`, load `10r` |
| System logging | `platform/plat_qnx.c`: `slog2_register()`, `slog2c()` | Built and linked. The slog2 output itself hasn't been captured with `slog2info` |

`platform/plat_posix.c` is a development-only stand-in, so the logic could be tested on Linux in CI. Every result in this write-up and the video comes from QNX 8.0.

## How we built it

- **Design first.** I wrote the interface contract (`docs/SPEC.md`): the record format, event types, priorities and the platform layer. Every interface change went through me.
- **Two lanes.** AI coding agents wrote and tested code in the cloud on plain Linux, through pull requests, with a separate reviewer agent. No QNX software ever ran in the cloud. In short windows on my own laptop, I built the code with `qcc`, ran it in QEMU, and pushed the logs back to the repo (`results/`) so the agents could fix what failed.
- **Thin QNX layer.** Everything QNX-specific lives in two places, so the rest is portable C99 and Python that CI tests on every change.
- **AI disclosure:** Designed, verified and demoed by me. I used AI coding agents to help write and test code, and I reviewed every change. The video's narration voice was generated with ElevenLabs from a script I approved.

## Challenges we ran into

- **QEMU networking in WSL2.** Bridged networking didn't work, so I ran QEMU with user-mode networking and SSH forwarded to port 2222 (`scripts/run-qemu-usernet.sh`).
- **A name collision with the SDK.** The QNX environment script sets `QNX_TARGET` to the SDK path. Our demo scripts used the same name, which broke our first demo run. Our variables are now `SL_TARGET` and `SL_SSH_PORT`.
- **Priorities that moved.** `pidin` showed our processes running at priorities we hadn't set.
  - QNX message passing uses priority inheritance: a receiving thread runs at its sender's (or pulse's) priority until its next receive.
  - The sampler and watchdog inherited the shell's priority 10 from their timer pulse. We gave their channels fixed priorities with `_NTO_CHF_FIXED_PRIORITY`, as the logger already had.
  - The next run's `pidin` showed 40/30/20 under load.

## Accomplishments that we're proud of

- The alarm kept firing while the logger was dead, and the restarted logger recorded exactly how many entries it missed.
- One changed number in a real QNX log is found and pinpointed to its line, even when the attacker recomputes that record's hash.
- The whole demo runs with one command and checks itself: 20 of 20 checks pass on QNX, including the priority checks read from `pidin`.
- A step-by-step codelab, "Build a hash-chained audit-log resource manager on QNX 8.0 in QEMU", with its steps run on QNX 8.0 in QEMU.

## What we learned

- **A resource manager is just a process.** I expected `/dev/auditlog` to need kernel work. On QNX it's an ordinary process that registers a path, so I could kill it with `kill -9`, restart it, and watch the rest of the system carry on.
- **Message passing carries priority.** `pidin` showed my threads at priority 10 when I'd set 40 and 30. A receiving thread runs at the priority of whatever it received, including a timer pulse. `_NTO_CHF_FIXED_PRIORITY` fixed it, and the next run showed 40/30/20 under load.
- **Check evidence, not log lines.** My own start-up messages said the priorities were right while `pidin` said they weren't. From then on, every claim in the README had to link to a log captured on QNX.
- **Real-time and audit pull in opposite directions.** The alarm must never wait for the logger, but the log must not silently lose entries. The answer was non-blocking writes plus an explicit `AUDIT_GAP` record that says how many were dropped.

## What's next for SentinelLog

- Signing the chain head periodically, so an attacker can't rewrite the whole log.
- A drift check alongside the z-score detector (see the honesty note).
- A multithreaded resource manager and secpol security policies.
- Running on a Raspberry Pi with a real temperature sensor.
- An advisory triage label for human review, never a diagnostic, that classifies each alarm after it fires. We prototyped one but didn't ship it, because it isn't verified on QNX yet.

## Honesty note

SentinelLog is a hackathon prototype *aligned with* audit-trail principles. It is not a certified medical device or component. The numbers above were measured in QEMU and describe our software's behaviour in that setting.

The detector thresholds (`ewma_alpha=0.05`, `z_thresh=5.0`, written to the log as a `CONFIG` record at start-up) were tuned on simulated sensor noise. A real device would calibrate them for each device and sensor.

Our detector does not catch slow drift. A gradual ramp raises its variance estimate too, so z stays low. At `z_thresh=5.0` it alarms only on ramps of about one noise standard deviation per sample or faster. This is a limit of our software, found in simulation, not of QNX.
