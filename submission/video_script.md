# Demo video script, v4 (as recorded)

> **Status: v4, Dec 14, 2026. Recorded from `results/2026-12-14-0832-main/`** (20/20 checks: cpu-hog 8, kill-logger 6, tamper 6). Every number below is that run's own. The three scenarios are the ones that first passed in Window 4 (`results/2026-12-12-w1`): **CPU hog**, **kill auditlogd**, **tamper + verify**. Target length **2:45**, hard cap **2:50** (judges stop at 3:00). Chris narrates in his own voice. No music, no third-party logos.
>
> - The narration's numbers come from the recorded run, `results/2026-12-14-0832-main/`. **Say only the numbers the recording shows.**
> - Say only numbers about SentinelLog itself. Never compare QNX with another OS.
> - Priorities 40/30/20 under load may be said: W4's mid-run `pidin` confirmed them. Show the `pidin` lines on screen when you say them.
> - Do a dry run first. Window 4 ran the scripts with the default target.
> - Record at 1080p, terminal font 20 pt or larger, captions on. Narration is about 140 words per minute.

| # | Time | On screen | Narration (draft) |
|---|---|---|---|
| 1 | 0:00–0:25 | Title card: "SentinelLog". Then one line: "Alarms on time. Tampering detected." | "Medication fridges and infusion pumps must log their alarms, and a log is only useful if it can be trusted. SentinelLog raises the alarm on time, and keeps a record no one can change without it being detected. On QNX 8.0, the alarm path and the logger run as separate processes at fixed priorities." (~55 words) |
| 2 | 0:25–0:40 | Architecture diagram from the README, with the alarm path highlighted | "A timer pulse wakes the sampler every ten milliseconds. QNX message passing carries each sample to the watchdog, which raises the alarm in the same period, without ever waiting for the logger." (~32 words) |
| 3 | 0:40–0:55 | QEMU terminal: `uname -a` (`QNX … 8.0.0 … x86_64`), then `ls -l /dev/auditlog` and `cat /dev/auditlog` (`seq=27 head=e0b4c7d5…`, the live auditlogd after the kill-logger run: `kill-logger/run.log`) | "This is QNX 8.0 in QEMU. The logger is a QNX resource manager. It owns slash dev slash auditlog, and reading it returns the current head of the hash chain." (~30 words) |
| 4 | 0:55–1:25 | **Scenario 1, CPU hog.** Host terminal: `bash qnx/demo/scenario-cpu-hog.sh`. Highlight `cpu_hog: 2 busy thread(s)`, the `pidin` lines (`40f`, `30f`, `20f`, `10r`), the `ALARM … latency_us=` line, `deadline_miss=0`, and the PASS lines | "First, load. Two busy threads eat the CPU at priority ten. Pidin shows the sampler at forty, the watchdog at thirty and the logger at twenty. A fault is injected, and the alarm fires thirteen microseconds after its sample, with zero missed deadlines in three thousand periods." (~48 words) |
| 5 | 1:25–1:58 | **Scenario 2, kill auditlogd.** `bash qnx/demo/scenario-kill-logger.sh`. Highlight `killed auditlogd (kill -9)`, `ls: /dev/auditlog: No such file`, the second `ALARM` line, `resumed seq=…`, and `AUDIT_GAP dropped=12`, `CHAIN INTACT: 27 records` | "Now I kill the logger with kill minus nine. Slash dev slash auditlog is gone, but the next fault still raises an alarm. When the logger restarts, it picks up the same chain. The watchdog writes one gap record: twelve entries missed while it was down. The chain is still intact." (~50 words) |
| 6 | 1:58–2:30 | **Scenario 3, tamper + verify.** `bash qnx/demo/scenario-tamper.sh`. Show the original `CHAIN INTACT`, then `edit` → `line 11 … HASH_MISMATCH`, `edit + rehash` → `CHAIN_BREAK`, and `truncate` → `TRUNCATED … HEAD_MISMATCH` | "Back on the host, I attack that real QNX log. I lower the alarm's value, and the verifier points to that exact line. A smarter attacker recomputes the hash, and the next link breaks. Cutting off the newest record is caught by checking against the head the logger reported." (~48 words) |
| 7 | 2:30–2:38 | The three `== … 0 check(s) failed` lines (cpu-hog 8 PASS, kill-logger 6, tamper 6). Then the README evidence table | "All twenty checks pass on QNX. Every claim in the README links to the log that shows it." (~18 words) |
| 8 | 2:38–2:48 | Closing card: repo URL, "Built solo by Chris Xue, Dec 2026" | "SentinelLog. Alarms on time, and a record that shows if anyone changed it. The code and a step-by-step codelab are on GitHub." (~23 words) |

