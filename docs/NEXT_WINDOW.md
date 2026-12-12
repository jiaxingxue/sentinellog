# Next laptop window: checklist for Chris

**Window 3: Fri Dec 11, evening PT.** Goal: the demo scenarios and metrics for the video. TRIAGE is GO (Chris, Dec 11): default off, hard stop Sat 6 PM PT. Demo scenarios come first.

This file mirrors the **"Next laptop window"** section of the pinned issue #1 "Overnight queue". The Lead keeps both in sync.

## needs-laptop items for Window 3

Scenarios (Chris's priority, before triage):
- [ ] **CPU hog**: run `cpu_hog` during the demo. Watchdog still shows `deadline_miss=0` (or report the count), and alarm latency is captured in `metrics.csv`
- [ ] **Tamper + verify**: on the host, edit/delete/reorder a copy of the QNX `audit.log` with `tools/tamper.py`. `verify.py` names the broken record
- [ ] **Kill the logger**: kill `auditlogd` while the watchdog runs. Alarms keep firing, and an `AUDIT_GAP dropped=<n>` record appears once the logger is back
- [ ] **Resume on QNX** (not shown in W2: the smoke test deletes `audit.log` first, and `auditlogd.out` only shows `new_chain`): covered by `scenario-kill-logger.sh` in `run-all.sh`. It runs `kill -9` on `auditlogd`, restarts it on the same log, and checks for a `BOOT` record with `resumed seq=`. Then `CHAIN INTACT`

Checks:
- [ ] `build.log` has no `-Wdiscarded-qualifiers` warning at `plat_qnx.c:176` (B's fix)
- [ ] Priorities: `watchdog` and `sensor_sim` log their policy and priority at start-up (expect FIFO 30 / FIFO 40). W2 `pidin` showed `auditlogd` at `10f`, which looks like priority inheritance from the client while blocked in RECEIVE. #21 sets `_NTO_CHF_FIXED_PRIORITY` on its channel (QNX 8.0 `ChannelCreate()` doc: "suppress priority inheritance when receiving messages") and logs `sched=FIFO prio=N`. Expect `20f` in `pidin.txt` and `sched=FIFO prio=20` in `auditlogd.out`.
- [ ] Optional, only if the scenarios are done: triage build `TRIAGE=1` (when its PRs exist)

The scenarios are scripted in `qnx/demo/` (PR #21, B). One command runs them all: `./qnx/demo/run-all.sh`.

## Window 2 (done, Fri afternoon PT): `results/2026-12-11-w2/`

- [x] `build-qnx.sh` rc=0 with `watchdog`, `sensor_sim` and the new `auditlogd` (#10, #12 merged after this build)
- [x] End to end on QNX (`demo.log`): 3000 samples, `lost=0`, `deadline_miss=0`, 1 alarm with `latency_us=28`, `audit_written=34 audit_dropped=0`, `watchdog exit=0`
- [x] `run.log`: `CHAIN INTACT: 37 records`, and the head check against the `AUDITLOG_STATUS` line passes
- [x] `test_core` on QNX: `68 passed, 0 failed`
- [ ] Resume across a restart: Chris reports it worked, but it's not in `results/` yet. Re-test in W3 (above)

## Window 1 (done, Fri ~4 AM PT): `results/2026-12-11-w1/`

- [x] SDP 8.0 + QEMU image boot. User-mode networking works in WSL2 (bridge from `mkqnximage --run` does not: guest gets 169.254.x.x)
- [x] `build-qnx.sh` rc=0: `test_core`, `chaincat`, `auditlogd`
- [x] `test_core` on QNX: `68 passed, 0 failed` (69 on Linux; the extra Linux check is a `verify.py` cross-check that is skipped on the target)
- [x] `/dev/auditlog` works. A 2-record chain verified on the host: `CHAIN INTACT`, and the head matched the QNX status line (Chris's report; `run.log` was not saved)

## 1. Start QEMU (terminal 1, one command per line)

```
cd /mnt/c/Xue/A_Xue_Workspace/Hackathon/ONX_Global_Hackathon/sentinellog
./scripts/run-qemu-usernet.sh
```

Quit QEMU later with Ctrl-A, then X.

## 2. Build and run (terminal 2, one command per line)

Build branch `claude/b3-w3-demo` (PR #21: the demo scenarios + `cpu_hog`, on top of `main`).

```
cd /mnt/c/Xue/A_Xue_Workspace/Hackathon/ONX_Global_Hackathon/sentinellog
git fetch origin
git checkout claude/b3-w3-demo
git pull
source ~/qnx800/qnxsdp-env.sh
./scripts/build-qnx.sh 2>&1 | tee build.log
./qnx/demo/run-all.sh
./scripts/collect-results.sh
git checkout main
git pull
git add results
git commit -m "results: window 3"
git push
```

## 3. If `run-qemu-demo.sh` fails

First save its output with `./scripts/run-qemu-demo.sh 2>&1 | tee results/current/demo-error.log`. Then run the manual steps (one command per line):

```
mkdir -p results/current
scp -P 2222 build/qnx/test_core build/qnx/auditlogd root@localhost:/tmp/
ssh -p 2222 root@localhost uname -a > results/current/uname.txt
ssh -p 2222 root@localhost /tmp/test_core 2>&1 | tee results/current/run.log
ssh -p 2222 root@localhost "mkdir -p /data/sentinellog; nohup /tmp/auditlogd -o /data/sentinellog/audit.log >/dev/null 2>&1 & sleep 1; ls -l /dev/auditlog" 2>&1 | tee -a results/current/run.log
ssh -p 2222 root@localhost cat /dev/auditlog | tee -a results/current/run.log
scp -P 2222 root@localhost:/data/sentinellog/audit.log results/current/
./scripts/collect-results.sh
```

## 4. What to look for

- `build.log`: do `watchdog`, `sensor_sim` and the new `auditlogd` compile? Agent B needs any errors **verbatim**.
- `run.log`: `test_core` result, the demo step's `watchdog exit=0`, and the `AUDITLOG_STATUS` line.
- `report.html`: `CHAIN INTACT`, a head check against the status line, and the latency / deadline-miss charts from `metrics.csv`.
- Please fill in `notes.md` (what worked, what failed). It was empty in Window 1.

## 5. Go/no-go for optional ML triage (Fri evening)

Go only if **core + auditlogd are green on QNX** (done in W1) **and** the Window 2 end-to-end run works. Otherwise cut it. Post "TRIAGE GO" in issue #1 to start it. Hard stop: Sat 6 PM PT.

## Appendix: one-time setup

Do these in WSL2 Ubuntu, not native Windows. Smart App Control can block `qcc.exe`.

1. myQNX: accept **and deploy** the QNX Everywhere license, then wait up to 1 hour.
2. Install the SDP 8.0 into `~/qnx800` with the QNX Software Center. Run it as your normal user, never sudo.
3. Build and boot the QEMU image (see plan v3, §B). Check that you can SSH into it.

