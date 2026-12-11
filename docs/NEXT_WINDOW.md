# Next laptop window: checklist for Chris

**Window 2: Fri Dec 11, afternoon PT.** Goal: build and run `sensor_sim` → `watchdog` → `auditlogd` end to end on QNX. TRIAGE GO/NO-GO is decided Fri evening after this window. Triage stays gated until then.

This file mirrors the **"Next laptop window"** section of the pinned issue #1 "Overnight queue". The Lead keeps both in sync.

## Window 1 (done, Fri ~4 AM PT): `results/2026-12-11-w1/`

- [x] SDP 8.0 + QEMU image boot. User-mode networking works in WSL2 (bridge from `mkqnximage --run` does not: guest gets 169.254.x.x)
- [x] `build-qnx.sh` rc=0: `test_core`, `chaincat`, `auditlogd`
- [x] `test_core` on QNX: `68 passed, 0 failed` (69 on Linux; the extra Linux check is a `verify.py` cross-check that is skipped on the target)
- [x] `/dev/auditlog` works. A 2-record chain verified on the host: `CHAIN INTACT`, and the head matched the QNX status line (Chris's report; `run.log` was not saved)

## needs-laptop items for Window 2

- [ ] #18: boot with `./scripts/run-qemu-usernet.sh`. `run-qemu-demo.sh` reaches `root@localhost:2222` and passes `--expect-head` to `verify.py`
- [ ] #16: the auditlogd smoke test returns without hanging, and `auditlogd.out` is copied back
- [ ] #10: `watchdog` + `sensor_sim` build with `qcc` and run end to end; `audit.log` has `CONFIG`, `SAMPLE_SUMMARY` and `ALARM` records; `metrics.csv` is copied back
- [ ] #12: `auditlogd` restarted on an existing log resumes the chain (verifier still says `CHAIN INTACT`)
- [ ] `pidin` shows the SCHED_FIFO priorities from SPEC §1 (W1 showed `auditlogd` at `10r`, the default; B is checking)

PRs labelled `needs-laptop` are added here as they open.

## 1. Start QEMU (terminal 1, one command per line)

```
cd /mnt/c/Xue/A_Xue_Workspace/Hackathon/ONX_Global_Hackathon/sentinellog
./scripts/run-qemu-usernet.sh
```

Quit QEMU later with Ctrl-A, then X.

## 2. Build and run (terminal 2, one command per line)

The Window 2 code is not on `main` yet. Build branch `claude/b2-auditlogd-resume`: it holds #12 stacked on #10 (auditlogd resume, watchdog, sensor_sim, plat_qnx.c). It will also include the port-2222 script (#18) once that merges. Issue #1 confirms when the branch is ready.

```
cd /mnt/c/Xue/A_Xue_Workspace/Hackathon/ONX_Global_Hackathon/sentinellog
git fetch origin
git checkout claude/b2-auditlogd-resume
git pull
source ~/qnx800/qnxsdp-env.sh
./scripts/build-qnx.sh 2>&1 | tee build.log
./scripts/run-qemu-demo.sh
./scripts/collect-results.sh
git checkout main
git pull
git add results
git commit -m "results: window 2"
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

