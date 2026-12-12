# Next laptop window: checklist for Chris

**Window 4: video prep (Sat Dec 12, PT).** No re-run tonight (Chris, Dec 12). Feature freeze Sat 10 PM PT. Triage hard stop Sat 6 PM PT.

This file mirrors the **"Next laptop window"** section of the pinned issue #1 "Overnight queue". The Lead keeps both in sync.

## needs-laptop items for Window 4

Untested on QNX (changed after the W3 run):
- [ ] `SL_TARGET` / `SL_SSH_PORT` replace `QNX_TARGET` / `QNX_SSH_PORT` in `qnx/demo/*.sh` and `scripts/run-qemu-demo.sh` (#21, commit b7d331a). `qnxsdp-env.sh` sets `QNX_TARGET` to the SDK path, which broke the first W3 run.
- [ ] `SL_VM_DIR` replaces `QNX_VM_DIR` in `scripts/run-qemu-usernet.sh` (#28). The default `~/qnxvm` is unchanged.

Build first (QNX C code, needs-laptop):
- [ ] **#30 (B)**: priority fix (sensor_sim/watchdog showed `10f` in W3) and `run-qemu-demo.sh` stops `sensor_sim`, `watchdog`, `cpu_hog`, `auditlogd` before `scp`. Build branch `claude/b4-w3-followups`. Pass: the cpu-hog `pidin` checks pass (sensor_sim `40f`, watchdog tid 1 `30f`, auditlogd `20f`) and `watchdog.out` has no `fixed-priority channel failed` WARN. Must merge before the Sat 10 PM PT freeze.

Then:
- [ ] Re-run `./qnx/demo/run-all.sh` for the video (same three scenarios as W3), on #30's branch or on `main` after #30 merges
- [ ] auditlogd priority: Chris saw it switch between `20f` and `10f` in `pidin`. B is checking whether this is QNX message-passing priority inheritance.
- [ ] Optional: triage on QNX. Build #25 (sources) + #26 (wiring) with `TRIAGE=1 ./scripts/build-qnx.sh`, then run `./scripts/run-qemu-demo.sh --triage`. Hard stop Sat 6 PM PT

## Window 3 (done, Fri evening PT): `results/2026-12-11-w3/`

`run-all.sh` rc=0 and all 19 summary checks pass (`demo.log`). The first attempt failed at `scp` because a running `/tmp/auditlogd` could not be overwritten. It passed after `slay -f auditlogd`. #21 was merged after this run.
- [x] **CPU hog**: `cpu_hog` with 2 busy threads, sensor_sim `deadline_miss=0`, watchdog 0 samples lost, the excursion alarmed at sample 1500, startup logs say sensor_sim FIFO 40 and watchdog FIFO 30, but `pidin.txt` shows both at **10f**. B is fixing this (pulse priority inheritance), so don't claim 40/30 under load yet
- [x] **Kill the logger**: alarm 2 fired while `auditlogd` was down, the restart resumed the chain, the gap was recorded as `AUDIT_GAP`, and the chain is intact across the kill and restart (this also covers the W2 resume item)
- [x] **Tamper + verify**: original `INTACT`. Edit, edit+rehash, delete, reorder and truncate (with auditlogd's head) are all detected
- [x] `build.log`: no warnings (the `plat_qnx.c:176` const warning is gone)
- [x] `pidin.txt` snapshots show `auditlogd` at `20f` (cpu-hog, kill-logger)

## Window 2 (done, Fri afternoon PT): `results/2026-12-11-w2/`

- [x] `build-qnx.sh` rc=0 with `watchdog`, `sensor_sim` and the new `auditlogd` (#10, #12 merged after this build)
- [x] End to end on QNX (`demo.log`): 3000 samples, `lost=0`, `deadline_miss=0`, 1 alarm with `latency_us=28`, `audit_written=34 audit_dropped=0`, `watchdog exit=0`
- [x] `run.log`: `CHAIN INTACT: 37 records`, and the head check against the `AUDITLOG_STATUS` line passes
- [x] `test_core` on QNX: `68 passed, 0 failed`
- [x] Resume across a restart: not shown in W2's results; shown in W3 (kill-logger)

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

Build branch `claude/b4-w3-followups` (#30, on top of `main`). The `slay` line stops an old `auditlogd` so `scp` can overwrite it. It prints an error if none is running, which is fine.

```
cd /mnt/c/Xue/A_Xue_Workspace/Hackathon/ONX_Global_Hackathon/sentinellog
git fetch origin
git checkout claude/b4-w3-followups
git pull
source ~/qnx800/qnxsdp-env.sh
./scripts/build-qnx.sh 2>&1 | tee build.log
ssh -p 2222 root@localhost slay -f auditlogd
./qnx/demo/run-all.sh
./scripts/collect-results.sh
git checkout main
git pull
git add results
git commit -m "results: window 4"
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
- Please fill in `notes.md` (what worked, what failed). It was empty in Windows 1 and 3.

## 5. Optional ML triage

TRIAGE GO was given Dec 11 (Fri evening PT): default off, demo scenarios first, hard stop Sat Dec 12, 6 PM PT. #25 and #26 are approved and wait for the QNX build in Window 4.

## Appendix: one-time setup

Do these in WSL2 Ubuntu, not native Windows. Smart App Control can block `qcc.exe`.

1. myQNX: accept **and deploy** the QNX Everywhere license, then wait up to 1 hour.
2. Install the SDP 8.0 into `~/qnx800` with the QNX Software Center. Run it as your normal user, never sudo.
3. Build and boot the QEMU image (see plan v3, §B). Check that you can SSH into it.

