#!/bin/ksh
# reads the engine's live values for the CIC Tools page, until the page is left: read.sh ID
# the page says what to show and log in /tmp/cictools-monitor.list (main.c explains the files)
# Record log writes to the logs folder next to this script, on the hard disk. A log ends in .part until it is finished, then in .csv
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
LD_LIBRARY_PATH=/usr/lib:/lib:/lib/dll:/proc/boot
export PATH LD_LIBRARY_PATH
cd /
D=${0%/*}/logs
T=${CICTOOLS_ROOT:-}/tmp/cictools-monitor
C=${CICTOOLS_ROOT:-}/tmp/cictools-codes
# one reader at a time. Codes that are being cleared come first, unless the page is left meanwhile
while [ -f "$C.pid" ] && [ "$(cat "$C.mode" 2> /dev/null)" = c ] && kill -0 "$(cat "$C.pid")" 2> /dev/null; do
 case "$(cat "$T.want" 2> /dev/null)" in "$1"*) ;; *) exit 0 ;; esac
 sleep 1
done
[ -f "$C.pid" ] && kill "$(cat "$C.pid")" 2> /dev/null
MAX_LOGS=20
MAX_LOG=8000000 # bytes, the most one log can have (record.h)
MAX_ALL=80000000 # for all of them
SPARE=3 # recordings that should fit each time the page is opened
[ -d "$D" ] || mkdir "$D"

# sets N to the number of a log, empty when it has none
number() {
 N=${1##*/log-}
 N=${N%.*}
 while [ "${N#0}" != "$N" ]; do N=${N#0}; done
 case "$N" in *[!0-9]*) N= ;; esac
}

# sets LAST, the highest number, ROOM, how many more logs fit, and OLDEST, the oldest log that is on a stick already
look() {
 logs=0
 bytes=0
 LAST=0
 OLDEST=
 for f in "$D"/log-*.csv "$D"/log-*.part; do
  [ -f "$f" ] || continue
  logs=$((logs + 1))
  number "$f"
  [ -n "$N" ] || continue
  [ "$N" -gt $LAST ] && LAST=$N
  [ -z "$OLDEST" ] && [ -f "${f%.*}.copied" ] && OLDEST=${f%.*}
 done
 set -- $(ls -l "$D"/log-*.csv "$D"/log-*.part 2> /dev/null)
 while [ $# -ge 9 ]; do
  case "$5" in *[!0-9]*) ;; *) bytes=$((bytes + $5)) ;; esac
  shift 9
 done
 ROOM=$((MAX_LOGS - logs))
 fit=$(((MAX_ALL - bytes) / MAX_LOG))
 [ $fit -lt $ROOM ] && ROOM=$fit
}

look
while [ $ROOM -lt $SPARE ] && [ -n "$OLDEST" ]; do
 rm -f "$OLDEST.csv" "$OLDEST.part" "$OLDEST.sum" "$OLDEST.copied"
 look
done
"${0%/*}/monitor" $T.txt $T.want $T.list $T.log "$1" "$D/log-" $((LAST + 1)) $ROOM $T.clock
# it ended in the middle of a log
for f in "$D"/log-*.part; do
 [ -f "$f" ] || continue
 number "$f"
 [ -n "$N" ] && [ "$N" -gt $LAST ] && mv "$f" "${f%.part}.csv" && sync
done
exit 0
