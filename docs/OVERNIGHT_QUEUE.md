# Overnight queue (post as a pinned GitHub issue; update every night)

## Thu Dec 10, early morning → W1

**Lead**
1. Push the scaffold and get CI green. *Done when:* the CI badge is green on `main`.
2. Implement the `plat_chan_*` API (QNX `name_attach`/`MsgSend`; POSIX UNIX datagram sockets). *Done when:* a Linux test passes a message end to end.

**A: Core**
1. EWMA edge cases (NaN, constant signal, warmup). *Done when:* new tests pass.
2. `sl_chain_resume(path)`. *Done when:* a test resumes a chain and `verify.py` reports it INTACT.

**B: QNX layer**
1. `apps/watchdog` + `apps/sensor_sim` (QNX path via `plat_qnx.c`; POSIX path via `plat_posix.c`). *Done when:* the Linux end-to-end run writes a verifiable log.
2. `auditlogd` restart/resume + a slog2 draft. *Done when:* the PR is labeled `needs-laptop`.

**C: Host**
1. `tools/tamper.py` (edit, delete and reorder modes) for the demo. *Done when:* each mode is detected by `verify.py` in tests.
2. Charts from `metrics.csv`. *Done when:* the report shows latency and deadline-miss charts.

**D: Docs**
1. Architecture diagram + codelab outline. *Done when:* `codelab/README.md` has its steps.
2. Devpost text v0 + video script v0. *Done when:* both are in `submission/`.

**E: Reviewer**
1. Review all open PRs. *Done when:* none is waiting more than 1 hour.