**Total:** about 2:48 (under the 3:00 limit). If a take runs long, show only the `edit` and `truncate` attacks in scene 6 first, then shorten scene 2.

**Wording rule:** SentinelLog is *tamper-evident*, not tamper-proof. Say that changes are *detected*. Never say the log *can't be changed*.

**Fixed priorities (scene 1):** back this claim on screen in scene 4 with the `pidin` lines (`40f`, `30f`, `20f`; evidence: `results/2026-12-14-0832-main/cpu-hog/pidin.txt` for the recording, first shown in `results/2026-12-12-w1/cpu-hog/pidin.txt`). Don't call the priorities "guaranteed" and don't compare with any other OS.

**Codelab:** scene 8 mentions the codelab because its PR to qnx/codelabs is open (https://github.com/qnx/codelabs/pull/154, awaiting QNX maintainer review). The line says only that the codelab is on GitHub, not that it is published on the QNX codelabs site.

**Numbers, checked against `results/2026-12-14-0832-main/`:** scene 3 `seq=27` (`kill-logger/run.log`, AUDITLOG_STATUS); scene 4 `latency_us=13`, `deadline_miss=0` of 3000 samples, pidin 40f/30f/20f/10r (`cpu-hog/run.log`, `cpu-hog/pidin.txt`); scene 5 `audit_dropped=12`, `resumed seq=17`, `CHAIN INTACT: 27 records` (`kill-logger/run.log`); scene 6 all five attacks detected, alarm edit on `line 11` (`tamper/run.log`); scene 7 8 + 6 + 6 = 20 PASS, 0 failed. This folder has no run-all summary, because each scenario was recorded on its own.

## Shot list for the laptop window

1. Start QEMU (`./scripts/run-qemu-usernet.sh`) and build (`./scripts/build-qnx.sh`) before recording. Set the terminal font large.
2. Do a dry run of `./qnx/demo/run-all.sh` first. If `auditlogd` is still running from an earlier run, stop it on the target with `slay -f auditlogd` before you start.
3. **Record each scenario as its own clip, then trim.** Run `bash qnx/demo/scenario-cpu-hog.sh`, `scenario-kill-logger.sh` and `scenario-tamper.sh` one at a time, in that order (the tamper scenario attacks the kill-logger log), with a separate recording for each. Cut the waiting (the 30 s runs, `scp` and start-up) in editing so that only the highlighted lines stay on screen long enough to read. Scenes 3–5 are recorded against the live target, and scene 6 on the host. Keep each scenario's own `results/` folder, so every number in the final cut is still in the repo.
4. Record the narration separately or over the trimmed clips. Don't speed up the terminal footage, so that its timestamps stay readable.
5. Push the recorded run's `results/` folder, so the numbers in the video match a folder in the repo.

## Triage

Triage was cut (Chris, Dec 12). Don't mention or show it in the video.

## Open items

- [ ] Chris rewrites the narration in his own words and times a read-through.
- [x] Use the recorded run's numbers (`results/2026-12-14-0832-main`) in scenes 3–7.
