# Target side (QNX sh). Usage: sh /tmp/sl_start_auditlogd.sh <dir>
# Stops any running auditlogd, then starts /tmp/auditlogd on <dir>/audit.log, detached from ssh.
# If <dir>/audit.log exists, auditlogd resumes its chain (BOOT "... resumed seq=N").
# slay: QNX 8.0 Utilities Reference, slay
#   https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/s/slay.html
D="$1"
slay auditlogd >/dev/null 2>&1
n=0
while [ -e /dev/auditlog ] && [ $n -lt 10 ]; do sleep 1; n=$((n+1)); done
mkdir -p "$D"
nohup /tmp/auditlogd -o "$D/audit.log" </dev/null >>"$D/auditlogd.out" 2>&1 &
echo $! > /tmp/auditlogd.pid
n=0
while [ ! -e /dev/auditlog ] && [ $n -lt 10 ]; do sleep 1; n=$((n+1)); done
ls -l /dev/auditlog
