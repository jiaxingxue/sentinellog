# Next laptop window: checklist for Chris

**Window: Thu Dec 10, W1/W2.** Gate: hello world and `test_core` run on QNX by **Thu 6 PM PT**.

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
- `run.log`: does `test_core` print `23 passed, 0 failed` on QNX, and does `/dev/auditlog` exist?
- `audit.log` + `report.html`: does the host verifier say `CHAIN INTACT`?

## 3. Go/no-go for optional ML triage

Go only if **core + auditlogd are green on QNX tonight**. Otherwise cut it.
