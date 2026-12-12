# Target side (QNX sh). Usage: sh /tmp/sl_pidin.sh <outfile>
# Appends the threads and priorities of our processes (prio column: number + f=FIFO, r=RR, o=OTHER).
# pidin: QNX 8.0 Utilities Reference, pidin
#   https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/p/pidin.html
for p in sensor_sim watchdog auditlogd cpu_hog; do pidin -p $p 2>/dev/null; done >> "$1"
