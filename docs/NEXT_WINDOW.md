# Next laptop window: checklist for Chris

> **Note:** `run-qemu-demo.sh` changed in PRs #11 and #16 and is untested on QNX. If it fails, fall back to the manual scp/ssh steps below and save the error output to `results/`.
>
> First save the failing script's output: `./scripts/run-qemu-demo.sh 2>&1 | tee results/current/demo-error.log`
>
> Manual fallback (one command per line; replace `root@<qemu-ip>` and add `-P 2222` / `-p 2222` for user-mode networking):
> ```
> mkdir -p results/current
> scp build/qnx/test_core build/qnx/auditlogd root@<qemu-ip>:/tmp/
> ssh root@<qemu-ip> uname -a > results/current/uname.txt
> ssh root@<qemu-ip> /tmp/test_core 2>&1 | tee results/current/run.log
> ssh root@<qemu-ip> "mkdir -p /data/sentinellog; nohup /tmp/auditlogd -o /data/sentinellog/audit.log >/dev/null 2>&1 & sleep 1; ls -l /dev/auditlog" 2>&1 | tee -a results/current/run.log
> scp root@<qemu-ip>:/data/sentinellog/audit.log results/current/
> ./scripts/collect-results.sh
> ```

**Window: Thu Dec 10, W1/W2.** Gate: hello world and `test_core` run on QNX by **Thu 6 PM PT**.

This file mirrors the **"Next laptop window"** section of the pinned issue #1 "Overnight queue". The Lead keeps both in sync.

## needs-laptop items for this window

- [ ] One-time setup: QNX Everywhere licence deployed, SDP 8.0 in `~/qnx800`, QEMU image boots and SSH works
- [ ] `./scripts/build-qnx.sh` → `build.log` (does `qnx/auditlogd/auditlogd.c` compile? errors verbatim for B)
- [ ] `./scripts/run-qemu-demo.sh` → `run.log` (`test_core` prints `69 passed, 0 failed`; `/dev/auditlog` exists)
- [ ] `./scripts/collect-results.sh` and push `results/2026-12-10-w1/`
- [ ] Host verifier says `CHAIN INTACT` on the QNX `audit.log`
- [ ] `run.log` has an `AUDITLOG_STATUS seq=<n> head=<hash>` line, and `verify.py` reports the head check against it (PR #11)
- [ ] PR #16: the auditlogd smoke test returns without hanging, and `results/current/auditlogd.out` is copied back
- [ ] Go/no-go for ML triage (go only if core + auditlogd are green on QNX)

PRs labelled `needs-laptop` are added here as they open.

Do these in WSL2 Ubuntu, not native Windows. Smart App Control can block `qcc.exe`.

## 0. One-time setup (skip what's done)

1. myQNX: accept **and deploy** the QNX Everywhere license, then wait up to 1 hour.
2. Install the SDP 8.0 into `~/qnx800` with the QNX Software Center. Run it as your normal user, never sudo.
3. Build and boot the QEMU image (see plan v3, §B). Check that you can SSH into it.

## 1. Build and test on QNX (one command per line)

```
cd /mnt/c/Xue/A_Xue_Workspace/Hackathon/ONX_Global_Hackathon/sentinellog
git pull
source ~/qnx800/qnxsdp-env.sh
./scripts/build-qnx.sh 2>&1 | tee build.log
./scripts/run-qemu-demo.sh
./scripts/collect-results.sh
git add results
git commit -m "results: window 1"
git push
```

If `run-qemu-demo.sh` can't find the target, pass it explicitly, e.g. `./scripts/run-qemu-demo.sh root@192.168.x.x`. With user-mode networking, set `SSH_OPTS="-P 2222"` for scp and `-p 2222` for ssh. Agent B will tidy this up.

## 2. What to look for

- `build.log`: does `auditlogd.c` compile? Agent B needs any errors **verbatim**.
- `run.log`: does `test_core` print `69 passed, 0 failed` on QNX, and does `/dev/auditlog` exist?
- `audit.log` + `report.html`: does the host verifier say `CHAIN INTACT`?

## 3. Go/no-go for optional ML triage

Go only if **core + auditlogd are green on QNX tonight**. Otherwise cut it.
