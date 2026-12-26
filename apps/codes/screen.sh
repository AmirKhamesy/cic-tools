#!/bin/ksh
# opens the fault codes on the whole screen, once, and tidies up if that crashes
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
LD_LIBRARY_PATH=/usr/lib:/lib:/lib/dll:/proc/boot
export PATH LD_LIBRARY_PATH
trap "" HUP
cd /
R=${CICTOOLS_ROOT:-}
D=${0%/*}
T=$R/tmp/cictools-codes
LOCK=$T-screen.pid
MOST_LOG=100000 # bytes, /tmp is in RAM

pid=
[ -f "$LOCK" ] && read pid < "$LOCK"
if [ -n "$pid" ] && kill -0 "$pid" 2> /dev/null; then # it is open already, maybe hidden
 echo again > "$T.open"
 exit 0
fi
[ -n "$pid" ] && rm -f "$LOCK" # from one that was killed, with this script
if ! (set -C; echo $$ > "$LOCK") 2> /dev/null; then # another start was quicker, or /tmp is full
 sleep 1
 [ -s "$LOCK" ] || rm -f "$LOCK"
 exit 0
fi
[ -f "$T.own" ] && "$D/screen" --off "$T"
rm -f "$T.open"
if [ -f "$T.log" ]; then
 set -- $(ls -l "$T.log")
 [ "${5:-0}" -gt $MOST_LOG ] && rm -f "$T.log"
fi
# whether a USB drive is plugged in. Only this waits for a slow one, never the screen
watch_usb() {
 was=
 while kill -0 $$ 2> /dev/null; do
  now=0
  [ -d "$R/fs/usb0" ] && now=1
  [ "$now" = "$was" ] || echo $now > "$T.usb"
  was=$now
  sleep 2
 done
}
watch_usb < /dev/null &
watcher=$!
tries=2
while [ $tries -gt 0 ]; do
 tries=$((tries - 1))
 "$D/screen" "$T" "$D" "$R"/proc/[0-9]* < /dev/null &
 pid=$!
 echo $pid > "$LOCK"
 wait $pid
 rc=$?
 [ $rc = 0 ] && break
 echo "ended with $rc" >> "$T.log"
 [ -f "$T.own" ] && "$D/screen" --off "$T"
 cp "$T.log" "$D/ended.txt" 2> /dev/null # /tmp is gone after a restart
 # a crash or a hang (128 + 10, 11 or 14, other shells say 256 +): opened once more by itself, anything else was on purpose
 case $rc in 138 | 139 | 142 | 266 | 267 | 270) ;; *) break ;; esac
done
kill $watcher 2> /dev/null
rm -f "$T.open" "$T.usb" "$LOCK"
