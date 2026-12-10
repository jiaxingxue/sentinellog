# Demo video script, v0 (draft)

> **Status: DRAFT v0, Dec 10, 2026.** Target length **2:45**, hard cap **2:50** (judges stop at 3:00). Chris narrates in his own voice. No music, no third-party logos.
>
> - Every on-screen result must be a live QNX run in QEMU or come from `results/`. Nothing from the Linux dev build appears on screen.
> - Say only numbers about SentinelLog itself. Never compare QNX with another OS.
> - Record at 1080p, terminal font 20 pt or larger, captions on.
> - Narration is about 140 words per minute. Word counts per scene are noted so the timing holds.

| # | Time | On screen | Narration (draft) |
|---|---|---|---|
| 1 | 0:00–0:20 | Title card: "SentinelLog". Then one line: "Alarms on time. Records you can trust." | "A medical device has two jobs that can't fail. Raise the alarm on time, and keep a record of what happened that nobody can quietly change. SentinelLog does both, on QNX 8.0." (~35 words) |
| 2 | 0:20–0:40 | Architecture diagram from the README, with the alarm path highlighted | "A sampler runs every ten milliseconds at real-time priority. A watchdog spots anomalies and raises the alarm in the same period. Audit writes go to a separate process, so the alarm never waits for the logger." (~38 words) |
| 3 | 0:40–0:55 | Terminal in QEMU: `uname -a`, then `pidin` showing the SentinelLog processes and priorities | "This is QNX 8.0 running in QEMU. Here are the three real-time processes and their priorities: sampler forty, watchdog thirty, logger twenty. The CPU hog runs below them." (~30 words) |
| 4 | 0:55–1:10 | `ls -l /dev/auditlog`, `echo "demo|CONFIG|hello" > /dev/auditlog`, `cat /dev/auditlog` | "The logger is a QNX resource manager. It owns the path slash dev slash auditlog. Any process just writes a line, and every line becomes a hash-chained record." (~29 words) |
| 5 | 1:10–1:35 | Start the demo with `cpu_hog` running; a fault is injected; ALARM line appears with `latency_us` | "Now I add CPU load and inject a fault. The alarm fires, and SentinelLog records its own latency: [TBD from results] microseconds, with [TBD] missed deadlines." (~27 words + numbers) |
| 6 | 1:35–2:00 | `slay auditlogd` (or `kill`); alarms keep printing; restart it; `AUDIT_GAP` record appears | "What if the logger dies? I kill it. Alarms keep firing. When it comes back, the watchdog writes a gap record that says exactly how many entries were missed." (~30 words) |
| 7 | 2:00–2:20 | On the host: `verify.py` says INTACT; edit one character in an ALARM record **in the middle of the log**, never the last line (`tools/tamper.py edit … --seq <n> --set value=…`); run again and it flags that exact line. Optional: delete the last record and show the `head check` (from `run.log`) catching it | "Back on the host, the verifier checks every hash. It's intact. Now I change one character in an alarm from the middle of the log. The verifier points to that exact line." (~32 words) |
| 8 | 2:20–2:35 | Evidence table from the README: file → QNX API | "Everything QNX-specific is in two files: a resource manager, timer pulses, and real-time priorities, all listed here with the files that use them." (~25 words) |
| 9 | 2:35–2:45 | Closing card: repo URL, "Built solo by Chris Xue, Dec 2026" | "SentinelLog: alarms on time, and records you can trust. The code and a step-by-step codelab are on GitHub. Thanks for watching." (~22 words) |

**Total:** about 2:45 including pauses. If a take runs long, cut scene 8 to a 5-second still first, then shorten scene 2.

## Shot list for the laptop window

1. Start QEMU and SSH in before recording, with the terminal font set large.
2. Have `results/` from the same run ready, so the numbers on screen match the README.
3. Record scenes 3–6 in one take if possible, since that is the strongest evidence of live QNX.
4. Record scene 7 on the host separately.

## Optional segment (gated)

A 15-second "triage off vs on" segment is planned only if Chris posts "TRIAGE GO". It must use SPEC §7.5 wording: an *advisory label for human review*, not a diagnostic. If it is added, cut scene 8 to make room.

## Open items

- [ ] Real numbers for scene 5 from `results/…/metrics.csv`.
- [ ] Confirm the exact demo commands once `scripts/run-qemu-demo.sh` and `tools/tamper.py` exist.
- [ ] Chris rewrites the narration in his own words and times a read-through.
