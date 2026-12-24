#!/bin/ksh
# copies volume to RAM and starts it; it runs until the iDrive turns off
# plugged in again while it runs: only saves the log
T=/tmp/volume
if [ -f $T.log ]; then
 n=1
 while [ -f "$APP/log-$n.txt" ]; do n=$((n+1)); done
 cp $T.log "$APP/log-$n.txt" && echo "log saved as log-$n.txt"
 sync
 exit 0
fi
if [ -f "$APP/modern" ]; then : > $T.modern; else rm -f $T.modern; fi
cp "$APP/volume" $T && cp "$APP/guard.sh" $T.sh && chmod 755 $T || { echo "copy to RAM failed"; exit 1; }
cmp "$APP/volume" $T || { echo "copy is not the same, stopping"; exit 1; }
cd /
ksh $T.sh </dev/null >/dev/null 2>&1 &
sleep 12
cp $T.log "$APP/log-start.txt"
echo "started"
sync
