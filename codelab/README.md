# Codelab: Build a hash-chained audit-log resource manager on QNX 8.0 in QEMU

> **Status: READY FOR THE qnx/codelabs PR (Dec 14, 2026).** The codelab is [`hash-chained-audit-log-resmgr.md`](hash-chained-audit-log-resmgr.md), with `published: 2026-12-14` and `status: published`. Chris ran the steps by hand on QNX 8.0 in QEMU, and all worked as written ([`results/2026-12-14-codelab/codelab-run.txt`](../results/2026-12-14-codelab/codelab-run.txt) captures the `/dev/auditlog` step). The optional restart step is covered by the demo scripts in [`results/2026-12-12-w1/kill-logger/`](../results/2026-12-12-w1/kill-logger/). Chris opens the upstream PR himself; agents never do.

## How Chris opens the PR to github.com/qnx/codelabs

These steps follow that repo's `readme.md` and its "Create your OWn Codelab and Contribute to QNX" codelab (`markdown/codelab-to-create-codelab/`). Two rules from those pages matter most:

- Add files **only** under `markdown/<id>/`. Changes to any other folder can get the PR rejected.
- `claat export` is **optional**. It's only for previewing locally. Don't commit the generated `docs/` folder.

1. Fork the repo: open https://github.com/qnx/codelabs and click **Fork**.
2. In a terminal, one command per line (replace `<you>` with your GitHub user name):

```
cd ~
git clone https://github.com/<you>/codelabs.git
cd codelabs
git checkout -b hash-chained-audit-log-resmgr
mkdir -p markdown/hash-chained-audit-log-resmgr
cp ~/sentinellog/codelab/hash-chained-audit-log-resmgr.md markdown/hash-chained-audit-log-resmgr/
git add markdown/hash-chained-audit-log-resmgr/hash-chained-audit-log-resmgr.md
git status
git commit -m "Add codelab: hash-chained audit-log resource manager on QNX 8.0"
git push -u origin hash-chained-audit-log-resmgr
```

   Adjust the `cp` source path to wherever your `sentinellog` clone is. `git status` should list only that one new file.

3. Optional preview (needs Go and QNX's claat fork, https://github.com/qnx/tools). Don't commit what it generates:

```
claat export -f html -o docs ./markdown/hash-chained-audit-log-resmgr/hash-chained-audit-log-resmgr.md
git status
```

   If `git status` now shows `docs/`, remove those files before committing: `git checkout -- docs` and `git clean -fd docs`.

4. On GitHub, open your fork. Click **Compare & pull request** with base `qnx/codelabs:main`, and use:

   **Title:** `Add codelab: Build a hash-chained audit-log resource manager on QNX 8.0 in QEMU`

   **Description:**

   ```
   New intermediate codelab (QEMU, ~70 min). It builds a small QNX 8.0 resource manager that owns /dev/auditlog and turns every write() into a SHA-256 hash-chained record. A host-side Python verifier then catches edits, recomputed hashes and a cut-off tail.

   Covers: the resource-manager skeleton (dispatch_create_channel, iofunc_func_init, resmgr_attach, dispatch_block/handler), io_write and io_read handlers, and priority inheritance in message passing with _NTO_CHF_FIXED_PRIORITY. Builds with qcc -Vgcc_ntox86_64.

   Every step was run on QNX SDP 8.0 in QEMU x86_64 (the optional restart step via the project's demo scripts). The code comes from my QNX Global Hackathon 2026 entry, SentinelLog (MIT): https://github.com/jiaxingxue/sentinellog

   Only adds markdown/hash-chained-audit-log-resmgr/. No other files changed.
   ```

5. Copy the PR's URL into the Devpost **Best Codelab** bonus field, and tell the coordinator, so the video's closing line can mention the codelab again.

**Categories note:** the draft uses two new topic labels, `Resource Managers, Real-time`. The repo allows new labels, but asks contributors to reuse existing ones where they can. If you'd rather reuse one, the closest existing topic is `Getting Started`.
