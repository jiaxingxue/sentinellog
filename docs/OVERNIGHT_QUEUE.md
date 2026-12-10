# Overnight queue

**This is the seed for the pinned GitHub issue "Overnight queue".** The coordinator creates and pins the issue and keeps it updated. **The issue is the live version; this file is only the starting snapshot.**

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

## Gated: ML triage add-on (SPEC section 7)

**Start only after Chris posts "TRIAGE GO"** in the pinned issue. Go requires `test_core` and `auditlogd` to be green on QNX. Until then, do nothing here.

**C: Host / ML** (owns `triage/` Python, `tools/train_triage.py`, `tools/gen_scenarios.py`)
1. Simulator scenarios with ground-truth labels (door-open transient, compressor drift, stuck sensor, real excursion) written to `data/scenarios.csv`. *Done when:* every class has at least 200 examples.
2. Train `max_depth<=5` and export `triage/triage_model.h` with emlearn or m2cgen, plus `triage/golden.csv`. *Done when:* the held-out confusion matrix is in `docs/triage.md`.

**B: QNX layer**
3. `apps/triage/triage.c`: a low-priority process that reads alarms, runs the tree, and writes `TRIAGE` records. Build only when `TRIAGE=1`. *Done when:* a Linux golden test matches exactly, and the PR is labeled `needs-laptop`.

**Lead**
4. Add the `TRIAGE` flag to `Makefile`/`build-qnx.sh`, `--triage`/`--no-triage` to `run-qemu-demo.sh`, and a CI matrix for `TRIAGE=0` and `TRIAGE=1`. *Done when:* both CI jobs are green.

**C: Host**
5. Add a model-hash check and the triage mode to `verify.py` and the report. *Done when:* tests cover a hash match, a mismatch, and triage records appearing while the mode is off.

**D: Docs**
6. README section "Optional advisory triage" plus a 15-second video segment script (run with triage off vs on). *Done when:* it uses the advisory-only wording from SPEC section 7.5.

**Hard stop:** anything not merged by **Sat 6 PM PT** is cut. Ship with `TRIAGE=0`.
