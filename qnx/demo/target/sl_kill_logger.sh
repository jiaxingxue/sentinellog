# Target side (QNX sh). Scenario: kill auditlogd mid-run; alarms keep firing; restart; gap recorded.
# t=0 sensor_sim starts (100 Hz, 30 s). Excursions at samples 800 (t=8 s) and 1800 (t=18 s).
# t=12 s kill -9 auditlogd.  t=22 s restart it on the same log (it resumes the chain).
# Expected: ALARM 2 on the watchdog console while auditlogd is down; in the log, BOOT "resumed",
# then watchdog AUDIT_GAP dropped=<n> reason=auditlogd_unavailable; chain still INTACT.
D=/data/sentinellog/kill-logger
rm -rf "$D"; mkdir -p "$D"
sh /tmp/sl_start_auditlogd.sh "$D"
/tmp/watchdog -A 0.05 -z 5.0 -m "$D/metrics.csv" > "$D/watchdog.out" 2>&1 &
WD=$!
sleep 1
/tmp/sensor_sim -n 3000 -s 7 -F 800:50:2.0 -F 1800:50:2.0 > "$D/sensor_sim.out" 2>&1 &
SS=$!
sleep 12
kill -9 "$(cat /tmp/auditlogd.pid)"
echo "t=12s: killed auditlogd (kill -9)"
sleep 1
ls -l /dev/auditlog 2>&1
sleep 9
echo "t=22s: restarting auditlogd on the same log"
sh /tmp/sl_start_auditlogd.sh "$D"
wait $SS
wait $WD
sh /tmp/sl_pidin.sh "$D/pidin.txt"
echo "--- watchdog";   cat "$D/watchdog.out"
echo "--- sensor_sim"; cat "$D/sensor_sim.out"
echo "--- auditlogd";  cat "$D/auditlogd.out"
