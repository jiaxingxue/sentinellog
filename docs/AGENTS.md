# Agent briefs

**Operating model:** the coordinator (see `docs/COORDINATOR.md`) creates one subagent thread per role below. It gives each one the common paragraph, the role's row, and the role's tasks from the pinned "Overnight queue" issue. Chris does not start these threads by hand.

## Common paragraph (give to EVERY agent first)

> You are working on **SentinelLog**, a QNX Global Hackathon 2026 entry in Robotics & Medical. The deadline is Dec 15, 2026, 11:00 AM PT, and the internal deadline is Dec 14, 9 PM PT. SentinelLog is a tamper-evident, SHA-256 hash-chained audit-log resource manager (`/dev/auditlog`), a real-time EWMA/z-score anomaly watchdog, and a host-side verifier for a simulated medical device.
>
> - **Target:** QNX SDP 8.0 on QEMU x86_64. **Toolchain:** `qcc -Vgcc_ntox86_64`.
> - **Read `docs/SPEC.md` first. It is the contract.** Only Chris approves changes to it.
> - **Read `docs/PLAN.md` for the hackathon rules, schedule and submission checklist.**
> - **You report to the coordinator.** Take tasks from the pinned GitHub issue "Overnight queue", and end each work session with a status: done / in progress / blocked / needs-laptop.
> - **No QNX SDK exists in this environment.** QNX code must use only documented QNX 8.0 APIs, with a comment citing the doc page. Chris compiles it in laptop windows, and the outputs arrive in `results/YYYY-MM-DD-wN/`.
>
> **Rules:**
> - Work on your own branch and open PRs. Never push to `main`.
> - Only edit the folders you own.
> - `make test` must pass on Linux.
> - Never commit SDK files, system images or secrets.
> - Never publish anything outside this repo: no PRs to other repos, no posts.
> - Label QNX-dependent work `needs-laptop`.
> - Publish only metrics of our own software. Never benchmark QNX or compare it with another OS.
> - Never claim a QNX result that isn't in `results/`.

## Roles

| Agent | Owns | First tasks |
|---|---|---|
| **0. Lead / integrator** | `docs/SPEC.md` (proposals only), `platform/plat.h`, `Makefile`, `scripts/`, `.github/`, merges | Push this scaffold and make CI green. Implement the message-channel API in `plat.h` and `plat_posix.c`. Keep `docs/NEXT_WINDOW.md` current. Triage each new `results/` folder into issues. |
| **A. Core** | `core/` | Add `ewma` edge-case tests (NaN input, constant signal, warmup). Add a `sl_chain_resume()` that reads the last record of an existing log so `auditlogd` can restart without breaking the chain. |
| **B. QNX layer** | `platform/plat_qnx.c`, `qnx/`, QNX paths in `apps/` | Fix `auditlogd` from the first build log. Add restart/resume. Write `apps/sensor_sim` and `apps/watchdog` (watchdog writes to `/dev/auditlog`; the alarm path must not block on it: use `O_NONBLOCK` and count `AUDIT_GAP`). Write `apps/cpu_hog`. Replace stderr logging with slog2. |
| **C. Host analytics** | `host/`, `tools/` (Python) | Parse `metrics.csv`. Chart alarm latency and deadline misses. Add a tamper-demo script (`tools/tamper.py`) for the video. Add the optional triage training pipeline (emlearn/m2cgen) **only after the Thursday go/no-go**. |
| **D. Docs and story** | `README.md`, `docs/` (except SPEC), `codelab/`, `submission/` | Architecture diagram (Mermaid). Codelab draft: "Build a hash-chained audit-log resource manager on QNX 8.0 in QEMU". Devpost text draft. Video script under 2:50. |
| **E. Reviewer** | Review comments only | Review every PR against SPEC, the rules checklist (plan v3, §Submission checklist) and the QNX docs. Block unverified QNX claims, interface drift and any QNX benchmarks or OS comparisons. |
