# Target side (QNX sh). Scenario: the sampler and watchdog under full CPU load.
# auditlogd + watchdog + 2 busy cpu_hog threads (default priority) + sensor_sim at 100 Hz for 30 s,
# one injected excursion at sample 1500.
D=/data/sentinellog/cpu-hog
rm -rf "$D"; mkdir -p "$D"
sh /tmp/sl_start_auditlogd.sh "$D"
/tmp/watchdog -A 0.05 -z 5.0 -m "$D/metrics.csv" > "$D/watchdog.out" 2>&1 &
WD=$!
sleep 1
/tmp/cpu_hog -n 2 -t 40 > "$D/cpu_hog.out" 2>&1 &
HOG=$!
sleep 2
/tmp/sensor_sim -n 3000 -s 7 -F 1500:50:2.0 > "$D/sensor_sim.out" 2>&1 &
SS=$!
sleep 10
sh /tmp/sl_pidin.sh "$D/pidin.txt"
wait $SS
wait $WD
kill $HOG 2>/dev/null
sh /tmp/sl_pidin.sh "$D/pidin.txt"
echo "--- sensor_sim"; cat "$D/sensor_sim.out"
echo "--- watchdog";   cat "$D/watchdog.out"
echo "--- cpu_hog";    cat "$D/cpu_hog.out"
echo "--- pidin";      cat "$D/pidin.txt"
