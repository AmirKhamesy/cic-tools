#!/bin/ksh
# opens the monitor on the whole screen, once, and tidies up if it crashes: screen.sh [graphs]
# lists the saved logs for it, of this CIC and of the USB stick: screen.sh list
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
LD_LIBRARY_PATH=/usr/lib:/lib:/lib/dll:/proc/boot
export PATH LD_LIBRARY_PATH
trap "" HUP
cd /
R=${CICTOOLS_ROOT:-}
D=${0%/*}
T=$R/tmp/cictools-screen
READER=$R/tmp/cictools-monitor
USB=$R/fs/usb0
MOST_LOG=100000 # bytes, /tmp is in RAM

# a line for each finished log: path, when it began or -, title. The last line is a full stop
list() {
 for f in "$1"/log-*.csv; do
  [ -f "$f" ] || continue
  case "$f" in *' '*) continue ;; esac
  began=
  title=
  [ -f "${f%.csv}.sum" ] && { read began; read title; } < "${f%.csv}.sum"
  echo "$f ${began:--} $title"
 done
}

if [ "${1:-}" = list ]; then
 {
  for f in "$D"/logs/*.part; do [ -f "$f" ] && sleep 1; done # one that was just stopped is finished in a second
  list "$D/logs"
  [ -d "$USB" ] && list "$USB/MONITOR-LOGS"
  echo .
 } > "$T.logs" 2> /dev/null
 exit 0
fi

# the last 200 lines of a file
last() {
 [ -f "$1" ] || return 0
 skip=$(($(grep -c . "$1") - 200))
 while IFS= read -r l; do
  [ $skip -gt 0 ] && skip=$((skip - 1)) && continue
  echo "$l"
 done < "$1"
}

# /tmp is gone after a restart, so the end of a run that went wrong goes to the hard disk, never the flash: the last three, each
# rarely over 20 KB, and at most three for each start of the iDrive
keep_log() {
 kept=0
 [ -f "$T.kept" ] && read kept < "$T.kept"
 [ "$kept" -lt 3 ] || return 0
 echo $((kept + 1)) > "$T.kept"
 [ -f "$D/ended-2.txt" ] && mv -f "$D/ended-2.txt" "$D/ended-3.txt"
 [ -f "$D/ended-1.txt" ] && mv -f "$D/ended-1.txt" "$D/ended-2.txt"
 { last "$T.log"; echo "== the reader"; last "$READER.log"; } > "$D/ended-1.txt" 2> /dev/null
 sync
}

# how much work the last run was. menu.sh puts it on the USB stick, also after a restart of the CIC
keep_load() {
 { grep -E "CPU of|stood still|warm up|signal|ended|closed" "$T.log"; echo "== the reader"; grep "CPU of" "$READER.log"; } 2> /dev/null > "$D/last.txt"
}

view=gauges
[ "${1:-}" = graphs ] && view=graphs
pid=
[ -f "$T.pid" ] && read pid < "$T.pid"
if [ -n "$pid" ] && kill -0 "$pid" 2> /dev/null; then # it is open already, maybe hidden
 echo $view > "$T.open"
 exit 0
fi
[ -n "$pid" ] && rm -f "$T.pid" # from one that was killed, with this script
if ! (set -C; echo $$ > "$T.pid") 2> /dev/null; then # another start was quicker, or /tmp is full
 sleep 1
 [ -s "$T.pid" ] || rm -f "$T.pid"
 exit 0
fi
[ -f "$T.own" ] && "$D/screen" --off "$T"
rm -f "$T.open" "$T.logs"
if [ -f "$T.log" ]; then
 set -- $(ls -l "$T.log")
 [ "${5:-0}" -gt $MOST_LOG ] && rm -f "$T.log"
fi
tries=2
while [ $tries -gt 0 ]; do
 tries=$((tries - 1))
 "$D/screen" "$T" "$READER" "$D" "$USB" $view "$R"/proc/[0-9]* < /dev/null &
 pid=$!
 echo $pid > "$T.pid"
 wait $pid
 rc=$?
 [ $rc = 0 ] && break
 echo "ended with $rc" >> "$T.log"
 [ -f "$T.own" ] && "$D/screen" --off "$T"
 echo "-0-00" > "$READER.want" # so the reader ends too
 keep_log
 # a crash or a hang (128 + 10, 11 or 14, other shells say 256 +): opened once more by itself, anything else was on purpose
 case $rc in 138 | 139 | 142 | 266 | 267 | 270) ;; *) break ;; esac
done
keep_load
rm -f "$T.open" "$T.logs" "$T.pid"
