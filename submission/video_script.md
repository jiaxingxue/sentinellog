# Demo video script, v1 (draft)

> **Status: DRAFT v1, Dec 12, 2026.** Built around the three Window 3 scenarios that passed on QNX (`results/2026-12-11-w3/demo.log`): **CPU hog**, **kill auditlogd**, **tamper + verify**. Target length **2:45**, hard cap **2:50** (judges stop at 3:00). Chris narrates in his own voice. No music, no third-party logos.
>
> - Record a fresh `./qnx/demo/run-all.sh` run in QEMU. The numbers on screen will be that run's own; the W3 numbers in brackets are only what to expect. **Say only the numbers your recording shows.**
> - Say only numbers about SentinelLog itself. Never compare QNX with another OS.
> - **Do not say the sampler and watchdog run at priority 40/30 under load** until a laptop run verifies the fix in PR #30. W3 `pidin` showed `10f`, because of priority inheritance from the timer pulse (README, *Priorities*). You may say that `auditlogd` ran at SCHED_FIFO 20 in every Window 3 `pidin` snapshot (fixed-priority channel). Don't call it verified under all conditions until the next run's `pidin` confirms it. Record the CPU-hog scene with #30 built in, so the video's numbers come from the fixed version.
> - The `SL_TARGET`/`SL_SSH_PORT` scripts are untested on QNX until the video-prep session, so do a dry run first.
> - Record at 1080p, terminal font 20 pt or larger, captions on. Narration is about 140 words per minute.

| # | Time | On screen | Narration (draft) |
|---|---|---|---|
| 1 | 0:00–0:15 | Title card: "SentinelLog". Then one line: "Alarms on time. Records you can trust." | "A medical device has two jobs that can't fail. Raise the alarm on time, and keep a record nobody can quietly change. SentinelLog does both, on QNX 8.0." (~29 words) |
| 2 | 0:15–0:35 | Architecture diagram from the README, with the alarm path highlighted | "A timer pulse wakes the sampler every ten milliseconds. It sends each sample to the watchdog by QNX message passing, and the watchdog raises the alarm in the same period. Audit records go to a separate process, so the alarm never waits for the logger." (~45 words) |
| 3 | 0:35–0:50 | QEMU terminal: `uname -a` (`QNX … 8.0.0 … x86_64`), then `ls -l /dev/auditlog` and `cat /dev/auditlog` | "This is QNX 8.0 in QEMU. The logger is a QNX resource manager. It owns slash dev slash auditlog, and reading it returns the current head of the hash chain." (~30 words) |
| 4 | 0:50–1:20 | **Scenario 1, CPU hog.** Host terminal: `bash qnx/demo/scenario-cpu-hog.sh`. Highlight `cpu_hog: 2 busy thread(s)`, the `ALARM … latency_us=` line, `deadline_miss=0`, and the PASS lines | "First, load. Two busy threads eat the CPU while the sampler runs for thirty seconds. A fault is injected at sample fifteen hundred. The alarm fires [13] microseconds after its sample, with zero missed deadlines in three thousand periods. Those are our own software's numbers." (~45 words) |
| 5 | 1:20–1:55 | **Scenario 2, kill auditlogd.** `bash qnx/demo/scenario-kill-logger.sh`. Highlight `killed auditlogd (kill -9)`, `ls: /dev/auditlog: No such file`, the second `ALARM` line, `resumed seq=…`, and `AUDIT_GAP dropped=[12]` | "Now I kill the logger with kill minus nine. Slash dev slash auditlog is gone, but the next fault still raises an alarm. When the logger restarts, it picks up the same chain. The watchdog writes one gap record: [twelve] entries missed while it was down. The chain is still intact." (~50 words) |
| 6 | 1:55–2:30 | **Scenario 3, tamper + verify.** `bash qnx/demo/scenario-tamper.sh`. Show the original `CHAIN INTACT`, then `edit` → `line 11 … HASH_MISMATCH`, `edit + rehash` → `CHAIN_BREAK`, and `truncate` → `TRUNCATED … HEAD_MISMATCH` | "Back on the host, I attack that real QNX log. I lower the alarm's value, and the verifier points to that exact line. A smarter attacker recomputes the hash, and the next link breaks. Cutting off the newest record is caught by checking against the head the logger reported." (~48 words) |
| 7 | 2:30–2:40 | `== summary` block: all PASS, `run-all rc=0`. Then the README evidence table | "All [twenty] checks pass on QNX. Every claim in the README links to the log that shows it." (~18 words) |
| 8 | 2:40–2:47 | Closing card: repo URL, "Built solo by Chris Xue, Dec 2026" | "SentinelLog. Alarms on time, records you can trust. Code and a codelab are on GitHub." (~15 words) |

**Total:** about 2:47. If a take runs long, shorten scene 2 first, then show only the `edit` and `truncate` attacks in scene 6.

Words in [brackets] are the W3 values. Replace them with your recording's numbers. The check count is the exception: W3 had 19 checks, and after #30 the run has 20 (cpu-hog 8, kill-logger 6, tamper 6), so say what your summary shows.

## Shot list for the laptop window

1. Start QEMU (`./scripts/run-qemu-usernet.sh`) and build (`./scripts/build-qnx.sh`) before recording. Set the terminal font large.
2. Do a dry run of `./qnx/demo/run-all.sh` first. If `auditlogd` is still running from an earlier run, stop it on the target with `slay -f auditlogd` before you start.
3. Record scenes 3–5 against the live target, and scene 6 on the host. Each scenario script can be run on its own.
4. Push the recorded run's `results/` folder, so the numbers in the video match a folder in the repo.

## Optional segment (gated)

A 15-second "triage off vs on" segment is planned only if the triage add-on is merged before the Sat 6 PM PT hard stop. It must use SPEC §7.5 wording: an *advisory label for human review*, not a diagnostic. If it is added, cut scene 7 to make room.

## Open items

- [ ] Chris rewrites the narration in his own words and times a read-through.
- [ ] Use the recorded run's numbers in scenes 4 and 5.
- [ ] Add a priority line to scene 2 only after the fix is verified on QNX.
